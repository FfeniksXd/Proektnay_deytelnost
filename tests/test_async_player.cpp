
#include <gtest/gtest.h>

#include "AsyncPlayer.h"
#include "GameSession.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>
#include <QThreadPool>

#include <functional>
#include <optional>

namespace {

// Ожидание условия с обработкой событий Qt.
bool waitFor(const std::function<bool()>& condition,
             int timeoutMs = 5000) {
    QElapsedTimer timer;
    timer.start();

    while (!condition() && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents();
        QThread::msleep(5);
    }

    return condition();
}

// Обрабатываем события после завершения фоновых задач.
void flushJobs() {
    QThreadPool::globalInstance()->waitForDone();

    QElapsedTimer timer;
    timer.start();

    while (timer.elapsed() < 250) {
        QCoreApplication::processEvents();
        QThread::msleep(5);
    }
}

const GameMode kClassic{"Classic", 3, 3, false};

} // namespace

// Ответ приходит асинхронно и содержит допустимый ход.
TEST(AsyncPlayerTest, ReturnsValidMoveAsynchronously) {
    Board board(3);
    GameRules rules(kClassic);
    AsyncPlayer player(1);

    board.set(1, 1, Cell::X);

    bool called = false;
    std::optional<Position> result;

    player.requestMove(board, rules, Cell::O,
        [&](std::optional<Position> move) {
            called = true;
            result = move;
        });

    EXPECT_FALSE(called);

    ASSERT_TRUE(waitFor([&] { return called; }));
    ASSERT_TRUE(result.has_value());

    EXPECT_TRUE(rules.isValidMove(board, *result));
}

// Ответ поступает в поток игровой сессии.
TEST(AsyncPlayerTest, CallbackRunsInSessionThread) {
    Board board(3);
    GameRules rules(kClassic);
    AsyncPlayer player(2);

    QThread* sessionThread = QThread::currentThread();
    QThread* callbackThread = nullptr;

    player.requestMove(board, rules, Cell::X,
        [&](std::optional<Position>) {
            callbackThread = QThread::currentThread();
        });

    ASSERT_TRUE(waitFor([&] {
        return callbackThread != nullptr;
    }));

    EXPECT_EQ(callbackThread, sessionThread);
}

// Отменённый запрос не вызывает обработчик результата.
TEST(AsyncPlayerTest, CancelSuppressesCallback) {
    Board board(3);
    GameRules rules(kClassic);
    AsyncPlayer player(1);

    int calls = 0;

    player.requestMove(board, rules, Cell::X,
        [&](std::optional<Position>) {
            ++calls;
        });

    player.cancel();

    flushJobs();

    EXPECT_EQ(calls, 0);
}

// Новый запрос заменяет предыдущий.
TEST(AsyncPlayerTest, NewRequestReplacesOldRequest) {
    Board board(3);
    GameRules rules(kClassic);
    AsyncPlayer player(2);

    int oldCalls = 0;
    int newCalls = 0;

    player.requestMove(board, rules, Cell::X,
        [&](std::optional<Position>) {
            ++oldCalls;
        });

    player.requestMove(board, rules, Cell::O,
        [&](std::optional<Position> move) {
            EXPECT_TRUE(move.has_value());
            ++newCalls;
        });

    ASSERT_TRUE(waitFor([&] {
        return newCalls > 0;
    }));

    flushJobs();

    EXPECT_EQ(oldCalls, 0);
    EXPECT_EQ(newCalls, 1);
}

// Уничтожение игрока безопасно при ожидающем запросе.
TEST(AsyncPlayerTest, DestroyWhileWaiting) {
    Board board(3);
    GameRules rules(kClassic);

    int calls = 0;

    {
        AsyncPlayer player(1);

        player.requestMove(board, rules, Cell::X,
            [&](std::optional<Position>) {
                ++calls;
            });
    }

    flushJobs();

    EXPECT_EQ(calls, 0);
}

// Сессия сначала применяет ход человека,
// затем получает асинхронный ответ бота.
TEST(AsyncPlayerTest, SessionAppliesMovesSeparately) {
    SessionConfig config{
        kClassic,
        PlayerType::Human,
        PlayerType::AI,
        1
    };

    auto session = createAsyncSession(config);
    session->start();

    ASSERT_TRUE(session->makeHumanMove({1, 1}));

    EXPECT_EQ(session->board().get(1, 1), Cell::X);
    EXPECT_EQ(session->history().size(), 1u);
    EXPECT_EQ(session->currentPlayer(), Cell::O);

    ASSERT_TRUE(waitFor([&] {
        return session->currentPlayer() == Cell::X;
    }));

    EXPECT_EQ(session->history().size(), 2u);
}

// Перезапуск не позволяет старому ответу изменить поле.
TEST(AsyncPlayerTest, RestartIgnoresPendingMove) {
    SessionConfig config{
        kClassic,
        PlayerType::Human,
        PlayerType::AI,
        1
    };

    auto session = createAsyncSession(config);
    session->start();

    ASSERT_TRUE(session->makeHumanMove({1, 1}));

    session->requestRestart();

    flushJobs();

    EXPECT_TRUE(session->history().empty());
    EXPECT_EQ(session->currentPlayer(), Cell::X);

    for (Cell cell : session->board().cells()) {
        EXPECT_EQ(cell, Cell::Empty);
    }
}

// Отмена хода во время ожидания ответа бота.
TEST(AsyncPlayerTest, UndoWhileWaiting) {
    SessionConfig config{
        kClassic,
        PlayerType::Human,
        PlayerType::AI,
        1
    };

    auto session = createAsyncSession(config);
    session->start();

    ASSERT_TRUE(session->makeHumanMove({1, 1}));

    session->requestUndo();

    flushJobs();

    EXPECT_TRUE(session->history().empty());
    EXPECT_EQ(session->currentPlayer(), Cell::X);
    EXPECT_EQ(session->board().get(1, 1), Cell::Empty);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    testing::InitGoogleTest(&argc, argv);

    return RUN_ALL_TESTS();
}
