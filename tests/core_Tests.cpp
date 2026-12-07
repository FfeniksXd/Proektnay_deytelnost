#include <gtest/gtest.h>
#include "GameRules.h"

// ==========================================
// ГРУППА 1: Базовые проверки побед (Классика 3х3)
// ==========================================

TEST(GameRulesTest, HorizontalWin) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 0, Cell::X); board.set(0, 1, Cell::X); board.set(0, 2, Cell::X);
    auto result = rules.winner(board);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), Cell::X);
}

TEST(GameRulesTest, VerticalWin) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 0, Cell::O); board.set(1, 0, Cell::O); board.set(2, 0, Cell::O);
    auto result = rules.winner(board);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), Cell::O);
}

TEST(GameRulesTest, DiagonalWin) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 0, Cell::O); board.set(1, 1, Cell::O); board.set(2, 2, Cell::O);
    auto result = rules.winner(board);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), Cell::O);
}

TEST(GameRulesTest, AntiDiagonalWin) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 2, Cell::X); board.set(1, 1, Cell::X); board.set(2, 0, Cell::X);
    auto result = rules.winner(board);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), Cell::X);
}

// ==========================================
// ГРУППА 2: Режим Мизер (Кто построил - проиграл)
// ==========================================

TEST(GameRulesTest, MisereHorizontalWin) {
    GameMode mode{"Misere", 3, 3, true};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 0, Cell::X); board.set(0, 1, Cell::X); board.set(0, 2, Cell::X);
    auto result = rules.winner(board);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), Cell::O); 
}

TEST(GameRulesTest, MisereVerticalWin) {
    GameMode mode{"Misere", 3, 3, true};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 0, Cell::X); board.set(1, 0, Cell::X); board.set(2, 0, Cell::X);
    auto result = rules.winner(board);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), Cell::O);
}

TEST(GameRulesTest, MisereDiagonalWin) {
    GameMode mode{"Misere", 3, 3, true};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 0, Cell::O); board.set(1, 1, Cell::O); board.set(2, 2, Cell::O);
    auto result = rules.winner(board);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), Cell::X);
}

// ==========================================
// ГРУППА 3: Ничьи (Классика и Мизер)
// ==========================================

TEST(GameRulesTest, DrawGame) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 0, Cell::X); board.set(0, 1, Cell::O); board.set(0, 2, Cell::X);
    board.set(1, 0, Cell::X); board.set(1, 1, Cell::O); board.set(1, 2, Cell::O);
    board.set(2, 0, Cell::O); board.set(2, 1, Cell::X); board.set(2, 2, Cell::X);
    EXPECT_FALSE(rules.winner(board).has_value());
    EXPECT_TRUE(rules.isDraw(board));
}

TEST(GameRulesTest, MisereDraw) {
    GameMode mode{"Misere", 3, 3, true};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 0, Cell::X); board.set(0, 1, Cell::O); board.set(0, 2, Cell::X);
    board.set(1, 0, Cell::X); board.set(1, 1, Cell::O); board.set(1, 2, Cell::O);
    board.set(2, 0, Cell::O); board.set(2, 1, Cell::X); board.set(2, 2, Cell::X);
    EXPECT_FALSE(rules.winner(board).has_value());
    EXPECT_TRUE(rules.isDraw(board));
}

// ==========================================
// ГРУППА 4: Негативные тесты (Ничьей нет)
// ==========================================

TEST(GameRulesTest, EmptyBoardIsNotDraw) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3); 
    EXPECT_FALSE(rules.winner(board).has_value());
    EXPECT_FALSE(rules.isDraw(board));
}

TEST(GameRulesTest, InProgressIsNotDraw) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    board.set(1, 1, Cell::X); board.set(0, 0, Cell::O);
    EXPECT_FALSE(rules.winner(board).has_value());
    EXPECT_FALSE(rules.isDraw(board));
}

TEST(GameRulesTest, WonGameIsNotDraw) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 0, Cell::X); board.set(0, 1, Cell::X); board.set(0, 2, Cell::X);
    ASSERT_TRUE(rules.winner(board).has_value());
    EXPECT_FALSE(rules.isDraw(board));
}

TEST(GameRulesTest, WinOnFullBoardIsNotDraw) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 0, Cell::X); board.set(0, 1, Cell::X); board.set(0, 2, Cell::X);
    board.set(1, 0, Cell::O); board.set(1, 1, Cell::O); board.set(1, 2, Cell::X);
    board.set(2, 0, Cell::O); board.set(2, 1, Cell::X); board.set(2, 2, Cell::O);
    ASSERT_TRUE(rules.winner(board).has_value()); 
    EXPECT_FALSE(rules.isDraw(board)); 
}

// ==========================================
// ГРУППА 5: Ложные срабатывания
// ==========================================

TEST(GameRulesTest, NoWinWithOnlyTwoInARow) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 0, Cell::X); board.set(0, 1, Cell::X); board.set(2, 2, Cell::O);
    EXPECT_FALSE(rules.winner(board).has_value());
}

TEST(GameRulesTest, NoWinIfLineIsBroken) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    board.set(0, 0, Cell::X); board.set(0, 1, Cell::X); board.set(0, 2, Cell::O); board.set(1, 0, Cell::X);
    EXPECT_FALSE(rules.winner(board).has_value());
}

// ==========================================
// ГРУППА 6: ЖЕСТКИЕ ПРАВИЛА ДЛЯ БОЛЬШИХ ПОЛЕЙ
// ==========================================

TEST(GameRulesTest, ForceThreeInARowFor3x3) {
    // 3х3 требует ровно 3 в ряд
    GameMode mode{"Classic", 3, 3, false}; 
    GameRules rules(mode); 
    Board board(3);
    
    board.set(0, 0, Cell::X); board.set(0, 1, Cell::X); board.set(0, 2, Cell::X);
    ASSERT_TRUE(rules.winner(board).has_value());
}

TEST(GameRulesTest, ForceFourInARowFor4x4) {
    // 4х4 требует 4 в ряд
    GameMode mode{"Classic", 4, 3, false}; // Передаем 3, но конструктор исправит на 4
    GameRules rules(mode);
    Board board(4);
    
    // 3 в ряд — НЕ победа
    board.set(0, 0, Cell::X); board.set(0, 1, Cell::X); board.set(0, 2, Cell::X);
    EXPECT_FALSE(rules.winner(board).has_value());
    
    // 4 в ряд — ПОБЕДА
    board.set(0, 3, Cell::X);
    ASSERT_TRUE(rules.winner(board).has_value());
}

TEST(GameRulesTest, ForceFourInARowFor5x5) {
    // 5х5 требует 4 в ряд
    GameMode mode{"Big", 5, 5, false}; 
    GameRules rules(mode);
    Board board(5);
    
    // 3 в ряд — НЕ победа
    board.set(1, 0, Cell::O); board.set(1, 1, Cell::O); board.set(1, 2, Cell::O);
    EXPECT_FALSE(rules.winner(board).has_value());
    
    // 4 в ряд — ПОБЕДА
    board.set(1, 3, Cell::O);
    ASSERT_TRUE(rules.winner(board).has_value());
}

TEST(GameRulesTest, ForceFiveInARowFor6x6) {
    // 6х6 требует 5 в ряд
    GameMode mode{"Big", 6, 6, false}; 
    GameRules rules(mode);
    Board board(6);
    
    // 4 в ряд — НЕ победа
    board.set(2, 0, Cell::X); board.set(2, 1, Cell::X); board.set(2, 2, Cell::X); board.set(2, 3, Cell::X);
    EXPECT_FALSE(rules.winner(board).has_value());
    
    // 5 в ряд — ПОБЕДА
    board.set(2, 4, Cell::X);
    ASSERT_TRUE(rules.winner(board).has_value());
    EXPECT_EQ(rules.winner(board).value(), Cell::X);
}

TEST(GameRulesTest, ForceFiveInARowFor7x7AndBigger) {
    // 7х7 требует 5 в ряд
    GameMode mode{"Huge", 7, 7, false}; 
    GameRules rules(mode);
    Board board(7);
    
    // 4 в ряд — НЕ победа
    board.set(0, 0, Cell::O); board.set(0, 1, Cell::O); board.set(0, 2, Cell::O); board.set(0, 3, Cell::O);
    EXPECT_FALSE(rules.winner(board).has_value());
    
    // 5 в ряд — ПОБЕДА
    board.set(0, 4, Cell::O);
    ASSERT_TRUE(rules.winner(board).has_value());
}

TEST(GameRulesTest, ForceFiveInARowFor9x9) {
    // 9х9 требует 5 в ряд
    GameMode mode{"Huge", 9, 9, false}; 
    GameRules rules(mode);
    Board board(9);
    
    // 4 в ряд — НЕ победа
    board.set(4, 0, Cell::X); board.set(4, 1, Cell::X); board.set(4, 2, Cell::X); board.set(4, 3, Cell::X);
    EXPECT_FALSE(rules.winner(board).has_value());
    
    // 5 в ряд — ПОБЕДА
    board.set(4, 4, Cell::X);
    ASSERT_TRUE(rules.winner(board).has_value());
}

TEST(GameRulesTest, FourByFourMisereStillWorks) {
    // Проверка мизера на большом поле (4х4, победа по 4)
    GameMode mode{"Misere", 4, 4, true}; 
    GameRules rules(mode);
    Board board(4);
    
    // X собирает 4 в ряд
    board.set(0, 0, Cell::X); board.set(1, 1, Cell::X); board.set(2, 2, Cell::X); board.set(3, 3, Cell::X);
    
    // В мизере X проиграл, значит победа присуждается O
    auto result = rules.winner(board);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), Cell::O);
}

// ==========================================
// ГРУППА 7: ЗАЩИТА ОТ ДУРАКА (Настройки и границы)
// ==========================================

TEST(GameRulesTest, OutOfBoundsMove_ShouldNotCrash) {
    GameMode mode{"Classic", 3, 3, false};
    GameRules rules(mode);
    Board board(3);
    
    EXPECT_FALSE(rules.isValidMove(board, {-1, 0}));
    EXPECT_FALSE(rules.isValidMove(board, {0, 3}));
    EXPECT_FALSE(rules.isValidMove(board, {5, 5}));
}

TEST(GameRulesTest, WinLengthOne_ShouldBeFixedToThree) {
    GameMode mode{"Weird", 3, 1, false};
    GameRules rules(mode); 
    Board board(3);
    
    board.set(1, 1, Cell::X);
    // На поле 3х3 должно быть 3 в ряд, а не 1
    EXPECT_FALSE(rules.winner(board).has_value());
}

TEST(GameRulesTest, DefaultWinLengthAllSupportedSizes) {
    for (int n = 3; n <= 20; ++n) {
        SCOPED_TRACE(n);
        const int expected = n == 3 ? 3 : n <= 5 ? 4 : 5;
        ASSERT_EQ(defaultWinLength(n), expected);
        GameRules rules({"Classic", n, defaultWinLength(n), false});
        Board board(n);
        for (int col = 0; col < expected - 1; ++col) board.set(0, col, Cell::X);
        EXPECT_FALSE(rules.winner(board));
        board.set(0, expected - 1, Cell::X);
        EXPECT_EQ(rules.winner(board), Cell::X);
    }
}

TEST(GameRulesTest, FourByFourRequiresFourForBothSidesInAllDirections) {
    GameRules rules({"Classic", 4, defaultWinLength(4), false});
    const Position lines[][4] = {{{0,0},{0,1},{0,2},{0,3}}, {{0,1},{1,1},{2,1},{3,1}},
                                  {{0,0},{1,1},{2,2},{3,3}}, {{0,3},{1,2},{2,1},{3,0}}};
    for (Cell side : {Cell::X, Cell::O}) {
        for (const auto& line : lines) {
            Board board(4);
            for (int i = 0; i < 3; ++i) board.set(line[i].row, line[i].col, side);
            EXPECT_FALSE(rules.isGameOver(board));
            board.set(line[3].row, line[3].col, side);
            EXPECT_EQ(rules.winner(board), side);
            EXPECT_FALSE(rules.isDraw(board));
        }
    }
    const char* draw[] = {"XXOO","OOXX","XXOO","OOXX"};
    Board board(4);
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) board.set(r,c,draw[r][c] == 'X' ? Cell::X : Cell::O);
    EXPECT_TRUE(rules.isDraw(board));
}
