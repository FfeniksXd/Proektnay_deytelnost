#pragma once
#include "Discovery.h"
#include "IScheduler.h"
#include <QHostAddress>
#include <QUdpSocket>
#include <vector>

// Хостовая сторона поиска игр: пока игра ждёт соперника, раз в intervalMs рассылает
// объявление по локальной сети (UDP). Рассылка идёт через КАЖДЫЙ работающий сетевой
// интерфейс отдельно (адрес рассылки подсети), иначе при нескольких адаптерах (Wi-Fi, провод,
// VPN, виртуальные сети) объявление ушло бы только через один из них.
//
// Планировщик должен жить дольше объекта. Требует работающего цикла событий Qt.
class QtLanAnnouncer {
public:
    explicit QtLanAnnouncer(IScheduler& scheduler, int intervalMs = 2000);
    ~QtLanAnnouncer();
    QtLanAnnouncer(const QtLanAnnouncer&) = delete;
    QtLanAnnouncer& operator=(const QtLanAnnouncer&) = delete;

    // Начать рассылку (первое объявление уходит сразу)
    void start(const discovery::Announcement& announcement,
               quint16 udpPort = discovery::kDefaultPort);
    // Изменить объявление (например, open = false, когда соперник подключился); уходит сразу
    void update(const discovery::Announcement& announcement);
    void stop();
    bool running() const;

    // Явные адреса для рассылки (например, 127.0.0.1 в тестах).
    // Пустой список (по умолчанию): адрес рассылки каждого работающего интерфейса.
    void setTargets(std::vector<QHostAddress> targets);

private:
    void tick();
    void sendNow();
    std::vector<QHostAddress> currentTargets() const;

    IScheduler& scheduler_;
    int intervalMs_;
    QUdpSocket socket_;
    discovery::Announcement announcement_;
    quint16 port_ = discovery::kDefaultPort;
    std::vector<QHostAddress> targets_;
    TimerId timer_ = 0;
    bool running_ = false;
};