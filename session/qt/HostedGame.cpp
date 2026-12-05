#include "HostedGame.h"
#include "GameName.h"

#include <QNetworkInterface>
#include <stdexcept>
#include <utility>

namespace {

GameMode validateMode(GameMode mode) {
    if (mode.boardSize < 1 ||
        mode.boardSize > 60 ||
        mode.winLength < 1 ||
        mode.winLength > mode.boardSize) {

        throw std::invalid_argument("Invalid game mode");
    }

    return mode;
}

HostOptions makeOptions(QtScheduler& scheduler,
                        HostSide side) {
    HostOptions options;
    options.scheduler = &scheduler;
    options.side = side;
    return options;
}

} // namespace

HostedGame::HostedGame(GameMode mode, HostSide side)
    : mode_(validateMode(std::move(mode))),
      server_([this](IConnection& connection) {
          host_.acceptConnection(connection);
      }),
      host_(mode_, makeOptions(scheduler_, side)),
      announcer_(scheduler_) {

    stateTimer_.setInterval(100);

    QObject::connect(
        &stateTimer_,
        &QTimer::timeout,
        &stateTimer_,
        [this] {
            updateAnnouncement();
        }
    );
}

HostedGame::~HostedGame() {
    stateTimer_.stop();
    announcer_.stop();
    server_.close();

    host_.setObserver(nullptr);
}

bool HostedGame::start(const QString& gameName,
                       quint16 tcpPort,
                       quint16 udpPort) {
    if (started_) {
        error_ = "Игра уже создана";
        return false;
    }

    error_.clear();

    const auto name =
        gamename::sanitize(gameName.toStdString());

    if (!name) {
        error_ = "Недопустимое название игры";
        return false;
    }

    if (udpPort == 0) {
        error_ = "Недопустимый UDP-порт";
        return false;
    }

    if (!server_.listen(tcpPort)) {
        error_ = server_.errorString();
        return false;
    }

    announcement_.name = *name;
    announcement_.tcpPort = server_.port();
    announcement_.boardSize = mode_.boardSize;
    announcement_.winLength = mode_.winLength;
    announcement_.misere = mode_.misere;
    announcement_.open = true;

    announcer_.start(announcement_, udpPort);

    started_ = true;

    host_.start();
    stateTimer_.start();

    return true;
}

IGameController* HostedGame::controller() {
    return &host_;
}

quint16 HostedGame::port() const {
    return server_.port();
}

QString HostedGame::errorString() const {
    return error_;
}

void HostedGame::updateAnnouncement() {
    const bool open =
        host_.state() ==
        NetworkHost::State::WaitingForClient;

    if (announcement_.open == open) {
        return;
    }

    announcement_.open = open;
    announcer_.update(announcement_);
}

QStringList HostedGame::localAddresses() {
    QStringList result;

    for (const auto& iface :
         QNetworkInterface::allInterfaces()) {

        const auto flags = iface.flags();

        if (!flags.testFlag(QNetworkInterface::IsUp) ||
            !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }

        for (const auto& entry : iface.addressEntries()) {
            const auto ip = entry.ip();

            if (ip.protocol() !=
                QAbstractSocket::IPv4Protocol) {
                continue;
            }

            result.append(ip.toString());
        }
    }

    result.removeDuplicates();
    result.sort();

    return result;
}

void HostedGame::setAnnouncementTargets(
    std::vector<QHostAddress> targets) {

    announcer_.setTargets(std::move(targets));
}