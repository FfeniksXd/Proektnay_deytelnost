#pragma once

#include "IGameController.h"

#include <QObject>
#include <memory>

class GameWindow;
class QtHostServer;
class QtTcpConnection;

class SessionBinding : public QObject, private IGameObserver {
public:
    explicit SessionBinding(GameWindow& window);
    ~SessionBinding() override;

    void attach(std::unique_ptr<IGameController> controller, bool localActions);
    const IGameController* controller() const;

private:
    void hostGame(int size, int winLength, quint16 port);
    void joinGame(const QString& address, quint16 port);
    void onGameStarted(Cell yourSide) override;
    void onBoardChanged(const Board& board) override;
    void onTurnChanged(Cell player) override;
    void onGameOver(std::optional<Cell> winner) override;
    void onThinkingChanged(Cell player, bool thinking) override;
    void onPlayerStalled(Cell player) override;
    void onGameAborted(const std::string& reason) override;
    void onError(const std::string& code, const std::string& text) override;

    GameWindow& window_;
    // The controller releases its connections before the transport is destroyed.
    std::unique_ptr<QtHostServer> hostServer_;
    std::unique_ptr<QtTcpConnection> clientConnection_;
    std::unique_ptr<IGameController> controller_;
    std::optional<Cell> networkSide_;
    bool localActions_ = false;
};
