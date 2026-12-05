#pragma once

#include "NetworkClient.h"
#include "QtTcpConnection.h"
#include "QtScheduler.h"
#include "GameDirectory.h"

#include <QObject>
#include <QString>
#include <memory>
#include <vector>

class JoinedGame {
public:
    explicit JoinedGame(NetTiming timing = {});

    ~JoinedGame();

    JoinedGame(const JoinedGame&) = delete;
    JoinedGame& operator=(const JoinedGame&) = delete;

    bool connectToHost(const QString& address,
                       quint16 port = 45454);

    bool connectToGame(const FoundGame& game);

    void disconnect();

    IGameController* controller();

private:
    QtTcpConnection* createConnection();
    void retire(QtTcpConnection* connection);

    QString address_;
    quint16 port_ = 45454;

    QObject context_;
    QtScheduler scheduler_;

    std::vector<std::unique_ptr<QtTcpConnection>>
        connections_;

    std::vector<std::unique_ptr<QtTcpConnection>>
        graveyard_;

    NetworkClient client_;
};