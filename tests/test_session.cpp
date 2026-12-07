#include <gtest/gtest.h>
#include "GameSession.h"

#include <algorithm>
#include <array>

namespace {
std::optional<Cell> threeByThreeWinner(const Board& board) {
    constexpr int lines[][3] = {{0,1,2}, {3,4,5}, {6,7,8}, {0,3,6}, {1,4,7},
                                {2,5,8}, {0,4,8}, {2,4,6}};
    const auto cells = board.cells();
    for (const auto& line : lines) {
        const auto first = cells[line[0]];
        if (first != Cell::Empty && cells[line[1]] == first && cells[line[2]] == first) {
            return first;
        }
    }
    return std::nullopt;
}

struct Recorder final : IGameObserver {
    void onBoardChanged(const Board&) override {}
    void onTurnChanged(Cell) override { ++turns; }
    void onGameOver(std::optional<Cell> side) override { ++ends; result = side; }
    void onPlayerStalled(Cell) override { ++stalls; }
    void onMoveApplied(const MoveRecord& move, int number) override {
        EXPECT_EQ(number, moves.size() + 1);
        moves.push_back(move);
    }

    std::vector<MoveRecord> moves;
    int turns = 0;
    int ends = 0;
    int stalls = 0;
    std::optional<Cell> result;
};
}

TEST(SessionTest, AIPlaysAgainstAI) {
    for (int difficulty : {1, 2, 3}) {
        SCOPED_TRACE(difficulty);
        Recorder observer;
        GameSession session({{"Classic", 3, 3, false}, PlayerType::AI, PlayerType::AI, difficulty});
        session.setObserver(&observer);
        session.start();

        ASSERT_TRUE(session.isGameOver());
        ASSERT_EQ(observer.ends, 1);
        ASSERT_EQ(observer.stalls, 0);
        ASSERT_GE(observer.moves.size(), 5);
        ASSERT_LE(observer.moves.size(), 9);
        EXPECT_EQ(observer.turns, observer.moves.size());

        Board replay(3);
        Cell side = Cell::X;
        for (const auto& move : observer.moves) {
            ASSERT_FALSE(threeByThreeWinner(replay));
            ASSERT_TRUE(replay.isEmpty(move.pos.row, move.pos.col));
            ASSERT_EQ(move.player, side);
            replay.set(move.pos.row, move.pos.col, side);
            side = side == Cell::X ? Cell::O : Cell::X;
        }
        EXPECT_EQ(session.board().cells(), replay.cells());
        const auto winner = threeByThreeWinner(replay);
        EXPECT_EQ(session.winner(), winner);
        EXPECT_EQ(observer.result, winner);
        if (winner) EXPECT_EQ(*winner, observer.moves.back().player);
        else EXPECT_EQ(observer.moves.size(), 9);
        EXPECT_FALSE(session.makeHumanMove({0, 0}));
    }
}

TEST(SessionTest, RestoresHistoryAndLeavesStateIntactForBadSave) {
    const GameMode mode{"Classic", 5, 4, false};
    Recorder observer;
    GameSession session({mode, PlayerType::Human, PlayerType::Human, 1});
    ASSERT_TRUE(session.restore({{0, 0}, {4, 4}, {0, 1}}));
    session.setObserver(&observer);
    session.resumeRestoredGame();
    EXPECT_EQ(observer.turns, 1);
    EXPECT_EQ(session.currentPlayer(), Cell::O);
    const auto board = session.board().cells();

    EXPECT_FALSE(session.restore({{0, 1}, {0, 1}}));
    EXPECT_FALSE(session.restore({{5, 0}}));
    EXPECT_FALSE(session.restore({{0,0},{1,0},{0,1},{1,1},{0,2},{1,2},{0,3},{4,4}}));
    EXPECT_EQ(session.board().cells(), board);
    EXPECT_EQ(session.currentPlayer(), Cell::O);
    EXPECT_EQ(observer.turns, 1);
    session.requestUndo();
    EXPECT_EQ(session.board().get(0, 1), Cell::Empty);
    EXPECT_EQ(session.board().get(4, 4), Cell::O);
    EXPECT_EQ(session.currentPlayer(), Cell::X);
}
