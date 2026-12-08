#include "HardAI.h"
#include "AIUtils.h"
#include <algorithm>
#include <limits>
#include <unordered_map>
#include <string>

// =========================================================================
// 1. КЭШИРОВАНИЕ (Таблица транспозиций)
// =========================================================================
// Эта функция превращает двумерную доску в одномерную строку (например, "X.O...X..").
// Зачем? Чтобы использовать эту строку как "ключ" (Key) в словаре std::unordered_map.
// Если бот придет к такой же позиции другим путем (например, X сходил в угол, потом в центр, 
// или наоборот), он не будет считать её заново, а просто достанет готовый ответ из кэша.
std::string boardToString(const Board& board) {
    std::string s;
    s.reserve(board.size() * board.size());
    for (int r = 0; r < board.size(); ++r) {
        for (int c = 0; c < board.size(); ++c) {
            Cell cell = board.get(r, c);
            if (cell == Cell::X) s += 'X';
            else if (cell == Cell::O) s += 'O';
            else s += '.';
        }
    }
    return s;
}

// =========================================================================
// 2. ЭВРИСТИЧЕСКАЯ ОЦЕНКА (Оценочная функция)
// =========================================================================
// Вызывается, когда бот достиг предела глубины (например, посмотрел на 4 хода вперед),
// но игра еще не закончилась. Бот должен понять: "А мне сейчас вообще хорошо или плохо?"
// Он сканирует доску и ищет линии. Чем длиннее линия, тем больше очков.
// Чем длиннее линия у врага, тем больше штраф (минус).
int evaluateBoard(const Board& board, const GameRules& rules, Cell self, Cell opponent) {
    int score = 0;
    int size = board.size();
    int winLen = rules.mode().winLength;
    
    // Направления: Вправо, Вниз, Вправо-вниз (\), Влево-вниз (/)
    int dr[] = {0, 1, 1, 1};
    int dc[] = {1, 0, 1, -1};
    
    for (int r = 0; r < size; ++r) {
        for (int c = 0; c < size; ++c) {
            Cell current = board.get(r, c);
            if (current == Cell::Empty) continue; // Пропускаем пустые
            
            for (int d = 0; d < 4; ++d) {
                int count = 1;
                // Считаем, сколько фигур подряд стоит в этом направлении
                for (int step = 1; step < winLen; ++step) {
                    int nr = r + dr[d] * step;
                    int nc = c + dc[d] * step;
                    if (nr < 0 || nr >= size || nc < 0 || nc >= size) break;
                    if (board.get(nr, nc) == current) count++;
                    else break;
                }
                
                // Оцениваем линию (только если она длиннее 1 фигуры)
                if (count > 1) {
                    // Квадратичный рост: линия из 3 фигур ценнее, чем две линии по 2.
                    // Это заставляет бота стремиться строить длинные непрерывные линии.
                    int val = count * count; 
                    if (current == self) score += val;  // Моя линия - плюс очки
                    else score -= val;                  // Линия врага - минус очки
                }
            }
        }
    }
    return score;
}

// =========================================================================
// 3. СЕРДЦЕ АЛГОРИТМА: Минимакс с Альфа-Бета отсечением
// =========================================================================
// board: доска (передается по ссылке, мы будем менять её и отменять ходы для скорости)
// depth: текущая глубина рекурсии (0 - корень дерева)
// maxDepth: максимальная глубина, после которой мы останавливаемся и вызываем эвристику
// isMaximizing: true = сейчас ход бота, false = сейчас ход врага (человека)
// alpha: лучший счет, который уже гарантировал себе МАКСИМИЗИРУЮЩИЙ игрок (бот)
// beta: лучший счет, который уже гарантировал себе МИНИМИЗИРУЮЩИЙ игрок (враг)
int minimax(Board& board, const GameRules& rules, int depth, int maxDepth, bool isMaximizing, 
            Cell self, Cell opponent, int alpha, int beta, 
            std::unordered_map<std::string, int>& memo) {
    
    // ШАГ 1: Проверяем, не считали ли мы уже эту позицию? Если да - берем из кэша.
    std::string state = boardToString(board);
    auto it = memo.find(state);
    if (it != memo.end()) return it->second;

    // ШАГ 2: Проверяем, не закончилась ли игра на этой ветке?
    auto win = rules.winner(board);
    if (win.has_value()) {
        // Если победил бот, даем огромный плюс. Вычитаем depth, чтобы бот предпочитал
        // выигрывать БЫСТРО, а не тянуть время.
        // Если победил враг, даем огромный минус. Прибавляем depth, чтобы бот 
        // сопротивлялся до последнего (проигрывал как можно позже).
        int score = (win.value() == self) ? (10000 - depth) : (-10000 + depth);
        memo[state] = score; // Записываем в кэш
        return score;
    }
    
    // Если ничья - счет 0
    if (rules.isDraw(board)) {
        memo[state] = 0;
        return 0;
    }
    
    // ШАГ 3: ДОСТИГЛИ ПРЕДЕЛА ГЛУБИНЫ
    // Если мы посмотрели на maxDepth ходов вперед и игра не кончилась, 
    // мы больше не можем перебирать (иначе зависнем). Вызываем эвристику.

    if (depth >= maxDepth) {
        int eval = evaluateBoard(board, rules, self, opponent);
        memo[state] = eval;
        return eval;
    }

    // Получаем все доступные ходы на доске
    std::vector<Position> cells = emptyCells(board);

    // ШАГ 4: Ход бота (МАКСИМИЗАЦИЯ)
    if (isMaximizing) {
        int maxEval = std::numeric_limits<int>::min(); // Начинаем с самого плохого счета
        for (Position p : cells) {
            // Делаем виртуальный ход
            board.set(p.row, p.col, self);
            
            // Рекурсивно вызываем Минимакс для хода врага (isMaximizing = false)
            int eval = minimax(board, rules, depth + 1, maxDepth, false, self, opponent, alpha, beta, memo);
            
            // ОТМЕНА ХОДА (Undo). Возвращаем доску в исходное состояние, 
            // чтобы попробовать следующую клетку. Это в 100 раз быстрее копирования доски.
            board.set(p.row, p.col, Cell::Empty); 
            
            maxEval = std::max(maxEval, eval); // Выбираем лучший результат для себя
            alpha = std::max(alpha, eval);     // Обновляем Альфу
            
            // АЛЬФА-БЕТА ОТСЕЧЕНИЕ:
            // Если beta <= alpha, это значит: враг (Min) уже имеет вариант, 
            // который хуже для бота, чем текущий найденный вариант.
            // Враг НИКОГДА не позволит боту дойти до этой ветки. 
            // Значит, нет смысла дальше перебирать ходы в этой ветке - выходим.
            if (beta <= alpha) break; 
        }
        memo[state] = maxEval; // Сохраняем результат в кэш
        return maxEval;
    } 
    // ШАГ 5: Ход врага (МИНИМИЗАЦИЯ)
    else {
        int minEval = std::numeric_limits<int>::max(); // Начинаем с самого хорошего счета для бота
        
        for (Position p : cells) {
            // Делаем виртуальный ход за врага
            board.set(p.row, p.col, opponent); 
            
            // Рекурсивно вызываем Минимакс для хода бота (isMaximizing = true)
            int eval = minimax(board, rules, depth + 1, maxDepth, true, self, opponent, alpha, beta, memo);
            
            // ОТМЕНА ХОДА (Undo)
            board.set(p.row, p.col, Cell::Empty); 
            
            minEval = std::min(minEval, eval); // Враг выбирает худший результат для бота
            beta = std::min(beta, eval);       // Обновляем Бету
            
            // АЛЬФА-БЕТА ОТСЕЧЕНИЕ (то же самое, но с другой стороны)
            if (beta <= alpha) break; 
        }
        
        memo[state] = minEval; // Сохраняем в кэш
        return minEval;
    }
}

// =========================================================================
// 4. ТОЧКА ВХОДА (Вызывается из GameSession)
// =========================================================================
void HardAI::requestMove(const Board& board, const GameRules& rules, Cell self, MoveCallback onMove) {
    // Получаем список доступных клеток
    std::vector<Position> cells = emptyCells(board);
    if (cells.empty()) {
        onMove(std::nullopt); // Ходов нет
        return;
    }

    // Определяем символ врага
    Cell opponent = (self == Cell::X) ? Cell::O : Cell::X;
    
    // Создаем ЛОКАЛЬНУЮ копию доски. 
    // Мы не можем трогать board напрямую, так как он передан как const.
    // Эту копию мы будем миллионы раз менять и отменять в рекурсии.
    Board localBoard = board;

    // НАСТРОЙКА ГЛУБИНЫ В ЗАВИСИМОСТИ ОТ РАЗМЕРА ПОЛЯ
    // На 3х3 можно просчитать ВСЮ игру до конца (9 ходов).
    // На 4х4 - 6 ходов вперед (это уже дает идеальную игру).
    // На 5х5+ - 4 хода вперед. Если поставить больше, игра зависнет.
    int maxDepth = 4; 
    if (board.size() == 3) maxDepth = 9; 
    else if (board.size() == 4) maxDepth = 6; 

    int bestEval = std::numeric_limits<int>::min();
    Position bestMove = cells[0]; // По умолчанию первый доступный ход
    
    // Создаем пустой словарь (кэш) для этой конкретной партии
    std::unordered_map<std::string, int> memo;

    // Перебираем все возможные наши первые ходы
    for (Position p : cells) {
        localBoard.set(p.row, p.col, self); // Делаем ход
        
        // Запускаем Минимакс. Глубина 0, следующий ход - врага (false).
        int moveEval = minimax(localBoard, rules, 0, maxDepth, false, self, opponent, 
                               std::numeric_limits<int>::min(), 
                               std::numeric_limits<int>::max(), 
                               memo);
                               
        localBoard.set(p.row, p.col, Cell::Empty); // Отменяем ход

        // Если этот ход принесет больше очков, чем предыдущие - запоминаем его
        if (moveEval > bestEval) {
            bestEval = moveEval;
            bestMove = p;
        }
    }

    // Отправляем лучший найденный ход обратно в GameSession
    onMove(bestMove);
}