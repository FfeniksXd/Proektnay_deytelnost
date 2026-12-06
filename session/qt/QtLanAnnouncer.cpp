#include "QtLanAnnouncer.h"
#include <QByteArray>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <string>
#include <utility>

QtLanAnnouncer::QtLanAnnouncer(IScheduler& scheduler, int intervalMs)
    : scheduler_(scheduler), intervalMs_(intervalMs) {}

QtLanAnnouncer::~QtLanAnnouncer() {
    stop();
}

void QtLanAnnouncer::start(const discovery::Announcement& announcement, quint16 udpPort) {
    stop();
    announcement_ = announcement;
    port_ = udpPort;
    running_ = true;
    tick();   // первое объявление сразу, дальше по таймеру
}

void QtLanAnnouncer::update(const discovery::Announcement& announcement) {
    announcement_ = announcement;
    if (running_) sendNow();   // изменение должно дойти быстро, не ждать следующего тика
}

void QtLanAnnouncer::stop() {
    running_ = false;
    if (timer_ != 0) {
        scheduler_.cancel(timer_);
        timer_ = 0;
    }
}

bool QtLanAnnouncer::running() const {
    return running_;
}

void QtLanAnnouncer::setTargets(std::vector<QHostAddress> targets) {
    targets_ = std::move(targets);
}

void QtLanAnnouncer::tick() {
    if (!running_) return;
    sendNow();
    timer_ = scheduler_.scheduleAfter(intervalMs_, [this] {
        timer_ = 0;
        tick();
    });
}

void QtLanAnnouncer::sendNow() {
    const std::string text = discovery::encode(announcement_);
    const QByteArray data(text.data(), static_cast<qsizetype>(text.size()));
    for (const QHostAddress& target : currentTargets()) {
        socket_.writeDatagram(data, target, port_);   // ошибки отправки не страшны: повторим через 2 секунды
    }
}

std::vector<QHostAddress> QtLanAnnouncer::currentTargets() const {
    if (!targets_.empty()) return targets_;

    std::vector<QHostAddress> result;
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning) ||
            !flags.testFlag(QNetworkInterface::CanBroadcast) || flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }
        const auto entries = iface.addressEntries();
        for (const QNetworkAddressEntry& entry : entries) {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol) continue;
            const QHostAddress broadcast = entry.broadcast();
            if (!broadcast.isNull()) result.push_back(broadcast);
        }
    }
    if (result.empty()) result.push_back(QHostAddress(QHostAddress::Broadcast));   // запасной вариант
    return result;
}