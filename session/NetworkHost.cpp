#include "NetworkHost.h"
#include <algorithm>
#include <iomanip>
#include <random>
#include <sstream>
#include <utility>
#include <variant>

namespace {

bool realCoinFlip() {
    static std::mt19937 gen{std::random_device{}()};
    return std::uniform_int_distribution<int>(0, 1)(gen) == 0;
}

// Не криптографический, для игры в частной сети достаточно
std::string randomToken() {
    static std::mt19937_64 gen{std::random_device{}()};
    std::ostringstream out;
    out << std::hex << std::setfill('0')
        << std::setw(16) << gen() << std::setw(16) << gen();
    return out.str();
}

} // namespace

NetworkHost::NetworkHost(GameMode mode, HostOptions options)
    : mode_(mode), options_(std::move(options)), rules_(mode), emptyBoard_(mode.boardSize) {
    scheduler_ = options_.scheduler;
    timing_ = options_.timing;
    if (scheduler_) {
        heartbeat_ = std::make_unique<Heartbeat>(
            *scheduler_, timing_.pingIntervalMs, timing_.silenceLimitMs,
            [this] { sendToClient(proto::Ping{}); },
            [this] { onSilence(); });
    }
}

NetworkHost::~NetworkHost() {
    stopHeartbeat();
    cancelPauseTimer();
    if (scheduler_) {
        for (auto& entry : helloTimers_) scheduler_->cancel(entry.second);
    }
    // Соединения живут дольше хоста: отцепляем обработчики, чтобы они не вызвали мёртвый объект
    auto detach = [](IConnection* c) {
        c->setOnLine(nullptr);
        c->setOnClosed(nullptr);
    };
    if (active_) {
        detach(active_);
        active_->close();
    }
    for (IConnection* c : pending_) detach(c);
}

NetworkHost::State NetworkHost::state() const { return state_; }

// ======================= Соединения =======================

void NetworkHost::acceptConnection(IConnection& connection) {
    IConnection* c = &connection;
    pending_.push_back(c);
    c->setOnLine([this, c](const std::string& line) { onLine(c, line); });
    c->setOnClosed([this, c] { onClosed(c); });

    // Новое соединение обязано прислать hello вовремя, иначе закрываем (не даём занять хост)
    if (scheduler_) {
        helloTimers_[c] = scheduler_->scheduleAfter(timing_.helloTimeoutMs, [this, c] {
            helloTimers_.erase(c);
            if (isPending(c)) reject(c, "hello_timeout", "hello was not received in time");
        });
    }
}

bool NetworkHost::isPending(IConnection* connection) const {
    return std::find(pending_.begin(), pending_.end(), connection) != pending_.end();
}

void NetworkHost::removePending(IConnection* connection) {
    pending_.erase(std::remove(pending_.begin(), pending_.end(), connection), pending_.end());
    auto timer = helloTimers_.find(connection);
    if (timer != helloTimers_.end()) {
        if (scheduler_) scheduler_->cancel(timer->second);
        helloTimers_.erase(timer);
    }
}

void NetworkHost::sendTo(IConnection* connection, const proto::Message& message) {
    if (connection) connection->send(proto::encode(message));
}

void NetworkHost::sendToClient(const proto::Message& message) {
    sendTo(active_, message);
}

// Отказ: сообщаем причину и закрываем соединение
void NetworkHost::reject(IConnection* connection, const std::string& code, const std::string& text) {
    sendTo(connection, proto::Error{code, text});
    removePending(connection);
    connection->close();
}

void NetworkHost::dropActive() {
    IConnection* c = active_;
    active_ = nullptr;
    request_ = Request::None;
    stopHeartbeat();
    if (c) c->close();
}

void NetworkHost::abortGame(const std::string& reason) {
    request_ = Request::None;
    cancelPauseTimer();
    if (state_ != State::Playing && state_ != State::Paused) return;
    state_ = State::Finished;
    if (gui_) gui_->onGameAborted(reason);
}

void NetworkHost::onLine(IConnection* connection, const std::string& line) {
    if (connection == active_) {
        if (heartbeat_) heartbeat_->onReceived(); // любое сообщение доказывает, что клиент жив
        onActiveLine(line);
    } else if (isPending(connection)) {
        onPendingLine(connection, line);
    }
    // иначе это уже отброшенное соединение: игнорируем
}

void NetworkHost::onClosed(IConnection* connection) {
    if (connection == active_) {
        active_ = nullptr;
        request_ = Request::None;
        stopHeartbeat();
        connectionLost();
    } else {
        removePending(connection);
    }
}

// ----- Новое соединение: ждём hello -----

void NetworkHost::onPendingLine(IConnection* connection, const std::string& line) {
    proto::DecodeResult r = proto::decode(line);
    if (!r.message) {
        reject(connection, "bad_message", r.error);
        return;
    }
    const proto::Hello* hello = std::get_if<proto::Hello>(&*r.message);
    if (!hello) {
        reject(connection, "unexpected_message", "expected hello");
        return;
    }
    if (hello->protocol != proto::kProtocolVersion) {
        reject(connection, "version_mismatch",
               "supported protocol version: " + std::to_string(proto::kProtocolVersion));
        return;
    }

    switch (state_) {
        case State::Finished:
            reject(connection, "game_finished", "the game is already over");
            return;
        case State::WaitingForClient:
            if (hello->resumeToken) {
                reject(connection, "unknown_session", "no such game");
                return;
            }
            removePending(connection);
            startGameWith(connection);
            return;
        case State::Playing:
        case State::Paused:
            // Партия идёт (или стоит на паузе): посторонних не пускаем. Исключение: верный токен доказывает,
            // что это тот же игрок (например, хост ещё не заметил обрыв старого соединения).
            if (hello->resumeToken && *hello->resumeToken == token_) {
                removePending(connection);
                resumeWith(connection);
            } else {
                reject(connection, "game_in_progress", "another player is already connected");
            }
            return;
    }
}

void NetworkHost::startGameWith(IConnection* connection) {
    active_ = connection;

    bool hostIsX = true;
    switch (options_.side) {
        case HostSide::X: hostIsX = true; break;
        case HostSide::O: hostIsX = false; break;
        case HostSide::Random:
            hostIsX = options_.coinFlip ? options_.coinFlip() : realCoinFlip();
            break;
    }
    remoteSymbol_ = hostIsX ? Cell::O : Cell::X;
    token_ = options_.makeToken ? options_.makeToken() : randomToken();

    auto remote = std::make_unique<RemotePlayer>();
    remote_ = remote.get();
    if (hostIsX) {
        session_ = std::make_unique<GameSession>(mode_, nullptr, std::move(remote));
    } else {
        session_ = std::make_unique<GameSession>(mode_, std::move(remote), nullptr);
    }
    session_->setObserver(this);
    state_ = State::Playing;
    moveCount_ = 0;

    proto::Welcome welcome;
    welcome.mode = mode_;
    welcome.yourSymbol = remoteSymbol_;
    welcome.resumeToken = token_;
    sendToClient(welcome);
    startHeartbeat();

    if (gui_) gui_->onGameStarted(hostIsX ? Cell::X : Cell::O);
    session_->start(); // welcome уже отправлен: клиент получит события после него
}

void NetworkHost::resumeWith(IConnection* connection) {
    IConnection* old = active_;
    active_ = connection;       // события старого соединения теперь игнорируются
    if (old) old->close();
    request_ = Request::None;   // запросы, отправленные по старому соединению, потеряны

    const bool wasPaused = (state_ == State::Paused);
    if (wasPaused) {
        cancelPauseTimer();
        state_ = State::Playing;
    }

    proto::Welcome welcome;
    welcome.mode = mode_;
    welcome.yourSymbol = remoteSymbol_;
    welcome.resumeToken = token_;
    sendToClient(welcome);

    sendToClient(makeSync());
    startHeartbeat();           // для нового соединения тишину считаем заново
    if (wasPaused && gui_) gui_->onOpponentReconnected();
}

// ----- Подтверждённый клиент -----

void NetworkHost::onActiveLine(const std::string& line) {
    proto::DecodeResult r = proto::decode(line);
    if (!r.message) {
        sendToClient(proto::Error{"bad_message", r.error});
        dropActive();

        if (state_ == State::Finished) {
            connectionLost();
        } else {
            abortGame("Соперник прислал неразборчивое сообщение");
        }
        return;
    }
    const proto::Message& m = *r.message;

    if (const proto::Move* move = std::get_if<proto::Move>(&m)) {
        onClientMove(move->pos);
    } else if (std::holds_alternative<proto::Ping>(m)) {
        sendToClient(proto::Pong{});
    } else if (std::holds_alternative<proto::Pong>(m)) {
        // проверка живости (часть Б)
    } else if (std::holds_alternative<proto::Bye>(m)) {
        dropActive();

        if (state_ == State::Finished) {
            connectionLost();
        } else {
            abortGame("Соперник вышел из игры");
        }
    } else if (const proto::UndoRequest* u = std::get_if<proto::UndoRequest>(&m)) {
        onClientUndoRequest(u->moveNo);
    } else if (const proto::UndoResponse* u = std::get_if<proto::UndoResponse>(&m)) {
        onClientUndoResponse(*u);
    } else if (std::holds_alternative<proto::RestartRequest>(m)) {
        onClientRestartRequest();
    } else if (const proto::RestartResponse* r = std::get_if<proto::RestartResponse>(&m)) {
        onClientRestartResponse(r->accept);
    } else {
        sendToClient(proto::Error{"unexpected_message", "this message is not expected from a client"});
    }
}

// Ход клиента. Допустимость проверяет хост ДО передачи сессии: недопустимый ход,
// отданный сессии, остановил бы партию.
void NetworkHost::onClientMove(Position pos) {
    if (state_ != State::Playing) {
        sendToClient(proto::MoveRejected{proto::RejectReason::GameOver});
    } else if (request_ != Request::None) {
        sendToClient(proto::MoveRejected{proto::RejectReason::NotYourTurn}); // идёт запрос отмены/перезапуска
    } else if (!remote_ || !remote_->isWaiting()) {
        sendToClient(proto::MoveRejected{proto::RejectReason::NotYourTurn});
    } else if (!rules_.isValidMove(session_->board(), pos)) {
        sendToClient(proto::MoveRejected{proto::RejectReason::InvalidCell});
    } else {
        remote_->submitMove(pos); // дальше сессия сама пришлёт onMoveApplied
    }
}

// ======================= IGameController =======================

void NetworkHost::setObserver(IGameObserver* observer) { gui_ = observer; }

void NetworkHost::start() {
    // Партия начинается, когда подключается клиент (см. acceptConnection).
}

bool NetworkHost::makeHumanMove(Position p) {
    if (request_ != Request::None) return false; // пока запрос ждёт ответа, ходить нельзя
    return state_ == State::Playing && session_ && session_->makeHumanMove(p);
}

// Отменить мой последний ход: нужно согласие клиента
void NetworkHost::requestUndo() {
    if (state_ != State::Playing || request_ != Request::None || !active_) return;
    if (moveCount_ == 0 || session_->currentPlayer() != remoteSymbol_) return; // последним ходил не хост
    request_ = Request::UndoFromHost;
    requestMoveNo_ = moveCount_;
    sendToClient(proto::UndoRequest{moveCount_});
}

// Ответ окна хоста на запрос отмены от клиента
void NetworkHost::respondToUndo(bool accept) {
    if (request_ != Request::UndoFromClient) return;
    if (accept) {
        applyUndo();
    } else {
        request_ = Request::None;
        sendToClient(proto::UndoDeclined{requestMoveNo_});
    }
}

void NetworkHost::requestRestart() {
    if (!canRestart() || request_ != Request::None) return;
    request_ = Request::RestartFromHost;
    sendToClient(proto::RestartRequest{});
}

void NetworkHost::respondToRestart(bool accept) {
    if (request_ != Request::RestartFromClient) return;
    if (accept) {
        doRestart();
    } else {
        request_ = Request::None;
        sendToClient(proto::RestartDeclined{});
    }
}

const Board& NetworkHost::board() const {
    return session_ ? session_->board() : emptyBoard_;
}

Cell NetworkHost::currentPlayer() const {
    return session_ ? session_->currentPlayer() : Cell::X;
}

bool NetworkHost::isGameOver() const {
    return session_ && session_->isGameOver();
}

std::optional<Cell> NetworkHost::winner() const {
    if (!session_) return std::nullopt;
    return session_->winner();
}

// ======================= События сессии =======================
// Сессия -> окно хоста, а часть событий ещё и клиенту по сети.

void NetworkHost::onBoardChanged(const Board& board) {
    if (gui_) gui_->onBoardChanged(board);
}

void NetworkHost::onTurnChanged(Cell currentPlayer) {
    if (gui_) gui_->onTurnChanged(currentPlayer);
}

void NetworkHost::onMoveApplied(const MoveRecord& move, int moveNo) {
    moveCount_ = moveNo;
    sendToClient(proto::MoveApplied{moveNo, move.player, move.pos});
    if (gui_) gui_->onMoveApplied(move, moveNo);
}

void NetworkHost::onGameOver(std::optional<Cell> winner) {
    state_ = State::Finished;
    sendToClient(proto::GameOver{winner});
    if (gui_) gui_->onGameOver(winner);
}

void NetworkHost::onThinkingChanged(Cell player, bool thinking) {
    if (gui_) gui_->onThinkingChanged(player, thinking);
}
void NetworkHost::onPlayerStalled(Cell player) { if (gui_) gui_->onPlayerStalled(player); }
void NetworkHost::onUndoRequested() { if (gui_) gui_->onUndoRequested(); }
void NetworkHost::onUndoDeclined() { if (gui_) gui_->onUndoDeclined(); }
void NetworkHost::onRestartRequested() { if (gui_) gui_->onRestartRequested(); }
void NetworkHost::onRestartDeclined() { if (gui_) gui_->onRestartDeclined(); }
void NetworkHost::onOpponentDisconnected(int secondsLeft) {
    if (gui_) gui_->onOpponentDisconnected(secondsLeft);
}
void NetworkHost::onOpponentReconnected() { if (gui_) gui_->onOpponentReconnected(); }
void NetworkHost::onGameAborted(const std::string& reason) { if (gui_) gui_->onGameAborted(reason); }
void NetworkHost::onError(const std::string& code, const std::string& text) {
    if (gui_) gui_->onError(code, text);
}

// ======================= Отмена и перезапуск =======================

Cell NetworkHost::hostSymbol() const {
    return remoteSymbol_ == Cell::X ? Cell::O : Cell::X;
}

// Перезапуск возможен, пока клиент на связи и партия идёт или закончилась (но не прервана)
bool NetworkHost::canRestart() const {
    return active_ && session_ &&
           (state_ == State::Playing || (state_ == State::Finished && session_->isGameOver()));
}

proto::Sync NetworkHost::makeSync() const {
    proto::Sync sync;
    sync.board = session_->board().cells();
    sync.currentPlayer = session_->currentPlayer();
    sync.moveCount = moveCount_;
    sync.gameOver = session_->isGameOver();
    sync.winner = session_->winner();
    return sync;
}

// Клиент просит отменить его последний ход
void NetworkHost::onClientUndoRequest(int moveNo) {
    // Запрос верен, только если номер совпадает с последним ходом (иначе он устарел:
    // например, хост успел сходить) и последним действительно ходил клиент.
    const bool valid = state_ == State::Playing && request_ == Request::None &&
                       moveNo > 0 && moveNo == moveCount_ &&
                       session_->currentPlayer() == hostSymbol();
    if (!valid) {
        sendToClient(proto::UndoDeclined{moveNo});
        return;
    }
    request_ = Request::UndoFromClient;
    requestMoveNo_ = moveNo;
    if (gui_) gui_->onUndoRequested(); // ответит окно: respondToUndo(...)
}

// Клиент ответил на наш запрос отмены
void NetworkHost::onClientUndoResponse(const proto::UndoResponse& response) {
    if (request_ != Request::UndoFromHost || response.moveNo != requestMoveNo_) return;
    if (response.accept && state_ == State::Playing && moveCount_ == requestMoveNo_) {
        applyUndo();
    } else {
        request_ = Request::None;
        if (gui_) gui_->onUndoDeclined();
    }
}

// Откат согласован: откатываем один ход, клиенту сообщаем и присылаем полное состояние
void NetworkHost::applyUndo() {
    request_ = Request::None;
    session_->undoLastMove();
    --moveCount_;
    sendToClient(proto::UndoApplied{moveCount_});
    sendToClient(makeSync());
}

void NetworkHost::onClientRestartRequest() {
    if (!canRestart()) {
        sendToClient(proto::RestartDeclined{});
        return;
    }
    if (request_ == Request::RestartFromHost) {
        doRestart();            // оба хотят начать заново: согласие не нужно
        return;
    }
    if (request_ != Request::None) {
        sendToClient(proto::RestartDeclined{}); // уже идёт другой запрос
        return;
    }
    request_ = Request::RestartFromClient;
    if (gui_) gui_->onRestartRequested(); // ответит окно: respondToRestart(...)
}

void NetworkHost::onClientRestartResponse(bool accept) {
    if (request_ != Request::RestartFromHost) return;
    if (accept && canRestart()) {
        doRestart();
    } else {
        request_ = Request::None;
        if (gui_) gui_->onRestartDeclined();
    }
}

// Перезапуск согласован: стороны меняются местами, партия начинается заново
void NetworkHost::doRestart() {
    request_ = Request::None;
    session_->swapSides();
    remoteSymbol_ = hostSymbol();   // клиент теперь играет за прежнюю сторону хоста
    state_ = State::Playing;
    moveCount_ = 0;

    sendToClient(proto::RestartApplied{remoteSymbol_});
    if (gui_) gui_->onGameStarted(hostSymbol());
    session_->start();
}

// ======================= Ping, пауза, таймауты =======================

void NetworkHost::startHeartbeat() {
    if (heartbeat_) heartbeat_->start();
}

void NetworkHost::stopHeartbeat() {
    if (heartbeat_) heartbeat_->stop();
}

// От клиента слишком долго ничего нет: считаем соединение потерянным
void NetworkHost::onSilence() {
    if (!active_) return;
    dropActive();
    connectionLost();
}

// Связь с клиентом пропала (закрыта или молчит). Если есть таймеры, ставим партию
// на паузу и даём клиенту время вернуться, иначе сразу прерываем.
void NetworkHost::connectionLost() {
    // Партия уже закончилась, но теперь недоступен и перезапуск
    if (state_ == State::Finished) {
        if (session_ && session_->isGameOver() && gui_) {
            gui_->onOpponentDisconnected(0);
        }
        return;
    }

    if (state_ != State::Playing) return;

    if (scheduler_) {
        enterPause();
    } else {
        abortGame("Соединение с соперником потеряно");
    }
}

void NetworkHost::enterPause() {
    state_ = State::Paused;
    request_ = Request::None;
    cancelPauseTimer();
    if (gui_) gui_->onOpponentDisconnected(timing_.pauseMs / 1000); // окно считает обратный отсчёт само
    pauseTimer_ = scheduler_->scheduleAfter(timing_.pauseMs, [this] {
        pauseTimer_ = 0;
        abortGame("Соперник не вернулся в партию");
    });
}

void NetworkHost::cancelPauseTimer() {
    if (pauseTimer_ != 0 && scheduler_) scheduler_->cancel(pauseTimer_);
    pauseTimer_ = 0;
}