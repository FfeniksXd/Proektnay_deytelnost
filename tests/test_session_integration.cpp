#include <gtest/gtest.h>
#include "GameSession.h"
#include "EasyAI.h"
#include <memory>
#include <optional>

// =========================================================================
// Вспомогательный класс: Заглушка для "Асинхронного игрока" (ИИ)
// Нужна, чтобы проверить, что GameSession умеет ждать ответа
// =========================================================================
class MockAsyncPlayer : public IPlayer {
public:
    MoveCallback pendingCallback;

    void requestMove(const Board&, const GameRules&, Cell, MoveCallback onMove) override {
        // Не отвечаем сразу, а сохраняем колбэк, чтобы ответить вручную из теста
        pendingCallback = onMove;
    }

    void cancel() override {
        pendingCallback = nullptr;
    }

    // Метод для теста: принудительно заставить ИИ "сходить"
    void triggerMove(std::optional<Position> p) {
        if (pendingCallback) {
            auto cb = pendingCallback;
            pendingCallback = nullptr;
            cb(p);
        }
    }
};

// =========================================================================
// ТЕСТ 1: Проверка контракта IPlayer (Асинхронность)
// =========================================================================
TEST(GameSessionIntegration, AsyncPlayerContract) {
    GameMode mode{"Classic", 3, 3, false};
    
    // Создаем игрока-заглушку для O (ИИ) и nullptr для X (человек)
    auto mockAI = std::make_unique<MockAsyncPlayer>();
    MockAsyncPlayer* aiPtr = mockAI.get(); // Сохраняем указатель для управления из теста
    
    GameSession session(mode, nullptr, std::move(mockAI));
    session.start();

    // 1. Проверяем, что первым ходит человек (X)
    EXPECT_EQ(session.currentPlayer(), Cell::X);

    // 2. Человек делает ход
    session.makeHumanMove({0, 0});

    // 3. Теперь очередь ИИ (O). GameSession должна была вызвать requestMove.
    EXPECT_EQ(session.currentPlayer(), Cell::O);
    
    // 4. ИИ "думает" (мы пока не вызываем triggerMove). 
    // Пытаемся сходить за человека — сессия должна отклонить ход, так как сейчас не его очередь.
    EXPECT_FALSE(session.makeHumanMove({1, 1}));

    // 5. Заставляем ИИ ответить
    aiPtr->triggerMove(Position{1, 1});
    
    // 6. Проверяем, что ход ИИ применился, и очередь вернулась к человеку
    EXPECT_EQ(session.board().get(1, 1), Cell::O);
    EXPECT_EQ(session.currentPlayer(), Cell::X);
}

// =========================================================================
// ТЕСТ 2: Проверка GameSession::applyMove (Невалидные ходы)
// =========================================================================
TEST(GameSessionIntegration, RejectsInvalidMoves) {
    GameMode mode{"Classic", 3, 3, false};
    // Играют два человека (оба nullptr)
    GameSession session(mode, nullptr, nullptr);
    session.start();

    // 1. Ход за пределы доски (индекс 3 на поле 3х3)
    EXPECT_FALSE(session.makeHumanMove({3, 3}));
    // 2. Ход с отрицательными координатами
    EXPECT_FALSE(session.makeHumanMove({-1, 0}));

    // 3. Нормальный ход
    EXPECT_TRUE(session.makeHumanMove({0, 0}));

    // 4. Попытка сходить в занятую клетку
    // (Сейчас очередь O, поэтому передаем ход от лица O)
    EXPECT_FALSE(session.makeHumanMove({0, 0}));

    // Проверяем, что доска не изменилась после невалидных попыток
    EXPECT_EQ(session.board().get(0, 0), Cell::X);
    EXPECT_EQ(session.board().get(3, 3), Cell::Empty); // Board::get вернет Empty для выхода за границы
}

// =========================================================================
// ТЕСТ 3: Проверка отката хода (undo)
// =========================================================================
TEST(GameSessionIntegration, RequestUndoWorks) {
    GameMode mode{"Classic", 3, 3, false};
    GameSession session(mode, nullptr, nullptr);
    session.start();

    // X ходит, O ходит
    session.makeHumanMove({0, 0});
    session.makeHumanMove({1, 1});

    // Сейчас очередь X. Оба хода на доске.
    EXPECT_EQ(session.board().get(0, 0), Cell::X);
    EXPECT_EQ(session.board().get(1, 1), Cell::O);
    EXPECT_EQ(session.currentPlayer(), Cell::X);

    // X запрашивает отмену (в локальной игре это происходит мгновенно)
    session.requestUndo();

    // Должен откатиться только последний ход (O). Очередь снова к O.
    EXPECT_EQ(session.board().get(1, 1), Cell::Empty); // Клетка O очищена
    EXPECT_EQ(session.board().get(0, 0), Cell::X);     // Клетка X осталась
    EXPECT_EQ(session.currentPlayer(), Cell::O);       // Теперь ходит O
}

// =========================================================================
// ТЕСТ 4: Режим Misere через GameSession
// =========================================================================
TEST(GameSessionIntegration, MisereWinConditions) {
    GameMode mode{"Misere", 3, 3, true}; // Включаем мизер
    GameSession session(mode, nullptr, nullptr);
    session.start();

    // X строит линию (0,0), (0,1), (0,2)
    session.makeHumanMove({0, 0}); // X
    session.makeHumanMove({1, 0}); // O (неважно)
    session.makeHumanMove({0, 1}); // X
    session.makeHumanMove({1, 1}); // O (неважно)
    session.makeHumanMove({0, 2}); // X построил линию!

    // Игра должна быть окончена
    EXPECT_TRUE(session.isGameOver());
    
    // В мизере победил тот, кто НЕ строил линию (то есть O)
    ASSERT_TRUE(session.winner().has_value());
    EXPECT_EQ(session.winner().value(), Cell::O);
}

// =========================================================================
// ТЕСТ 5: Проверка больших полей (5х5, нужно 4 в ряд)
// =========================================================================
TEST(GameSessionIntegration, FiveByFiveRequiresFourInARow) {
    // Поле 5х5. Благодаря вашей логике в GameRules, winLength автоматически станет 4
    GameMode mode{"Big", 5, 5, false}; 
    GameSession session(mode, nullptr, nullptr);
    session.start();

    // X ставит 3 в ряд
    session.makeHumanMove({0, 0}); // X
    session.makeHumanMove({1, 0}); // O
    session.makeHumanMove({0, 1}); // X
    session.makeHumanMove({1, 1}); // O
    session.makeHumanMove({0, 2}); // X (3 в ряд)

    // 3 в ряд на поле 5х5 — это НЕ победа
    EXPECT_FALSE(session.isGameOver());
    EXPECT_FALSE(session.winner().has_value());

    // Игрок O мешает, но X все равно ставит 4-й
    session.makeHumanMove({1, 2}); // O
    session.makeHumanMove({0, 3}); // X (4 в ряд)

    // Теперь победа!
    EXPECT_TRUE(session.isGameOver());
    ASSERT_TRUE(session.winner().has_value());
    EXPECT_EQ(session.winner().value(), Cell::X);
}