
#pragma once

#include "IPlayer.h"
#include <QTimer>
#include <memory>

class GameSession;
struct SessionConfig;

// Асинхронная обёртка над существующими алгоритмами ИИ.
// Вычисления выполняются в пуле потоков, результат принимается
// в потоке, которому принадлежит игровая сессия.
class AsyncPlayer final : public IPlayer {
public:
    explicit AsyncPlayer(int difficulty);
    ~AsyncPlayer() override;

    void requestMove(const Board& board, const GameRules& rules,
                     Cell self, MoveCallback onMove) override;

    void cancel() override;

private:
    struct Job;

    int difficulty_;
    QTimer timer_;
    std::shared_ptr<Job> job_;
    MoveCallback callback_;

    void checkResult();
};

// Создать локальную сессию с асинхронными ботами.
std::unique_ptr<GameSession> createAsyncSession(const SessionConfig& config);
