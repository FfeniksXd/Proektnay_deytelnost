#pragma once
#include "IScheduler.h"
#include <cstdint>
#include <functional>

// Проверка живости соединения (раздел 12 протокола). Каждые pingIntervalMs вызывает
// sendPing; если от собеседника не приходило ничего silenceLimitMs и больше, один раз
// вызывает onSilence и останавливается.
//
// Владелец сообщает о каждом полученном сообщении через onReceived(): любое сообщение
// (не только pong) доказывает, что соединение живо.
// Обработчики вправе вызывать stop() и start() этого же объекта.
class Heartbeat {
public:
    Heartbeat(IScheduler& scheduler, int pingIntervalMs, int silenceLimitMs,
              std::function<void()> sendPing, std::function<void()> onSilence);
    ~Heartbeat();
    Heartbeat(const Heartbeat&) = delete;
    Heartbeat& operator=(const Heartbeat&) = delete;

    void start();        // начать (повторный вызов перезапускает отсчёт тишины)
    void stop();
    void onReceived();   // пришло сообщение от собеседника
    bool running() const;

private:
    void tick();

    IScheduler& scheduler_;
    int pingIntervalMs_;
    int silenceLimitMs_;
    std::function<void()> sendPing_;
    std::function<void()> onSilence_;

    TimerId timer_ = 0;
    bool running_ = false;
    std::int64_t lastReceivedMs_ = 0;
};