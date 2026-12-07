#include "sessionbinding.h"
#include "gamewindow.h"
#include "networkdialog.h"
#include "localgame.h"
#include "guibackend.h"

#include <QMessageBox>
#include <QPushButton>

#include <algorithm>
#include <utility>

namespace {
QString symbol(Cell player) {
    return player == Cell::X ? QStringLiteral("X") : QStringLiteral("O");
}
}

SessionBinding::SessionBinding(GameWindow& window, GuiBackend& backend)
    : window_(window), backend_(backend) {
    window_.setBoardInteractive(false);
    window_.setNetworkAvailable();
    window_.setContinueAvailable(loadLocalGame().has_value());
    reconnectTimer_.setInterval(1000);
    connect(&reconnectTimer_, &QTimer::timeout, this, &SessionBinding::showReconnectCountdown);
    connect(&window_, &GameWindow::newGameRequested, this,
            [this](int size, int length, bool againstBot, int difficulty, Cell humanSide) {
                const SessionConfig config{{"Classic", size, length, false},
                                            againstBot && humanSide == Cell::O ? PlayerType::AI : PlayerType::Human,
                                            againstBot && humanSide == Cell::X ? PlayerType::AI : PlayerType::Human,
                                            difficulty};
                clearSession();
                localConfig_ = config;
                session_ = backend_.newLocal(config);
                if (!session_) {
                    window_.showStatus(tr("НЕ УДАЛОСЬ СОЗДАТЬ ЛОКАЛЬНУЮ ПАРТИЮ"));
                    return;
                }
                bind(session_->controller());
                controller_->start();
            });
    connect(&window_, &GameWindow::continueGameRequested, this, &SessionBinding::continueGame);
    connect(&window_, &GameWindow::networkGameRequested, this, &SessionBinding::openNetworkDialog);
    connect(&window_, &GameWindow::cellActivated, this, [this](int row, int column) {
        if (controller_ && !controller_->makeHumanMove({row, column})) {
            window_.showStatus(QStringLiteral("ХОД НЕ ПРИНЯТ"));
        }
    });
    connect(&window_, &GameWindow::undoRequested, this, [this] {
        if (controller_) {
            controller_->requestUndo();
        }
    });
    connect(&window_, &GameWindow::restartRequested, this, [this] {
        if (controller_) {
            controller_->requestRestart();
        }
    });
}

void SessionBinding::continueGame() {
    const auto save = loadLocalGame();
    if (!save) {
        window_.setContinueAvailable(false);
        window_.showStatus(tr("НЕ УДАЛОСЬ ОТКРЫТЬ СОХРАНЁННУЮ ПАРТИЮ"));
        return;
    }
    auto restored = backend_.restoreLocal(save->config, save->moves);
    if (!restored) {
        discardLocalGame();
        window_.setContinueAvailable(false);
        window_.showStatus(tr("СОХРАНЕНИЕ ПАРТИИ ПОВРЕЖДЕНО"));
        return;
    }
    clearSession();
    localConfig_ = save->config;
    session_ = std::move(restored);
    Cell side = Cell::X;
    for (const auto& move : save->moves) {
        localHistory_.push_back({move, side});
        side = side == Cell::X ? Cell::O : Cell::X;
    }
    const bool botOpens = localConfig_.playerX == PlayerType::AI;
    window_.showLocalSettings(localConfig_.mode.boardSize, botOpens || localConfig_.playerO == PlayerType::AI,
                              localConfig_.aiDifficulty, botOpens ? Cell::O : Cell::X);
    bind(session_->controller());
    onBoardChanged(controller_->board());
    onTurnChanged(controller_->currentPlayer());
    session_->resume();
}

bool SessionBinding::writeLocalGame() {
    if (!controller_ || kind_ != Kind::Local) return true;
    const bool keep = !controller_->isGameOver() && !localHistory_.empty();
    const bool written = keep ? saveLocalGame(localConfig_, localHistory_) : discardLocalGame();
    window_.setContinueAvailable(written ? keep : loadLocalGame().has_value());
    return written;
}

SessionBinding::~SessionBinding() {
    clearSession();
}

void SessionBinding::clearSession() {
    dismissConsent();
    reconnectTimer_.stop();
    if (controller_) {
        controller_->setObserver(nullptr);
    }
    controller_ = nullptr;
    session_.reset();
    kind_ = Kind::Local;
    localHistory_.clear();
    phase_ = Phase::Stopped;
    turn_ = Cell::X;
    thinking_ = false;
    hasMoves_ = false;
    networkSide_.reset();
    window_.showNetworkSide({});
    updateControls();
}

void SessionBinding::bind(IGameController& controller) {
    controller_ = &controller;
    phase_ = Phase::Waiting;
    controller_->setObserver(this);
}

const IGameController* SessionBinding::controller() const {
    return controller_;
}

void SessionBinding::openNetworkDialog(int size, int winLength) {
    NetworkDialog dialog(size, session_ ? session_->listeningPort() : 0, backend_, &window_);
    const int choice = dialog.exec();
    if (choice == NetworkDialog::Create) {
        hostGame(size, winLength, dialog.gameName(), dialog.hostSide(), dialog.hostPort());
    } else if (choice == NetworkDialog::Join) {
        joinGame(dialog.address(), dialog.joinPort());
    }
}

void SessionBinding::hostGame(int size, int winLength, const QString& name, HostSide side, quint16 port) {
    if (session_ && session_->listeningPort() == port) {
        clearSession();
    }
    auto result = backend_.host(GameMode{"Classic", size, winLength, false}, side, name, port);
    if (!result.session) {
        window_.showStatus(tr("НЕ УДАЛОСЬ СОЗДАТЬ ПАРТИЮ · %1").arg(result.error));
        return;
    }

    clearSession();
    kind_ = Kind::Hosting;
    session_ = std::move(result.session);
    bind(session_->controller());
    onBoardChanged(controller_->board());
    const QString addresses = backend_.localAddresses().join(QStringLiteral(", "));
    const QString waiting = tr("ОЖИДАНИЕ СОПЕРНИКА · ПОРТ %1").arg(session_->listeningPort());
    window_.showStatus(addresses.isEmpty() ? waiting : waiting + tr("\nАдрес: %1").arg(addresses));
}

void SessionBinding::joinGame(const QString& address, quint16 port) {
    auto game = backend_.join(address, port);
    if (!game) {
        window_.showStatus(tr("НЕ УДАЛОСЬ НАЧАТЬ ПОДКЛЮЧЕНИЕ"));
        return;
    }
    clearSession();
    kind_ = Kind::Joined;
    session_ = std::move(game);
    bind(session_->controller());
    onBoardChanged(controller_->board());
    window_.showStatus(tr("ПОДКЛЮЧЕНИЕ К %1:%2").arg(address).arg(port));
}

void SessionBinding::onGameStarted(Cell yourSide) {
    dismissConsent();
    reconnectTimer_.stop();
    phase_ = Phase::Playing;
    networkSide_ = yourSide;
    window_.showNetworkSide(symbol(yourSide));
}

void SessionBinding::onBoardChanged(const Board& board) {
    if (board.size() < 3 || board.size() > 20) {
        phase_ = Phase::Stopped;
        updateControls();
        window_.showStatus(tr("ОШИБКА: НЕДОПУСТИМЫЙ РАЗМЕР ПОЛЯ"));
        return;
    }
    if (kind_ == Kind::Local) {
        const auto firstUndone = std::find_if(localHistory_.begin(), localHistory_.end(),
                                             [&board](const MoveRecord& move) {
            return board.get(move.pos.row, move.pos.col) != move.player;
        });
        localHistory_.erase(firstUndone, localHistory_.end());
    }
    auto cells = board.cells();
    hasMoves_ = std::any_of(cells.begin(), cells.end(), [](Cell cell) {
        return cell != Cell::Empty;
    });
    window_.showPosition(board.size(), std::move(cells));
    updateControls();
}

void SessionBinding::onMoveApplied(const MoveRecord& move, int moveNo) {
    if (kind_ == Kind::Local && moveNo == static_cast<int>(localHistory_.size()) + 1) {
        localHistory_.push_back(move);
    }
}

void SessionBinding::onTurnChanged(Cell player) {
    if (phase_ == Phase::Stopped) return;
    turn_ = player;
    thinking_ = false;
    if (phase_ != Phase::Paused) {
        phase_ = Phase::Playing;
        showTurn();
    }
    if (!writeLocalGame()) window_.showStatus(tr("НЕ УДАЛОСЬ ЗАПИСАТЬ СОХРАНЕНИЕ ПАРТИИ"));
    updateControls();
}

void SessionBinding::onGameOver(std::optional<Cell> winner) {
    phase_ = Phase::Finished;
    dismissConsent();
    updateControls();
    const auto result = winner ? QStringLiteral("ПОБЕДИЛ: %1").arg(symbol(*winner))
                               : QStringLiteral("НИЧЬЯ");
    window_.showStatus(writeLocalGame() ? result : result + tr("\nНЕ УДАЛОСЬ УДАЛИТЬ СОХРАНЕНИЕ"));
}

void SessionBinding::onThinkingChanged(Cell player, bool thinking) {
    thinking_ = thinking;
    updateControls();
    if (phase_ != Phase::Playing) {
        return;
    }
    if (thinking) {
        window_.showStatus(QStringLiteral("ОЖИДАНИЕ ХОДА: %1").arg(symbol(player)));
    } else {
        showTurn();
    }
}

void SessionBinding::onPlayerStalled(Cell player) {
    phase_ = Phase::Finished;
    updateControls();
    window_.showStatus(QStringLiteral("ИГРОК %1 НЕ СМОГ СДЕЛАТЬ ХОД").arg(symbol(player)));
}

void SessionBinding::onGameAborted(const std::string& reason) {
    dismissConsent();
    reconnectTimer_.stop();
    phase_ = Phase::Stopped;
    updateControls();
    window_.showStatus(QString::fromStdString(reason));
}

void SessionBinding::onError(const std::string&, const std::string& text) {
    if (phase_ == Phase::Waiting) {
        phase_ = Phase::Stopped;
        updateControls();
    }
    window_.showStatus(QStringLiteral("ОШИБКА: %1").arg(QString::fromStdString(text)));
}

void SessionBinding::updateControls() {
    const bool playing = phase_ == Phase::Playing;
    const bool actions = !consent_ && (playing || phase_ == Phase::Finished);
    const bool local = kind_ == Kind::Local;
    const bool myTurn = local
        ? (turn_ == Cell::X ? localConfig_.playerX : localConfig_.playerO) == PlayerType::Human
        : networkSide_ == turn_;
    window_.setBoardInteractive(playing && !consent_ && !thinking_ && myTurn);
    const auto minimumMoves = localConfig_.playerX == PlayerType::AI ? 1u : 0u;
    const bool canUndo = local ? localHistory_.size() > minimumMoves : hasMoves_ && playing && !myTurn;
    window_.setUndoAvailable(actions && canUndo);
    window_.setRestartAvailable(actions);
}

void SessionBinding::showTurn() {
    window_.showStatus(tr("ХОД: %1").arg(symbol(turn_)));
}

void SessionBinding::onOpponentDisconnected(int secondsLeft) {
    if (phase_ == Phase::Stopped) {
        return;
    }

    dismissConsent();
    if (phase_ == Phase::Finished) {
        reconnectTimer_.stop();
        phase_ = Phase::Stopped;
        updateControls();
        return;
    }

    phase_ = Phase::Paused;
    thinking_ = false;
    reconnectSeconds_ = secondsLeft;
    reconnectElapsed_.start();
    showReconnectCountdown();
    reconnectTimer_.start();
    updateControls();
}

void SessionBinding::showReconnectCountdown() {
    const auto remaining = std::max<qint64>(0, reconnectSeconds_ - reconnectElapsed_.elapsed() / 1000);
    window_.showStatus(tr("ОЖИДАНИЕ ВОССТАНОВЛЕНИЯ СВЯЗИ · %1 с").arg(remaining));
}

void SessionBinding::onOpponentReconnected() {
    reconnectTimer_.stop();
    thinking_ = false;
    if (kind_ == Kind::Joined) {
        // The client receives the authoritative board after the reconnect event.
        phase_ = Phase::Waiting;
        window_.showStatus(tr("СВЯЗЬ ВОССТАНОВЛЕНА · ОБНОВЛЕНИЕ ПОЛЯ"));
    } else {
        phase_ = Phase::Playing;
        showTurn();
    }
    updateControls();
}

void SessionBinding::onUndoRequested() {
    askForConsent(tr("Отмена хода"), tr("Соперник просит отменить свой последний ход."),
                  &IGameController::respondToUndo);
}

void SessionBinding::onUndoDeclined() {
    window_.showStatus(tr("ОТМЕНА ХОДА ОТКЛОНЕНА · ХОД: %1").arg(symbol(turn_)));
}

void SessionBinding::onRestartRequested() {
    askForConsent(tr("Перезапуск"), tr("Соперник предлагает начать партию заново."),
                  &IGameController::respondToRestart);
}

void SessionBinding::onRestartDeclined() {
    if (phase_ == Phase::Finished) {
        window_.showStatus(tr("ПЕРЕЗАПУСК ОТКЛОНЁН · ПАРТИЯ ОКОНЧЕНА"));
    } else {
        window_.showStatus(tr("ПЕРЕЗАПУСК ОТКЛОНЁН · ХОД: %1").arg(symbol(turn_)));
    }
}

void SessionBinding::askForConsent(const QString& title, const QString& text, RequestResponse respond) {
    dismissConsent();
    auto* box = new QMessageBox(QMessageBox::Question, title, text, QMessageBox::NoButton, &window_);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setObjectName("networkConsent");
    auto* accept = box->addButton(tr("Согласиться"), QMessageBox::AcceptRole);
    accept->setObjectName("acceptNetworkRequest");
    auto* decline = box->addButton(tr("Отклонить"), QMessageBox::RejectRole);
    decline->setObjectName("declineNetworkRequest");
    box->setDefaultButton(decline);
    connect(box, &QMessageBox::finished, this, [this, box, accept, respond] {
        consent_.clear();
        (controller_->*respond)(box->clickedButton() == accept);
        updateControls();
    });
    consent_ = box;
    updateControls();
    box->open();
}

void SessionBinding::dismissConsent() {
    if (consent_) {
        disconnect(consent_, nullptr, this, nullptr);
        consent_->close();
        consent_.clear();
    }
}
