#pragma once

#include "GameSession.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <memory>

class GameWindow;
class HostedGame;
class JoinedGame;
class QMessageBox;
enum class HostSide;

class SessionBinding : public QObject, private IGameObserver {
public:
    explicit SessionBinding(GameWindow& window);
    ~SessionBinding() override;

    const IGameController* controller() const;

private:
    enum class Phase { Stopped, Waiting, Playing, Finished, Paused };
    using RequestResponse = void (IGameController::*)(bool);

    void openNetworkDialog(int size, int winLength);
    void hostGame(int size, int winLength, const QString& name, HostSide side, quint16 port);
    void joinGame(const QString& address, quint16 port);
    void clearSession();
    void bind(IGameController& controller);
    void updateControls();
    void continueGame();
    bool writeLocalGame();
    void showTurn();
    void showReconnectCountdown();
    void askForConsent(const QString& title, const QString& text, RequestResponse respond);
    void dismissConsent();
    void onGameStarted(Cell yourSide) override;
    void onBoardChanged(const Board& board) override;
    void onTurnChanged(Cell player) override;
    void onGameOver(std::optional<Cell> winner) override;
    void onThinkingChanged(Cell player, bool thinking) override;
    void onPlayerStalled(Cell player) override;
    void onUndoRequested() override;
    void onUndoDeclined() override;
    void onRestartRequested() override;
    void onRestartDeclined() override;
    void onOpponentDisconnected(int secondsLeft) override;
    void onOpponentReconnected() override;
    void onGameAborted(const std::string& reason) override;
    void onError(const std::string& code, const std::string& text) override;

    GameWindow& window_;
    std::unique_ptr<HostedGame> hostedGame_;
    std::unique_ptr<JoinedGame> joinedGame_;
    std::unique_ptr<GameSession> localGame_;
    SessionConfig localConfig_{};
    IGameController* controller_ = nullptr;
    QPointer<QMessageBox> consent_;
    QTimer reconnectTimer_;
    QElapsedTimer reconnectElapsed_;
    int reconnectSeconds_ = 0;
    Phase phase_ = Phase::Stopped;
    Cell turn_ = Cell::X;
    std::optional<Cell> networkSide_;
    bool hasMoves_ = false;
    bool thinking_ = false;
};
