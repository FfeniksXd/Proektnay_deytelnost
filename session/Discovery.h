#pragma once
// Объявления об играх для поиска в локальной сети (docs/PROTOCOL.md, раздел 16).
// Отдельный маленький формат, не связанный с игровым протоколом: UDP-датаграмма с одной
// строкой JSON. Адреса в объявлении нет: адрес хоста берётся из заголовка датаграммы.
#include <cstddef>
#include <optional>
#include <string>

namespace discovery {

constexpr int kVersion = 1;
constexpr int kDefaultPort = 45455;              // UDP-порт для объявлений
constexpr std::size_t kMaxDatagramBytes = 512;

struct Announcement {
    std::string name;       // название игры (см. GameName.h)
    int tcpPort = 45454;    // порт, на котором хост принимает игру
    int boardSize = 3;
    int winLength = 3;
    bool misere = false;
    bool open = true;       // true = ждёт соперника
};

std::string encode(const Announcement& announcement);

struct DecodeResult {
    std::optional<Announcement> announcement;   // пусто, если разобрать не удалось
    std::string error;
};

// Никогда не бросает исключений. Название приводится к допустимому виду (GameName.h).
DecodeResult decode(const std::string& datagram);

} // namespace discovery