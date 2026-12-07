
#include "GameSession.h"
#include "AIFactory.h"
#include <utility>

namespace {
// Человек представлен пустым указателем (за него ходит GUI), ИИ создаёт фабрика
std::unique_ptr<IPlayer> makePlayer(PlayerType type, int difficulty) {
    if (type == PlayerType::AI) {
        return createAI(difficulty);
    }
    return nullptr;
}
} // namespace

GameSession::GameSession(SessionConfig config)
    : GameSession(config.mode,
                  makePlayer(config.playerX, config.aiDifficulty),
                  makePlayer(config.playerO, config.aiDifficulty)) {}

GameSession::GameSession(GameMode mode, std::unique_ptr<IPlayer> playerX,
                         std::unique_ptr<IPlayer> playerO)
    : rules_(mode), board_(mode.boardSize),
      currentPlayer_(Cell::X), isGameOver_(false), winner_(std::nullopt), observer_(nullptr),
      playerX_(std::move(playerX)), playerO_(std::move(playerO)) {}

GameSession::~GameSession() {
    *alive_ = false;       // запоздалые ответы больше не должны обращаться к сессии
    observer_ = nullptr;   // при уничтожении не уведомляем GUI
    resetPending();
}

void GameSession::setObserver(IGameObserver* observer) {
    observer_ = observer;
}

void GameSession::start() {
    resetPending();
    board_.reset();
    history_.clear();
    currentPlayer_ = Cell::X;
    isGameOver_ = false;
    winner_ = std::nullopt;

    resumeRestoredGame();
}

bool GameSession::restore(const std::vector<Position>& moves) {
    Board recovered(board_.size());
    Cell side = Cell::X;
    std::vector<MoveRecord> history;
    for (Position move : moves) {
        if (!rules_.isValidMove(recovered, move)) return false;
        recovered.set(move.row, move.col, side);
        if (rules_.isGameOver(recovered)) return false;
        history.push_back({move, side});
        side = side == Cell::X ? Cell::O : Cell::X;
    }
    resetPending();
    board_ = std::move(recovered);
    history_ = std::move(history);
    currentPlayer_ = side;
    isGameOver_ = false;
    winner_.reset();
    return true;
}

void GameSession::resumeRestoredGame() {
    notifyBoardChanged();
    notifyTurnChanged();
    advance();
}

// ИИ текущего игрока или nullptr, если сейчас ходит человек
IPlayer* GameSession::currentAI() const {
    return currentPlayer_ == Cell::X ? playerX_.get() : playerO_.get();
}

// Единственное место, где ход ставится на доску.
// Не знает, кто прислал ход (человек, ИИ, сеть) - ему это не важно.
bool GameSession::applyMove(Position p) {
    if (isGameOver_ || !rules_.isValidMove(board_, p)) return false;

    board_.set(p.row, p.col, currentPlayer_);
    history_.push_back({p, currentPlayer_}); // пишем ДО смены очереди
    notifyBoardChanged();
    if (observer_) observer_->onMoveApplied(history_.back(), static_cast<int>(history_.size()));

    checkGameEnd();
    // Если игра закончилась, очередь не меняем:
    // currentPlayer_ остаётся тем, кто сделал последний ход
    if (!isGameOver_) {
        currentPlayer_ = (currentPlayer_ == Cell::X) ? Cell::O : Cell::X;
        notifyTurnChanged();
    }
    return true;
}

// Пока ходит не человек, запрашиваем ходы.
// Игрок может ответить сразу (внутри requestMove) или позже; в обоих случаях
// стек не растёт: повторный вход в advance() запрещён флагом advancing_.
void GameSession::advance() {
    if (advancing_) return;
    advancing_ = true;

    while (!isGameOver_ && !waiting_ && !stalled_) {
        IPlayer* player = currentAI();
        if (!player) break; // очередь человека

        waiting_ = true;
        const std::uint64_t id = ++requestId_;
        player->requestMove(board_, rules_, currentPlayer_,
            [this, id, alive = alive_](std::optional<Position> move) {
                if (*alive) onMoveReady(id, move);
            });
        // Ответил сразу: waiting_ уже false, цикл пойдёт дальше.
        // Ответит позже: сообщаем GUI, что игрок думает; цикл закончится,
        // а onMoveReady продолжит цепочку.
        if (waiting_) setThinking(true);
    }

    advancing_ = false;
}

void GameSession::onMoveReady(std::uint64_t id, std::optional<Position> move) {
    // Устаревший (позиция уже изменилась) или повторный ответ
    if (id != requestId_ || !waiting_) return;
    waiting_ = false;
    setThinking(false);

    if (!move || !applyMove(*move)) {
        stalled_ = true; // игрок не справился: перестаём его спрашивать
        if (observer_) observer_->onPlayerStalled(currentPlayer_);
        return;
    }
    advance();
}

// Сбросить ожидание: ответы на уже отправленные запросы станут устаревшими
void GameSession::resetPending() {
    ++requestId_;
    waiting_ = false;
    setThinking(false);
    stalled_ = false;
    if (playerX_) playerX_->cancel();
    if (playerO_) playerO_->cancel();
}

// Сообщить GUI, что игрок начал или закончил думать (только при смене состояния)
void GameSession::setThinking(bool thinking) {
    if (thinking == thinkingShown_) return;
    thinkingShown_ = thinking;
    if (thinking) thinkingPlayer_ = currentPlayer_;
    if (observer_) observer_->onThinkingChanged(thinkingPlayer_, thinking);
}

bool GameSession::makeHumanMove(Position p) {
    // Игра закончена или сейчас ход ИИ
    if (isGameOver_ || currentAI()) return false;

    if (!applyMove(p)) return false;

    // После хода человека даём ответить ИИ
    advance();
    return true;
}

void GameSession::checkGameEnd() {
    auto win = rules_.winner(board_);
    if (win) {
        isGameOver_ = true;
        winner_ = win;
        if (observer_) observer_->onGameOver(winner_);
    } else if (rules_.isDraw(board_)) {
        isGameOver_ = true;
        winner_ = std::nullopt;
        if (observer_) observer_->onGameOver(winner_);
    }
}

void GameSession::notifyBoardChanged() {
    if (observer_) observer_->onBoardChanged(board_);
}

void GameSession::notifyTurnChanged() {
    if (observer_) observer_->onTurnChanged(currentPlayer_);
}

// Откат: убираем ходы, пока очередь не вернётся к человеку.
// Человек vs человек: откатывается 1 ход. Человек vs ИИ: пара ходов.
// Если ИИ ещё думает, откатывается только ход человека, ответ ИИ станет устаревшим.
bool GameSession::canUndo() const {
    // When the bot opens as X, its opening move is the starting position for O.
    return !history_.empty() && !(playerX_ && (playerO_ || history_.size() == 1));
}

void GameSession::requestUndo() {
    if (!canUndo()) return;

    resetPending();

    do {
        MoveRecord last = history_.back();
        history_.pop_back();
        board_.set(last.pos.row, last.pos.col, Cell::Empty);
        currentPlayer_ = last.player; // очередь берём из записи, а не «переключаем»
    } while (!history_.empty() && currentAI());

    isGameOver_ = false;
    winner_ = std::nullopt;

    // Сначала сообщаем о результате отката...
    notifyBoardChanged();
    notifyTurnChanged();

    // ...и только потом даём ИИ ходить (нужно, если ИИ ходил первым)
    advance();
}

// В локальной игре соперник-человек не присылает запросов на отмену, поэтому
// отвечать некому. Метод нужен для общего интерфейса (в сетевой игре он работает).
void GameSession::respondToUndo(bool /*accept*/) {}

void GameSession::requestRestart() {
    start();
}

void GameSession::respondToRestart(bool /*accept*/) {}

const Board& GameSession::board() const { return board_; }
Cell GameSession::currentPlayer() const { return currentPlayer_; }
bool GameSession::isGameOver() const { return isGameOver_; }
std::optional<Cell> GameSession::winner() const { return winner_; }

bool GameSession::undoLastMove() {
    if (history_.empty()) return false;

    resetPending(); // ответы на уже отправленные запросы станут устаревшими

    MoveRecord last = history_.back();
    history_.pop_back();
    board_.set(last.pos.row, last.pos.col, Cell::Empty);
    currentPlayer_ = last.player;
    isGameOver_ = false;
    winner_ = std::nullopt;

    notifyBoardChanged();
    notifyTurnChanged();
    advance(); // если очередь у удалённого игрока, сессия снова ждёт его ход
    return true;
}

void GameSession::swapSides() {
    std::swap(playerX_, playerO_);
}
