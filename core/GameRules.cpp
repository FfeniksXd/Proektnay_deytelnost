#include "GameRules.h"

// Конструктор: сохраняем настройки игры
GameRules::GameRules(GameMode mode) : mode_(mode) {
    // 1. Базовая защита от абсурда (0 или 1 в ряд)
    if (mode_.winLength <= 1) {
        mode_.winLength = 3; 
    }

    // 2. Жесткие правила для интересного геймплея
    if (mode_.boardSize == 3) {
        mode_.winLength = 3;
    } 
    else if (mode_.boardSize == 4 || mode_.boardSize == 5) {
        mode_.winLength = 4;
    } 
    else if (mode_.boardSize >= 6) {
        mode_.winLength = 5; // Для 6х6, 7х7, 8х8 и т.д.
    }
}

const GameMode& GameRules::mode() const {
    return mode_;
}

bool GameRules::isValidMove(const Board& board, Position p) const {
    // Проверяем границы до того, как обращаться к доске
    if (p.row < 0 || p.row >= board.size() || p.col < 0 || p.col >= board.size()) {
        return false;
    }
    // Ход валиден, только если клетка пуста
    return board.get(p.row, p.col) == Cell::Empty;
}

std::optional<Cell> GameRules::winner(const Board& board) const {
    int size = board.size();
    int winLen = mode_.winLength;
    
    if (winLen > size) return std::nullopt; 

    // Направления: Вправо, Вниз, Вправо-вниз (\), Влево-вниз (/)
    int dr[] = {0, 1, 1, 1};
    int dc[] = {1, 0, 1, -1};

    std::optional<Cell> lineBuilder = std::nullopt;

    // Сканируем доску сверху вниз
    for (int r = 0; r < size; ++r) {
        // Сканируем слева направо в текущей строке
        for (int c = 0; c < size; ++c) {
            Cell current = board.get(r, c);
            if (current == Cell::Empty) continue; // Пропускаем пустые клетки

            // Проверяем все 4 направления из текущей клетки
            for (int d = 0; d < 4; ++d) {
                int count = 1; // Текущая клетка уже считается
                
                // Шагаем вперед по выбранному направлению до нужной длины
                for (int step = 1; step < winLen; ++step) {
                    int nr = r + dr[d] * step;
                    int nc = c + dc[d] * step;

                    // Если вышли за пределы поля — прерываем этот шаг
                    if (nr < 0 || nr >= size || nc < 0 || nc >= size) break;

                    // Если клетка совпадает — плюс один к счету, иначе линия прервалась
                    if (board.get(nr, nc) == current) {
                        count++;
                    } else {
                        break;
                    }
                }

                // Если набрали нужное количество в ряд — запоминаем победителя
                if (count >= winLen) {
                    lineBuilder = current;
                    break; // Выходим из перебора направлений
                }
            }
            if (lineBuilder.has_value()) break; // Выходим из цикла колонок
        }
        if (lineBuilder.has_value()) break; // Выходим из цикла строк
    }
    
    if (!lineBuilder.has_value()) {
        return std::nullopt;
    }
    
    // Инверсия результата для режима мизер
    if (mode_.misere) {
        return (lineBuilder.value() == Cell::X) ? Cell::O : Cell::X;
    }
    return lineBuilder;
}

bool GameRules::isDraw(const Board& board) const {

    if (winner(board).has_value()) {
        return false;
    }

    // Проходим по всей доске в поисках пустой клетки
    for (int r = 0; r < board.size(); ++r) {
        for (int c = 0; c < board.size(); ++c) {
            if (board.get(r, c) == Cell::Empty) {
                return false; // Нашли пустую клетку — игра еще идет
            }
        }
    }

    return true; // Пустых клеток нет — ничья
}

bool GameRules::isGameOver(const Board& board) const {
    return winner(board).has_value() || isDraw(board);
}