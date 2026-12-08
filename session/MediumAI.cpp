#include "MediumAI.h"
#include "AIUtils.h"

void MediumAI::requestMove(const Board& board, const GameRules& rules,
                           Cell self, MoveCallback onMove) {
    
    // 1. Получаем все пустые клетки
    std::vector<Position> cells = emptyCells(board);

    // Если ходов нет, возвращаем пустоту
    if (cells.empty()) {
        onMove(std::nullopt);
        return;
    }

    // Определяем символ соперника
    Cell opponent = (self == Cell::X) ? Cell::O : Cell::X;

    // =========================================================
    // ШАГ 1: ПРОВЕРКА НА СВОЮ ПОБЕДУ
    // ИИ проверяет каждую пустую клетку: "Если я поставлю сюда 
    // свой символ, соберу ли я линию?"
    // =========================================================
    std::vector<Position> safeMoves;
    for (Position p : cells) {
        Board tempBoard = board;               // Копируем доску
        tempBoard.set(p.row, p.col, self);     // Пробуем поставить свой символ
        
        auto win = rules.winner(tempBoard);    // Спрашиваем правила
        
        // Если победил "я" (self) — значит, этот ход приносит победу!
        if (win.has_value() && win.value() == self) {
            onMove(p); // Делаем этот победный ход
            return;
        }
        if (rules.mode().misere && !win) {
            safeMoves.push_back(p);
        }
    }

    // =========================================================
    // ШАГ 2: БЛОКИРОВКА СОПЕРНИКА
    // Если я не могу выиграть, проверяю: "А не выиграет ли он
    // следующим ходом, если я не заблокирую эту клетку?"
    // =========================================================
    for (Position p : cells) {
        Board tempBoard = board;
        tempBoard.set(p.row, p.col, opponent); // Пробуем поставить символ ВРАГА
        
        auto win = rules.winner(tempBoard);
        
        // Если победил враг — нужно срочно занять эту клетку!
        if (win.has_value() && win.value() == opponent) {
            onMove(p); 
            return;
        }
    }

    // =========================================================
    // ШАГ 3: СЛУЧАЙНЫЙ ХОД
    // Если ни я, ни он не выигрывают следующим ходом, 
    // просто занимаем случайную клетку.
    // =========================================================
    // В мизере случайный ход не должен завершать свою линию, пока есть выход.
    onMove(randomPosition(safeMoves.empty() ? cells : safeMoves));
}
