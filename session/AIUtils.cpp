#include "AIUtils.h"
#include <cstddef>
#include <random>

std::vector<Position> emptyCells(const Board& board) {
    std::vector<Position> cells;
    for (int r = 0; r < board.size(); ++r) {
        for (int c = 0; c < board.size(); ++c) {
            if (board.isEmpty(r, c)) {
                cells.push_back({r, c});
            }
        }
    }
    return cells;
}

std::optional<Position> randomEmptyCell(const Board& board) {
    return randomPosition(emptyCells(board));
}

std::optional<Position> randomPosition(const std::vector<Position>& positions) {
    if (positions.empty()) {
        return std::nullopt;
    }

    static thread_local std::mt19937 gen(std::random_device{}());
    std::uniform_int_distribution<std::size_t> dis(0, positions.size() - 1);
    return positions[dis(gen)];
}
