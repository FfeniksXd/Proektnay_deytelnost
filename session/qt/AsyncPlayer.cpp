
#include "AsyncPlayer.h"
#include "GameSession.h"
#include "AIFactory.h"

#include <QThreadPool>
#include <atomic>
#include <utility>

// Данные одного запроса хода.
// После отмены могут продолжать существовать в рабочем потоке.
struct AsyncPlayer::Job {
    std::atomic<bool> cancelled{false};
    std::atomic<bool> ready{false};
    std::optional<Position> result;
};

AsyncPlayer::AsyncPlayer(int difficulty)
    : difficulty_(difficulty) {
    timer_.setInterval(100);

    QObject::connect(&timer_, &QTimer::timeout, &timer_, [this] {
        checkResult();
    });
}

AsyncPlayer::~AsyncPlayer() {
    cancel();
}

void AsyncPlayer::requestMove(const Board& board,
                              const GameRules& rules,
                              Cell self,
                              MoveCallback onMove) {
    cancel();

    job_ = std::make_shared<Job>();
    callback_ = std::move(onMove);

    auto job = job_;
    const int difficulty = difficulty_;

    // Рабочий поток получает собственные копии доски и правил.
    // Он не обращается к AsyncPlayer, GameSession или GUI.
    QThreadPool::globalInstance()->start(
        [job, board, rules, self, difficulty] {
            if (job->cancelled.load()) return;

            std::optional<Position> result;

            try {
                // Создаём существующего бота через фабрику.
                auto ai = createAI(difficulty);

                // Все текущие реализации ботов синхронные.
                // Но теперь они работают в отдельном потоке.
                ai->requestMove(board, rules, self,
                    [&result](std::optional<Position> move) {
                        result = move;
                    });

            } catch (...) {
                result = std::nullopt;
            }

            // Результат отменённого запроса больше не нужен.
            if (job->cancelled.load()) return;

            job->result = result;
            job->ready.store(true, std::memory_order_release);
        });

    // Результат будет обработан главным потоком.
    timer_.start();
}

void AsyncPlayer::checkResult() {
    if (!job_ || !job_->ready.load(std::memory_order_acquire)) {
        return;
    }

    auto result = job_->result;
    auto callback = std::move(callback_);

    timer_.stop();
    job_.reset();

    // Состояние очищено до вызова:
    // обработчик может инициировать следующий запрос.
    if (callback) callback(result);
}

void AsyncPlayer::cancel() {
    timer_.stop();

    if (job_) {
        job_->cancelled.store(true);
        job_.reset();
    }

    callback_ = nullptr;
}

std::unique_ptr<GameSession> createAsyncSession(
    const SessionConfig& config) {

    auto makePlayer = [&](PlayerType type)
        -> std::unique_ptr<IPlayer> {

        if (type == PlayerType::AI) {
            return std::make_unique<AsyncPlayer>(
                config.aiDifficulty
            );
        }

        return nullptr;
    };

    return std::make_unique<GameSession>(
        config.mode,
        makePlayer(config.playerX),
        makePlayer(config.playerO)
    );
}
