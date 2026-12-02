#include "Heartbeat.h"
#include <utility>

Heartbeat::Heartbeat(IScheduler& scheduler, int pingIntervalMs, int silenceLimitMs,
                     std::function<void()> sendPing, std::function<void()> onSilence)
    : scheduler_(scheduler),
      pingIntervalMs_(pingIntervalMs),
      silenceLimitMs_(silenceLimitMs),
      sendPing_(std::move(sendPing)),
      onSilence_(std::move(onSilence)) {}

Heartbeat::~Heartbeat() {
    stop();
}

void Heartbeat::start() {
    stop();
    running_ = true;
    lastReceivedMs_ = scheduler_.nowMs();
    timer_ = scheduler_.scheduleAfter(pingIntervalMs_, [this] { tick(); });
}

void Heartbeat::stop() {
    running_ = false;
    if (timer_ != 0) {
        scheduler_.cancel(timer_);
        timer_ = 0;
    }
}

void Heartbeat::onReceived() {
    lastReceivedMs_ = scheduler_.nowMs();
}

bool Heartbeat::running() const {
    return running_;
}

void Heartbeat::tick() {
    timer_ = 0;               // этот таймер уже сработал
    if (!running_) return;

    if (scheduler_.nowMs() - lastReceivedMs_ >= silenceLimitMs_) {
        running_ = false;     // сообщаем о тишине один раз и останавливаемся
        auto callback = onSilence_;
        if (callback) callback();
        return;
    }

    auto ping = sendPing_;
    if (ping) ping();
    if (running_) {           // обработчик ping мог нас остановить или перезапустить
        if (timer_ == 0) timer_ = scheduler_.scheduleAfter(pingIntervalMs_, [this] { tick(); });
    }
}