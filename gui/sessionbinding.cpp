#include "sessionbinding.h"
#include "gamewindow.h"
#include "GameSession.h"
#include "NetworkClient.h"
#include "NetworkHost.h"
#include "QtHostServer.h"
#include "QtTcpConnection.h"

#include <algorithm>
#include <utility>

namespace {
QString symbol(Cell player) {
    return player == Cell::X ? QStringLiteral("X") : QStringLiteral("O");
}
}

SessionBinding::SessionBinding(GameWindow& window) : window_(window) {
    window_.setBoardInteractive(false);
    window_.setNetworkAvailable();
    connect(&window_, &GameWindow::newGameRequested, this,
            [this](int size, int length, bool againstBot, int difficulty) {
                const SessionConfig config{{"Classic", size, length, false}, PlayerType::Human,
                                            againstBot ? PlayerType::AI : PlayerType::Human,
                                            difficulty};
                attach(std::make_unique<GameSession>(config), true);
                controller_->start();
            });
    connect(&window_, &GameWindow::hostGameRequested, this, &SessionBinding::hostGame);
    connect(&window_, &GameWindow::joinGameRequested, this, &SessionBinding::joinGame);
    connect(&window_, &GameWindow::cellActivated, this, [this](int row, int column) {
        if (controller_ && !controller_->makeHumanMove({row, column})) {
            window_.showStatus(QStringLiteral("ХОД НЕ ПРИНЯТ"));
        }
    });
    connect(&window_, &GameWindow::undoRequested, this, [this] {
        if (controller_ && localActions_) {
            controller_->requestUndo();
        }
    });
    connect(&window_, &GameWindow::restartRequested, this, [this] {
        if (controller_ && localActions_) {
            controller_->requestRestart();
        }
    });
}

SessionBinding::~SessionBinding() {
    if (controller_) {
        controller_->setObserver(nullptr);
    }
}

void SessionBinding::attach(std::unique_ptr<IGameController> controller, bool localActions) {
    if (controller_) {
        controller_->setObserver(nullptr);
    }
    controller_ = std::move(controller);
    hostServer_.reset();
    clientConnection_.reset();
    localActions_ = localActions;
    networkSide_.reset();
    window_.showNetworkSide({});
    window_.setUndoAvailable(false);
    window_.setBoardInteractive(false);
    window_.setRestartAvailable(localActions_);
    if (!localActions_) {
        window_.showStatus(QStringLiteral("ОЖИДАНИЕ ПАРТИИ"));
    }
    controller_->setObserver(this);
}

const IGameController* SessionBinding::controller() const {
    return controller_.get();
}

void SessionBinding::hostGame(int size, int winLength, quint16 port) {
    auto host = std::make_unique<NetworkHost>(GameMode{"Classic", size, winLength, false});
    auto server = std::make_unique<QtHostServer>([controller = host.get()](IConnection& connection) {
        controller->acceptConnection(connection);
    });
    if (!server->listen(port)) {
        window_.showStatus(tr("НЕ УДАЛОСЬ ОТКРЫТЬ ПОРТ %1: %2").arg(port).arg(server->errorString()));
        return;
    }

    attach(std::move(host), false);
    hostServer_ = std::move(server);
    onBoardChanged(controller_->board());
    window_.showStatus(tr("ОЖИДАНИЕ СОПЕРНИКА · ПОРТ %1").arg(port));
    controller_->start();
}

void SessionBinding::joinGame(const QString& address, quint16 port) {
    auto client = std::make_unique<NetworkClient>();
    auto* peer = client.get();
    attach(std::move(client), false);
    onBoardChanged(controller_->board());
    window_.showStatus(tr("ПОДКЛЮЧЕНИЕ К %1:%2").arg(address).arg(port));
    clientConnection_ = std::make_unique<QtTcpConnection>();
    peer->connect(*clientConnection_);
    clientConnection_->connectToHost(address, port);
}

void SessionBinding::onGameStarted(Cell yourSide) {
    networkSide_ = yourSide;
    window_.showNetworkSide(symbol(yourSide));
}

void SessionBinding::onBoardChanged(const Board& board) {
    auto cells = board.cells();
    const bool hasMoves = std::any_of(cells.begin(), cells.end(), [](Cell cell) {
        return cell != Cell::Empty;
    });
    window_.setUndoAvailable(localActions_ && hasMoves);
    window_.showPosition(board.size(), std::move(cells));
}

void SessionBinding::onTurnChanged(Cell player) {
    window_.setBoardInteractive(!networkSide_ || *networkSide_ == player);
    window_.showStatus(QStringLiteral("ХОД: %1").arg(symbol(player)));
}

void SessionBinding::onGameOver(std::optional<Cell> winner) {
    if (hostServer_) {
        hostServer_->close();
    }
    window_.setBoardInteractive(false);
    window_.showStatus(winner ? QStringLiteral("ПОБЕДИЛ: %1").arg(symbol(*winner))
                              : QStringLiteral("НИЧЬЯ"));
}

void SessionBinding::onThinkingChanged(Cell player, bool thinking) {
    if (thinking) {
        window_.setBoardInteractive(false);
        window_.showStatus(QStringLiteral("ОЖИДАНИЕ ХОДА: %1").arg(symbol(player)));
    } else {
        onTurnChanged(controller_->currentPlayer());
    }
}

void SessionBinding::onPlayerStalled(Cell player) {
    window_.setBoardInteractive(false);
    window_.showStatus(QStringLiteral("ИГРОК %1 НЕ СМОГ СДЕЛАТЬ ХОД").arg(symbol(player)));
}

void SessionBinding::onGameAborted(const std::string& reason) {
    if (hostServer_) {
        hostServer_->close();
    }
    window_.setBoardInteractive(false);
    window_.showStatus(QString::fromStdString(reason));
}

void SessionBinding::onError(const std::string&, const std::string& text) {
    window_.showStatus(QStringLiteral("ОШИБКА: %1").arg(QString::fromStdString(text)));
}
