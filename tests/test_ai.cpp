#include <gtest/gtest.h>
#include "Board.h"
#include "GameRules.h"
#include "EasyAI.h"
#include "MediumAI.h"
#include "HardAI.h"
#include "GameSession.h"
#include "AIFactory.h"
#include <memory>
#include <chrono>
#include <thread>
#include <optional>

// =========================================================================
// Вспомогательные функции и классы для тестов
// =========================================================================

// Хелпер для запуска ИИ и получения его хода
Position getAIMove(IPlayer& ai, const Board& board, const GameRules& rules, Cell self) {
    Position chosen{-1, -1};
    bool called = false;
    ai.requestMove(board, rules, self, [&](std::optional<Position> p) {
        called = true;
        if (p) chosen = *p;
    });
    // Проверяем, что ИИ синхронно ответил
    EXPECT_TRUE(called); 
    return chosen;
}

// Заглушка для наблюдателя, чтобы перехватывать конец игры
class GameSessionObserverMock : public IGameObserver {
public:
    bool gameOver = false;
    std::optional<Cell> winner;
    
    void onBoardChanged(const Board&) override {}
    void onTurnChanged(Cell) override {}
    void onGameOver(std::optional<Cell> w) override {
        gameOver = true;
        winner = w;
    }
};

// =========================================================================
// ГРУППА 1: ТЕСТЫ ДЛЯ EASY AI (Легкий)
// =========================================================================

TEST(EasyAITest, MakesRandomMoveOnEmptyBoard) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    EasyAI ai;
    
    Position move = getAIMove(ai, board, rules, Cell::X);
    
    // Проверяем, что ход не пустой и попадает в границы поля
    EXPECT_GE(move.row, 0);
    EXPECT_LT(move.row, 3);
    EXPECT_GE(move.col, 0);
    EXPECT_LT(move.col, 3);
    // Проверяем, что выбранная клетка действительно была пуста
    EXPECT_TRUE(board.isEmpty(move.row, move.col));
}

TEST(EasyAITest, ReturnsNulloptOnFullBoard) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    
    // Заполняем всю доску
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            board.set(r, c, Cell::X);
            
    EasyAI ai;
    auto move = getAIMove(ai, board, rules, Cell::O);
    // На полной доске ходов нет, должен вернуться {-1, -1} (nullopt)
    EXPECT_EQ(move.row, -1); 
}

// =========================================================================
// ГРУППА 2: ТЕСТЫ ДЛЯ MEDIUM AI (Средний)
// =========================================================================

TEST(MediumAITest, WinsWhenPossible) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    MediumAI ai;
    
    // X (бот) имеет два в ряд, может выиграть ходом в (0, 2)
    board.set(0, 0, Cell::X);
    board.set(0, 1, Cell::X);
    board.set(1, 1, Cell::O);
    
    Position move = getAIMove(ai, board, rules, Cell::X);
    
    // Бот ДОЛЖЕН выбрать клетку (0, 2) для победы
    EXPECT_EQ(move.row, 0);
    EXPECT_EQ(move.col, 2);
}

TEST(MediumAITest, BlocksOpponentFromWinning) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    MediumAI ai;
    
    // O (человек) имеет два в ряд по верхней строке. X (бот) должен заблокировать (0, 2).
    board.set(0, 0, Cell::O);
    board.set(0, 1, Cell::O);
    board.set(1, 1, Cell::X); // X уже где-то стоит
    
    Position move = getAIMove(ai, board, rules, Cell::X);
    
    // Бот ДОЛЖЕН пойти в (0, 2) для блокировки
    EXPECT_EQ(move.row, 0);
    EXPECT_EQ(move.col, 2);
}

TEST(MediumAITest, RespectsMisereMode) {
    // В мизере бот должен понимать, что собирать линию - плохо
    GameMode mode{"Misere", 3, 3, true};
    GameRules rules(mode);
    Board board(3);
    MediumAI ai;
    
    // X имеет два в ряд (0,0) и (0,1). Ход в (0,2) завершит линию и принесет ПОРАЖЕНИЕ.
    board.set(0, 0, Cell::X);
    board.set(0, 1, Cell::X);
    board.set(1, 1, Cell::O);
    
    board.set(2, 1, Cell::O);

    for (int attempt = 0; attempt < 32; ++attempt) {
        const Position move = getAIMove(ai, board, rules, Cell::X);
        ASSERT_TRUE(rules.isValidMove(board, move));
        Board afterMove = board;
        afterMove.set(move.row, move.col, Cell::X);
        EXPECT_NE(rules.winner(afterMove), Cell::O);
    }
}

TEST(MediumAITest, TakesOnlyLegalMoveInMisereEvenIfItLoses) {
    GameRules rules({"Misere", 3, 3, true});
    Board board(3);
    const char* rows[] = {"XX.", "OOX", "XOO"};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            if (rows[row][col] == 'X') board.set(row, col, Cell::X);
            if (rows[row][col] == 'O') board.set(row, col, Cell::O);
        }
    }
    ASSERT_FALSE(rules.isGameOver(board));
    MediumAI ai;
    const Position move = getAIMove(ai, board, rules, Cell::X);
    ASSERT_TRUE(rules.isValidMove(board, move));
    board.set(move.row, move.col, Cell::X);
    EXPECT_EQ(rules.winner(board), Cell::O);
}

// =========================================================================
// ГРУППА 3: ТЕСТЫ ДЛЯ HARD AI (Сложный) - Тактика
// =========================================================================

TEST(HardAITest, WinsImmediately) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    HardAI ai;
    
    // X может выиграть прямо сейчас, заняв (2, 2)
    board.set(0, 0, Cell::X);
    board.set(1, 1, Cell::X);
    board.set(0, 1, Cell::O);
    board.set(1, 0, Cell::O);
    
    Position move = getAIMove(ai, board, rules, Cell::X);
    
    EXPECT_EQ(move.row, 2);
    EXPECT_EQ(move.col, 2);
}

TEST(HardAITest, BlocksImmediateThreat) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    HardAI ai;
    
    // O угрожает выиграть на (2, 0). X должен заблокировать.
    board.set(0, 0, Cell::O);
    board.set(1, 0, Cell::O);
    board.set(1, 1, Cell::X);
    
    Position move = getAIMove(ai, board, rules, Cell::X);
    
    EXPECT_EQ(move.row, 2);
    EXPECT_EQ(move.col, 0);
}

TEST(HardAITest, CreatesWinningFork) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    HardAI ai;
    
    // Позиция: X в центре и в углу. 
    // Если X займет противоположный угол (2,2), он создаст ДВЕ угрозы (вилку).
    board.set(1, 1, Cell::X);
    board.set(0, 0, Cell::X);
    board.set(0, 1, Cell::O);
    board.set(1, 0, Cell::O);
    
    Position move = getAIMove(ai, board, rules, Cell::X);
    
    // Идеальный ход - (2, 2). Он гарантирует победу на следующем ходу.
    EXPECT_EQ(move.row, 2);
    EXPECT_EQ(move.col, 2);
}

TEST(HardAITest, BlocksOpponentFork) {
    GameRules rules({"Classic", 3, 3, false});
    Board board(3);
    HardAI ai;

    // X в противоположных углах. Если O занимает другой угол, X может
    // создать две угрозы. Любая сторона квадрата позволяет защититься.
    board.set(0, 0, Cell::X);
    board.set(2, 2, Cell::X);
    board.set(1, 1, Cell::O);

    const Position move = getAIMove(ai, board, rules, Cell::O);
    ASSERT_TRUE(rules.isValidMove(board, move));
    EXPECT_EQ((move.row + move.col) % 2, 1)
        << "Expected an edge, got (" << move.row << ", " << move.col << ")";
}

TEST(AIIntegrationTest, FindsWinningFourthMarkForEitherSide) {
    GameRules rules({"Classic", 4, defaultWinLength(4), false});
    for (Cell side : {Cell::X, Cell::O}) {
        Board board(4);
        for (int col = 0; col < 3; ++col) board.set(0, col, side);
        ASSERT_FALSE(rules.winner(board));
        for (int difficulty : {2, 3}) {
            SCOPED_TRACE(difficulty);
            auto ai = createAI(difficulty);
            const Position move = getAIMove(*ai, board, rules, side);
            EXPECT_EQ(move.row, 0);
            EXPECT_EQ(move.col, 3);
        }
    }
}

// =========================================================================
// ГРУППА 4: ТЕСТЫ ДЛЯ HARD AI (Сложный) - Мизер и Производительность
// =========================================================================

TEST(HardAITest, UnderstandsMisere) {
    GameMode mode{"Misere", 3, 3, true}; // Мизер!
    GameRules rules(mode);
    Board board(3);
    HardAI ai;
    
    // У X (бота) два в ряд. Если он поставит третий, он ПРОИГРАЕТ.
    board.set(0, 0, Cell::X);
    board.set(0, 1, Cell::X);
    board.set(1, 1, Cell::O);
    
    Position move = getAIMove(ai, board, rules, Cell::X);
    
    // Бот НЕ ДОЛЖЕН идти в (0, 2), потому что это принесет поражение.
    EXPECT_FALSE(move.row == 0 && move.col == 2);
}

TEST(HardAITest, PerformsFastOnLargeBoard) {
    // На поле 5х5 алгоритм использует эвристику и ограничение глубины (maxDepth = 4). 
    GameMode mode{"Big", 5, 5, false}; 
    GameRules rules(mode);
    Board board(5);
    
    board.set(2, 2, Cell::X); // X в центре
    
    // 1. Создаем бота ЗАРАНЕЕ
    HardAI ai; 
    
    // 2. Запускаем таймер
    auto start = std::chrono::high_resolution_clock::now();
    
    // 3. Получаем ход
    Position move = getAIMove(ai, board, rules, Cell::O);
    
    // 4. Останавливаем таймер
    auto end = std::chrono::high_resolution_clock::now();
    
    std::chrono::duration<double> elapsed = end - start;
    
    // Бот должен походить и не зависнуть.
    EXPECT_NE(move.row, -1);
    EXPECT_TRUE(board.isEmpty(move.row, move.col));
    
    // Проверяем, что он не думал дольше 2 секунд
    EXPECT_LT(elapsed.count(), 2.0); 
}

// =========================================================================
// ГРУППА 5: ИНТЕГРАЦИЯ. ИГРА БОТОВ ДРУГ С ДРУГОМ
// =========================================================================

TEST(AIIntegrationTest, HardAIvsHardAIAlwaysDraws) {
    // Идеальная игра двух сложных ботов в 3х3 всегда заканчивается ничьей
    GameMode mode{"Classic", 3, 3, false};
    
    // Создаем сессию с двумя HardAI
    auto pX = std::make_unique<HardAI>();
    auto pO = std::make_unique<HardAI>();
    
    GameSession session(mode, std::move(pX), std::move(pO));
    GameSessionObserverMock observer;
    session.setObserver(&observer);
    
    // Начинаем игру. Боты начнут ходить автоматически
    session.start();
    
    // Ждем, пока игра не закончится
    int timeout = 100;
    while (!observer.gameOver && timeout > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        timeout--;
    }
    
    EXPECT_TRUE(observer.gameOver);
    // Если оба играют идеально, победителя быть не должно (ничья)
    EXPECT_FALSE(observer.winner.has_value()); 
}
