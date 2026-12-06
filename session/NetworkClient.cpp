#include "NetworkClient.h"
#include <utility>
#include <variant>

namespace {

constexpr int kMaxBoardSize = 60; // доска больше не поместилась бы в одну строку протокола

Cell otherPlayer(Cell c) { return c == Cell::X ? Cell::O : Cell::X; }

const char* rejectText(proto::RejectReason r) {
    switch (r) {
        case proto::RejectReason::NotYourTurn: return "Сейчас не ваш ход";
        case proto::RejectReason::InvalidCell: return "Эту клетку занять нельзя";
        case proto::RejectReason::GameOver:    return "Партия уже окончена";
    }
    return "Ход не принят";
}

} // namespace

NetworkClient::NetworkClient(IScheduler* scheduler, NetTiming timing)
    : board_(3), scheduler_(scheduler), timing_(timing) {
    if (scheduler_) {
        heartbeat_ = std::make_unique<Heartbeat>(
            *scheduler_, timing_.pingIntervalMs, timing_.silenceLimitMs,
            [this] { send(proto::Ping{}); },
            [this] { onSilence(); });
    }
}

NetworkClient::~NetworkClient() {
    cancelTimers();
    if (conn_) {
        conn_->setOnLine(nullptr);   // соединение живёт дольше клиента
        conn_->setOnClosed(nullptr);
        conn_->close();
    }
}

NetworkClient::State NetworkClient::state() const { return state_; }
Cell NetworkClient::mySymbol() const { return mySymbol_; }

// ======================= Подключение и выход =======================

void NetworkClient::connect(IConnection& connection) {
    if (state_ != State::Idle) return;
    attach(&connection);
    state_ = State::Connecting;
    send(proto::Hello{});
    if (scheduler_) {
        connectTimer_ = scheduler_->scheduleAfter(timing_.connectTimeoutMs, [this] {
            connectTimer_ = 0;
            if (state_ == State::Connecting) fail("connection_failed", "Хост не отвечает");
        });
    }
}

void NetworkClient::setConnectionFactory(ConnectionFactory factory) {
    factory_ = std::move(factory);
}

void NetworkClient::disconnect() {
    cancelTimers();
    if (conn_ && state_ != State::Finished) {
        send(proto::Bye{});
    }
    closeConnection();
    pendingMove_ = false;
    req_ = Request::None;
    state_ = State::Finished;
}

void NetworkClient::send(const proto::Message& message) {
    if (conn_) conn_->send(proto::encode(message));
}

void NetworkClient::closeConnection() {
    IConnection* c = conn_;
    conn_ = nullptr;
    if (c) c->close();
}

// Фатальная ошибка: сообщаем окну, закрываем соединение, партия прервана
void NetworkClient::fail(const std::string& code, const std::string& text) {
    if (gui_) gui_->onError(code, text);
    giveUp(text);
}

// Нефатальная: странное сообщение, сообщаем окну, но игру не прерываем
void NetworkClient::unexpected(const std::string& text) {
    if (gui_) gui_->onError("unexpected_message", text);
}

// ======================= Приём сообщений =======================

void NetworkClient::onLine(const std::string& line) {
    if (heartbeat_) heartbeat_->onReceived(); // любое сообщение доказывает, что хост жив
    proto::DecodeResult r = proto::decode(line);
    if (!r.message) {
        fail("bad_message", "Хост прислал неразборчивое сообщение: " + r.error);
        return;
    }
    handle(*r.message);
}

void NetworkClient::onClosed() {
    conn_ = nullptr;
    pendingMove_ = false;
    req_ = Request::None;
    switch (state_) {
        case State::Connecting:
            cancelTimers();
            state_ = State::Finished;
            // Если хост объяснил причину отказа (error), окно её уже получило
            if (!errorReceived_ && gui_) {
                gui_->onError("connection_failed", "Не удалось подключиться к хосту");
            }
            break;
        case State::Playing:
            stopHeartbeat();
            connectionLost();
            break;
        case State::Reconnecting:
            cancelAttemptTimer();   // эта попытка не удалась
            scheduleRetry();
            break;
        case State::Finished:
            connectionLost();
            break;
        default:
            break;
    }
}

void NetworkClient::handle(const proto::Message& m) {
    if (const auto* x = std::get_if<proto::Welcome>(&m)) {
        onWelcome(*x);
    } else if (const auto* x = std::get_if<proto::MoveApplied>(&m)) {
        onMoveApplied(*x);
    } else if (const auto* x = std::get_if<proto::MoveRejected>(&m)) {
        onMoveRejected(*x);
    } else if (const auto* x = std::get_if<proto::GameOver>(&m)) {
        onGameOver(*x);
    } else if (const auto* x = std::get_if<proto::Sync>(&m)) {
        onSync(*x);
    } else if (const auto* x = std::get_if<proto::Error>(&m)) {
        errorReceived_ = true;
        if (gui_) gui_->onError(x->code, x->text);
        if (state_ == State::Reconnecting) giveUp("Хост отказал в возвращении в партию: " + x->text);
    } else if (const auto* x = std::get_if<proto::UndoRequest>(&m)) {
        onUndoRequest(x->moveNo);
    } else if (std::holds_alternative<proto::UndoApplied>(m)) {
        onUndoApplied();
    } else if (std::holds_alternative<proto::UndoDeclined>(m)) {
        onUndoDeclined();
    } else if (std::holds_alternative<proto::RestartRequest>(m)) {
        onRestartRequest();
    } else if (const auto* x = std::get_if<proto::RestartApplied>(&m)) {
        onRestartApplied(*x);
    } else if (std::holds_alternative<proto::RestartDeclined>(m)) {
        onRestartDeclined();
    } else if (std::holds_alternative<proto::Ping>(m)) {
        send(proto::Pong{});
    } else if (std::holds_alternative<proto::Pong>(m)) {
        // проверка живости (часть Б)
    } else {
        unexpected("Хост прислал сообщение, которое клиент пока не обрабатывает");
    }
}

void NetworkClient::onWelcome(const proto::Welcome& m) {
    if (state_ == State::Reconnecting) {
        resumeAfterReconnect(m);
        return;
    }
    if (state_ != State::Connecting) {
        unexpected("Повторное приветствие от хоста");
        return;
    }
    if (m.protocol != proto::kProtocolVersion) {
        fail("version_mismatch", "Версия протокола хоста не совпадает с версией клиента");
        return;
    }
    if (m.mode.boardSize < 1 || m.mode.boardSize > kMaxBoardSize) {
        fail("bad_welcome", "Хост прислал недопустимый размер доски");
        return;
    }

    mode_ = m.mode;
    board_ = Board(m.mode.boardSize);
    mySymbol_ = m.yourSymbol;
    token_ = m.resumeToken;
    currentPlayer_ = Cell::X;
    gameOver_ = false;
    winner_ = std::nullopt;
    moveCount_ = 0;
    pendingMove_ = false;
    state_ = State::Playing;
    cancelAttemptTimer();   // таймаут подключения больше не нужен
    startHeartbeat();

    if (gui_) {
        gui_->onGameStarted(mySymbol_);
        gui_->onBoardChanged(board_);
        gui_->onTurnChanged(currentPlayer_);
    }
}

void NetworkClient::onMoveApplied(const proto::MoveApplied& m) {
    if (state_ != State::Playing || gameOver_) {
        unexpected("Ход пришёл вне партии");
        return;
    }
    const bool inRange = m.pos.row >= 0 && m.pos.row < board_.size() &&
                         m.pos.col >= 0 && m.pos.col < board_.size();
    // Любое расхождение с нашей копией состояния значит, что мы потеряли синхронизацию
    if (m.moveNo != moveCount_ + 1 || m.player != currentPlayer_ || !inRange ||
        !board_.isEmpty(m.pos.row, m.pos.col)) {
        fail("out_of_sync", "Состояние партии у хоста и клиента разошлось");
        return;
    }

    board_.set(m.pos.row, m.pos.col, m.player);
    moveCount_ = m.moveNo;
    if (m.player == mySymbol_) pendingMove_ = false;

    if (gui_) {
        gui_->onBoardChanged(board_);
        gui_->onMoveApplied(MoveRecord{m.pos, m.player}, m.moveNo);
    }
    currentPlayer_ = otherPlayer(m.player);
    if (gui_) gui_->onTurnChanged(currentPlayer_);
}

void NetworkClient::onMoveRejected(const proto::MoveRejected& m) {
    pendingMove_ = false;
    if (gui_) gui_->onError("move_rejected", rejectText(m.reason));
}

void NetworkClient::onGameOver(const proto::GameOver& m) {
    if (state_ != State::Playing) {
        unexpected("Сообщение о конце партии пришло вне партии");
        return;
    }
    gameOver_ = true;
    winner_ = m.winner;
    pendingMove_ = false;
    currentPlayer_ = otherPlayer(currentPlayer_); // как у хоста: остаётся сделавший последний ход
    state_ = State::Finished;
    if (gui_) gui_->onGameOver(winner_);
}

void NetworkClient::onSync(const proto::Sync& m) {
    if (state_ != State::Playing) {
        unexpected("Состояние партии пришло вне партии");
        return;
    }
    const int n = board_.size();
    if (static_cast<int>(m.board.size()) != n * n) {
        fail("bad_sync", "Состояние партии от хоста не подходит к размеру доски");
        return;
    }
    for (int r = 0; r < n; ++r) {
        for (int c = 0; c < n; ++c) {
            board_.set(r, c, m.board[static_cast<std::size_t>(r * n + c)]);
        }
    }
    moveCount_ = m.moveCount;
    currentPlayer_ = m.currentPlayer;
    gameOver_ = m.gameOver;
    winner_ = m.winner;
    pendingMove_ = false;

    if (gui_) {
        gui_->onBoardChanged(board_);
        if (gameOver_) {
            state_ = State::Finished;
            gui_->onGameOver(winner_);
        } else {
            gui_->onTurnChanged(currentPlayer_);
        }
    } else if (gameOver_) {
        state_ = State::Finished;
    }
}

// ======================= IGameController =======================

void NetworkClient::setObserver(IGameObserver* observer) { gui_ = observer; }

void NetworkClient::start() {
    // Партия начинается, когда хост присылает welcome (см. connect).
}

bool NetworkClient::makeHumanMove(Position p) {
    if (state_ != State::Playing || gameOver_ || pendingMove_ || req_ != Request::None) return false;
    if (currentPlayer_ != mySymbol_) return false;
    if (p.row < 0 || p.row >= board_.size() || p.col < 0 || p.col >= board_.size()) return false;
    if (!board_.isEmpty(p.row, p.col)) return false;

    pendingMove_ = true;
    send(proto::Move{p});
    return true;
}

// Отменить мой последний ход: нужно согласие хоста
void NetworkClient::requestUndo() {
    if (state_ != State::Playing || gameOver_ || req_ != Request::None || pendingMove_) return;
    if (moveCount_ == 0 || currentPlayer_ == mySymbol_) return; // последним должен ходить я
    req_ = Request::UndoByMe;
    reqMoveNo_ = moveCount_;
    send(proto::UndoRequest{moveCount_});
}

// Ответ окна на запрос отмены от хоста
void NetworkClient::respondToUndo(bool accept) {
    if (req_ != Request::UndoFromHost) return;
    send(proto::UndoResponse{reqMoveNo_, accept});
    if (!accept) req_ = Request::None; // при согласии ждём undo_applied, ходы пока заблокированы
}

void NetworkClient::requestRestart() {
    if (!canRestart() || req_ != Request::None || pendingMove_) return;
    req_ = Request::RestartByMe;
    send(proto::RestartRequest{});
}

void NetworkClient::respondToRestart(bool accept) {
    if (req_ != Request::RestartFromHost) return;
    send(proto::RestartResponse{accept});
    if (!accept) req_ = Request::None; // при согласии ждём restart_applied
}

const Board& NetworkClient::board() const { return board_; }
Cell NetworkClient::currentPlayer() const { return currentPlayer_; }
bool NetworkClient::isGameOver() const { return gameOver_; }
std::optional<Cell> NetworkClient::winner() const { return winner_; }

// ======================= Отмена и перезапуск =======================

// Перезапуск возможен, пока соединение живо и партия идёт или закончилась (но не прервана)
bool NetworkClient::canRestart() const {
    return conn_ && (state_ == State::Playing || (state_ == State::Finished && gameOver_));
}

// Хост просит отменить его последний ход
void NetworkClient::onUndoRequest(int moveNo) {
    const bool valid = state_ == State::Playing && !gameOver_ && req_ == Request::None &&
                       !pendingMove_ && moveNo > 0 && moveNo == moveCount_ &&
                       currentPlayer_ == mySymbol_; // последним ходил соперник
    if (!valid) {
        send(proto::UndoResponse{moveNo, false}); // устарел или не к месту: отказываем сами
        return;
    }
    req_ = Request::UndoFromHost;
    reqMoveNo_ = moveNo;
    if (gui_) gui_->onUndoRequested(); // ответит окно: respondToUndo(...)
}

// Отмена выполнена. Новое состояние доски придёт следующим сообщением (sync).
void NetworkClient::onUndoApplied() {
    if (req_ != Request::UndoByMe && req_ != Request::UndoFromHost) {
        unexpected("Подтверждение отмены, которую никто не просил");
        return;
    }
    req_ = Request::None;
}

void NetworkClient::onUndoDeclined() {
    if (req_ != Request::UndoByMe) return; // отказ на то, о чём мы уже не ждём
    req_ = Request::None;
    if (gui_) gui_->onUndoDeclined();
}

// Хост просит начать заново
void NetworkClient::onRestartRequest() {
    if (req_ == Request::RestartByMe) return; // наш запрос уже у хоста, он решит сам
    if (!canRestart() || req_ != Request::None || pendingMove_) {
        send(proto::RestartResponse{false});
        return;
    }
    req_ = Request::RestartFromHost;
    if (gui_) gui_->onRestartRequested(); // ответит окно: respondToRestart(...)
}

// Перезапуск согласован: стороны поменялись, партия началась заново
void NetworkClient::onRestartApplied(const proto::RestartApplied& m) {
    if (req_ != Request::RestartByMe && req_ != Request::RestartFromHost) {
        unexpected("Перезапуск, о котором никто не просил");
        return;
    }
    board_ = Board(mode_.boardSize);
    mySymbol_ = m.yourSymbol;
    currentPlayer_ = Cell::X;
    gameOver_ = false;
    winner_ = std::nullopt;
    moveCount_ = 0;
    pendingMove_ = false;
    req_ = Request::None;
    state_ = State::Playing;

    if (gui_) {
        gui_->onGameStarted(mySymbol_);
        gui_->onBoardChanged(board_);
        gui_->onTurnChanged(currentPlayer_);
    }
}

void NetworkClient::onRestartDeclined() {
    if (req_ != Request::RestartByMe) return;
    req_ = Request::None;
    if (gui_) gui_->onRestartDeclined();
}

// ======================= Ping, возвращение, таймеры =======================

// Подписаться на события соединения. События чужих (старых) соединений игнорируются.
void NetworkClient::attach(IConnection* connection) {
    conn_ = connection;
    connection->setOnLine([this, connection](const std::string& line) {
        if (connection == conn_) onLine(line);
    });
    connection->setOnClosed([this, connection] {
        if (connection == conn_) onClosed();
    });
}

void NetworkClient::startHeartbeat() {
    if (heartbeat_) heartbeat_->start();
}

void NetworkClient::stopHeartbeat() {
    if (heartbeat_) heartbeat_->stop();
}

// От хоста слишком долго ничего нет: считаем соединение потерянным
void NetworkClient::onSilence() {
    if (!conn_) return;
    closeConnection();
    connectionLost();
}

// Связь с хостом потеряна во время партии. Если есть таймеры и фабрика соединений,
// пробуем вернуться, иначе сразу прерываем.
void NetworkClient::connectionLost() {
    // Партия уже закончилась, но теперь недоступен и перезапуск
    if (state_ == State::Finished) {
        pendingMove_ = false;
        req_ = Request::None;
        stopHeartbeat();

        if (gameOver_ && gui_) {
            gui_->onOpponentDisconnected(0);
        }
        return;
    }

    if (state_ != State::Playing) return;

    pendingMove_ = false;   // отправленный, но не подтверждённый ход мог потеряться
    req_ = Request::None;
    stopHeartbeat();
    if (scheduler_ && factory_ && !token_.empty()) {
        startReconnecting();
    } else {
        state_ = State::Finished;
        if (gui_) gui_->onGameAborted("Соединение с хостом потеряно");
    }
}

void NetworkClient::startReconnecting() {
    state_ = State::Reconnecting;
    if (gui_) gui_->onOpponentDisconnected(timing_.pauseMs / 1000); // окно считает отсчёт само
    reconnectTimer_ = scheduler_->scheduleAfter(timing_.pauseMs, [this] {
        reconnectTimer_ = 0;
        giveUp("Не удалось вернуться в партию: хост не отвечает");
    });
    attemptReconnect();
}

// Одна попытка: новое соединение и hello с токеном
void NetworkClient::attemptReconnect() {
    retryTimer_ = 0;
    if (state_ != State::Reconnecting) return;

    IConnection* connection = factory_();
    if (!connection) {
        scheduleRetry();
        return;
    }
    attach(connection);
    proto::Hello hello;
    hello.resumeToken = token_;
    send(hello);

    // Если хост не ответил за отведённое время, бросаем эту попытку и пробуем снова
    connectTimer_ = scheduler_->scheduleAfter(timing_.connectTimeoutMs, [this] {
        connectTimer_ = 0;
        abandonAttempt();
    });
}

void NetworkClient::abandonAttempt() {
    if (state_ != State::Reconnecting) return;
    closeConnection();
    scheduleRetry();
}

void NetworkClient::scheduleRetry() {
    if (state_ != State::Reconnecting || retryTimer_ != 0) return;
    retryTimer_ = scheduler_->scheduleAfter(timing_.retryDelayMs, [this] { attemptReconnect(); });
}

// Хост принял нас обратно: тот же токен и та же сторона. Полное состояние партии придёт следом (sync).
void NetworkClient::resumeAfterReconnect(const proto::Welcome& m) {
    if (m.protocol != proto::kProtocolVersion || m.resumeToken != token_ || m.yourSymbol != mySymbol_) {
        fail("bad_welcome", "Хост прислал приветствие, не подходящее к этой партии");
        return;
    }
    cancelTimers();
    state_ = State::Playing;
    startHeartbeat();
    if (gui_) gui_->onOpponentReconnected();
}

// Конец: возвращаться больше не будем. Окну сообщаем, что партия прервана.
void NetworkClient::giveUp(const std::string& reason) {
    const bool wasFinished = (conn_ && state_ == State::Finished && gameOver_);

    cancelTimers();
    closeConnection();
    pendingMove_ = false;
    req_ = Request::None;

    const bool wasActive = (state_ == State::Playing || state_ == State::Reconnecting);
    state_ = State::Finished;

    if (wasActive && gui_) {
        gui_->onGameAborted(reason);
    } else if (wasFinished && gui_) {
        gui_->onOpponentDisconnected(0);
    }
}

void NetworkClient::cancelAttemptTimer() {
    if (connectTimer_ != 0 && scheduler_) scheduler_->cancel(connectTimer_);
    connectTimer_ = 0;
}

void NetworkClient::cancelTimers() {
    stopHeartbeat();
    cancelAttemptTimer();
    if (!scheduler_) return;
    if (reconnectTimer_ != 0) scheduler_->cancel(reconnectTimer_);
    reconnectTimer_ = 0;
    if (retryTimer_ != 0) scheduler_->cancel(retryTimer_);
    retryTimer_ = 0;
}