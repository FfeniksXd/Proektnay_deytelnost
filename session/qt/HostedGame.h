#pragma once

#include "NetworkHost.h"
#include "QtHostServer.h"
#include "QtScheduler.h"
#include "QtLanAnnouncer.h"

#include <QStringList>
#include <QTimer>
#include <QHostAddress>
#include <vector>

class HostedGame {
public:
    explicit HostedGame(GameMode mode,
                        HostSide side = HostSide::Random);

    ~HostedGame();

    HostedGame(const HostedGame&) = delete;
    HostedGame& operator=(const HostedGame&) = delete;

    bool start(const QString& gameName,
               quint16 tcpPort = 45454,
               quint16 udpPort = discovery::kDefaultPort);

    IGameController* controller();

    quint16 port() const;
    QString errorString() const;

    static QStringList localAddresses();

    void setAnnouncementTargets(
        std::vector<QHostAddress> targets);

private:
    void updateAnnouncement();

    GameMode mode_;

    QtScheduler scheduler_;
    QtHostServer server_;
    NetworkHost host_;
    QtLanAnnouncer announcer_;

    discovery::Announcement announcement_;
    QTimer stateTimer_;

    QString error_;
    bool started_ = false;
};