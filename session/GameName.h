#pragma once
#include <cstddef>
#include <optional>
#include <string>

// Название сетевой игры: его придумывает хост, второй игрок видит его в списке найденных игр.
// Это название ИГРЫ, а не имя игрока (имена игроков по сети не передаются).
namespace gamename {

constexpr std::size_t kMaxChars = 32;

// Приводит введённое название к допустимому виду: убирает пробелы по краям и проверяет.
// Допустимо: 1-32 символа, корректный UTF-8, без управляющих символов (переводов строк и т.п.).
// nullopt = название недопустимо.
std::optional<std::string> sanitize(const std::string& raw);

// Вид названия для сравнения: без учёта регистра (латиница и кириллица), «е» и «ё» одинаковы.
std::string fold(const std::string& name);

// Содержит ли название искомый фрагмент (по виду fold). Пустой фрагмент содержится всегда.
bool contains(const std::string& name, const std::string& query);

} // namespace gamename