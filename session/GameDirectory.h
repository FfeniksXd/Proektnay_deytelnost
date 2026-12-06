#pragma once
#include "Discovery.h"
#include "IScheduler.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

// Игра, найденная в локальной сети
struct FoundGame {
    std::string name;
    std::string address;        // адрес хоста (из заголовка датаграммы)
    int port = 0;               // TCP-порт для подключения
    int boardSize = 3;
    int winLength = 3;
    bool misere = false;
    bool open = true;           // ждёт соперника
    std::int64_t lastSeenMs = 0;
};

// Каталог найденных игр. Пополняется объявлениями (onAnnouncement), запись пропадает,
// если игра молчит дольше expireMs. Игра определяется парой «адрес + порт».
// Не зависит от сети и Qt: время идёт через IScheduler. Обработчик onChanged вызывается
// только при настоящих изменениях (появилась или пропала игра, изменились её данные),
// а не при каждом повторном объявлении. Всё работает в одном потоке.
class GameDirectory {
public:
    static constexpr std::size_t kMaxEntries = 100;   // защита от потока поддельных объявлений

    explicit GameDirectory(IScheduler& scheduler, int expireMs = 6000, int sweepMs = 1000);
    ~GameDirectory();
    GameDirectory(const GameDirectory&) = delete;
    GameDirectory& operator=(const GameDirectory&) = delete;

    void onAnnouncement(const std::string& senderAddress, const discovery::Announcement& announcement);

    // Все найденные игры: сначала ждущие соперника, затем по названию
    std::vector<FoundGame> games() const;
    // Поиск по названию: без учёта регистра, по части названия; пустой запрос даёт все игры.
    // Порядок: ждущие соперника выше, внутри них точное совпадение выше частичного.
    std::vector<FoundGame> findByName(const std::string& query) const;

    void setOnChanged(std::function<void()> callback);
    void clear();

private:
    void sweep();
    void ensureSweep();
    void notifyChanged();

    IScheduler& scheduler_;
    int expireMs_;
    int sweepMs_;
    std::map<std::pair<std::string, int>, FoundGame> games_;
    TimerId sweepTimer_ = 0;
    std::function<void()> onChanged_;
};