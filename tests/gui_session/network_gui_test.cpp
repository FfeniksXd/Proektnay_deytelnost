#include "gameboard.h"
#include "gamewindow.h"
#include "sessionbinding.h"
#include "HostedGame.h"

#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>

namespace {
quint16 freePort() {
    QTcpServer reserve;
    return reserve.listen(QHostAddress::LocalHost) ? reserve.serverPort() : 0;
}

QPushButton* button(QWidget& window, const char* name) {
    for (auto* control : window.findChildren<QPushButton*>(name)) {
        if (control->isVisible()) {
            return control;
        }
    }
    return nullptr;
}

struct Ui {
    Ui() {
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.show();
    }

    QString status() const { return window.findChild<QLabel*>("status")->text(); }
    QString side() const { return window.findChild<QLabel*>("networkSide")->text(); }

    void clickButton(const char* name) {
        auto* control = button(window, name);
        QVERIFY(control && control->isEnabled());
        QTest::mouseClick(control, Qt::LeftButton);
    }

    template<class Edit>
    void networkDialog(Edit edit) {
        QTimer::singleShot(0, &window, [this, edit] {
            auto* dialog = window.findChild<QDialog*>("terminal");
            QVERIFY(dialog && dialog->isVisible());
            edit(*dialog);
            if (dialog->isVisible()) {
                dialog->reject();
            }
        });
        clickButton("networkGame");
    }

    void host(quint16 port, const QString& name, const QString& side) {
        networkDialog([&](QDialog& dialog) {
            dialog.findChild<QLineEdit*>("networkGameName")->setText(name);
            dialog.findChild<QSpinBox*>("networkHostPort")->setValue(port);
            auto* chooseSide = dialog.findChild<QComboBox*>("networkHostSide");
            const int index = chooseSide->findText(side);
            QVERIFY(index >= 0);
            chooseSide->setCurrentIndex(index);
            auto* create = button(dialog, "hostNetworkGame");
            QVERIFY(create && create->isEnabled());
            QTest::mouseClick(create, Qt::LeftButton);
        });
        QVERIFY(status().startsWith(QStringLiteral("ОЖИДАНИЕ СОПЕРНИКА")));
    }

    void join(quint16 port) {
        networkDialog([&](QDialog& dialog) {
            dialog.findChild<QTabWidget*>("networkTabs")->setCurrentIndex(1);
            dialog.findChild<QLineEdit*>("networkAddress")->setText("127.0.0.1");
            dialog.findChild<QSpinBox*>("networkPort")->setValue(port);
            auto* join = button(dialog, "joinNetworkGame");
            QVERIFY(join && join->isEnabled());
            QTest::mouseClick(join, Qt::LeftButton);
        });
    }

    void clickCell(int row, int col, int size = 3) {
        QVERIFY(board->isEnabled());
        const int cellSize = (std::min(board->width(), board->height()) - 4) / size;
        const int left = (board->width() - size * cellSize) / 2;
        const int top = (board->height() - size * cellSize) / 2;
        QTest::mouseClick(board, Qt::LeftButton, Qt::NoModifier,
                          {left + col * cellSize + cellSize / 2, top + row * cellSize + cellSize / 2});
    }

    GameWindow window;
    SessionBinding binding{window};
    GameBoard* board = window.findChild<GameBoard*>();
};

class LoopbackRelay {
public:
    bool start(quint16 hostPort) {
        QObject::connect(&listener_, &QTcpServer::newConnection, &listener_, [this, hostPort] {
            auto* client = listener_.nextPendingConnection();
            if (paused_) {
                client->abort();
                client->deleteLater();
                return;
            }
            auto* host = new QTcpSocket(client);
            currentClient_ = client;
            const auto forward = [this, client, host] {
                if (host->state() == QAbstractSocket::ConnectedState) {
                    const auto data = client->readAll();
                    if (!silent_) {
                        host->write(data);
                    }
                }
            };
            QObject::connect(client, &QTcpSocket::readyRead, host, forward);
            QObject::connect(host, &QTcpSocket::connected, client, forward);
            QObject::connect(host, &QTcpSocket::readyRead, client, [this, host, client] {
                const auto data = host->readAll();
                if (!silent_) {
                    client->write(data);
                }
            });
            QObject::connect(client, &QTcpSocket::disconnected, host, [host, client] {
                host->abort();
                client->deleteLater();
            });
            QObject::connect(host, &QTcpSocket::disconnected, client, [client] { client->abort(); });
            host->connectToHost(QHostAddress::LocalHost, hostPort);
        });
        return listener_.listen(QHostAddress::LocalHost);
    }

    quint16 port() const { return listener_.serverPort(); }

    void pause() {
        paused_ = true;
        if (currentClient_) {
            currentClient_->abort();
        }
    }

    void resume() { paused_ = false; }
    void silence() { silent_ = true; }

private:
    QTcpServer listener_;
    QPointer<QTcpSocket> currentClient_;
    bool paused_ = false;
    bool silent_ = false;
};

void playWinningMoves(Ui& x, Ui& o) {
    const int moves[5][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}, {0, 2}};
    for (int i = 0; i < 5; ++i) {
        auto& current = i % 2 == 0 ? x : o;
        const auto mark = i % 2 == 0 ? Cell::X : Cell::O;
        const int row = moves[i][0];
        const int column = moves[i][1];
        QTRY_VERIFY(current.board->isEnabled());
        QSignalSpy activation(current.board, &GameBoard::cellActivated);
        current.clickCell(row, column);
        QCOMPARE(activation.size(), 1);
        QCOMPARE(activation.first().at(0).toInt(), row);
        QCOMPARE(activation.first().at(1).toInt(), column);
        QTRY_COMPARE(x.board->displayedCell(row, column), mark);
        QTRY_COMPARE(o.board->displayedCell(row, column), mark);
    }
    QTRY_COMPARE(x.status(), QStringLiteral("ПОБЕДИЛ: X"));
    QTRY_COMPARE(o.status(), QStringLiteral("ПОБЕДИЛ: X"));
}

}

class NetworkGuiTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir settings_;

private slots:
    void initTestCase() {
        QVERIFY(settings_.isValid());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings_.path());
    }

    void joinsGameFoundThroughLanCatalog() {
        HostedGame host({"Classic", 3, 3, false}, HostSide::X);
        HostedGame otherHost({"Classic", 3, 3, false}, HostSide::X);
        host.setAnnouncementTargets({QHostAddress(QHostAddress::LocalHost)});
        otherHost.setAnnouncementTargets({QHostAddress(QHostAddress::LocalHost)});
        Ui client;
        const QString gameName = QStringLiteral("Проверка локальной партии");
        const QString otherName = QStringLiteral("Контрольная комната");
        QVERIFY2(host.start(gameName, 0), qPrintable(host.errorString()));
        QVERIFY2(otherHost.start(otherName, 0), qPrintable(otherHost.errorString()));
        client.networkDialog([&](QDialog& dialog) {
            dialog.findChild<QTabWidget*>("networkTabs")->setCurrentIndex(1);
            auto* list = dialog.findChild<QListWidget*>("lanGames");
            auto* search = dialog.findChild<QLineEdit*>("lanGameSearch");
            auto* address = dialog.findChild<QLineEdit*>("networkAddress");
            auto* join = button(dialog, "joinNetworkGame");
            QVERIFY(list && search && search->isVisible() && address && join);
            const auto matchingGames = [&] {
                return list->findItems(gameName, Qt::MatchStartsWith);
            };
            const auto otherGames = [&] {
                return list->findItems(otherName, Qt::MatchStartsWith);
            };
            QTRY_VERIFY_WITH_TIMEOUT(!matchingGames().isEmpty() && !otherGames().isEmpty(), 7000);

            search->setText(QStringLiteral("  ЛОКАЛЬНОЙ  "));
            QCOMPARE(matchingGames().size(), 1);
            QVERIFY(otherGames().isEmpty());
            list->setCurrentItem(matchingGames().first());
            search->setText(QStringLiteral("партии"));
            QVERIFY(list->currentItem());

            search->setText(QStringLiteral("несуществующая-комната-5a9f"));
            QCOMPARE(list->count(), 0);
            QVERIFY(!join->isEnabled());
            address->setText(QStringLiteral("example.invalid"));
            search->clear();
            QVERIFY(!matchingGames().isEmpty() && !otherGames().isEmpty());
            QCOMPARE(address->text(), QStringLiteral("example.invalid"));

            search->setText(QStringLiteral("ЛОКАЛЬНОЙ"));
            QCOMPARE(matchingGames().size(), 1);
            list->setCurrentItem(matchingGames().first());
            QCOMPARE(address->text(), QStringLiteral("127.0.0.1"));
            QCOMPARE(dialog.findChild<QSpinBox*>("networkPort")->value(), int(host.port()));
            QVERIFY(join->isEnabled());
            QTest::mouseClick(join, Qt::LeftButton);
        });
        QTRY_COMPARE_WITH_TIMEOUT(client.side(), QStringLiteral("Вы играете за O"), 3000);
        QVERIFY(host.controller()->makeHumanMove({1, 1}));
        QTRY_COMPARE(client.board->displayedCell(1, 1), Cell::X);
    }

    void choosesSideAndPlaysWithAgreedUndoAndRestart() {
        const quint16 port = freePort();
        QVERIFY(port);
        Ui host;
        Ui client;
        host.host(port, QStringLiteral("Два окна"), QStringLiteral("O"));
        client.join(port);
        QTRY_COMPARE_WITH_TIMEOUT(host.side(), QStringLiteral("Вы играете за O"), 3000);
        QTRY_COMPARE_WITH_TIMEOUT(client.side(), QStringLiteral("Вы играете за X"), 3000);
        QVERIFY(!host.board->isEnabled());
        QVERIFY(client.board->isEnabled());

        client.clickCell(1, 1);
        QTRY_COMPARE(host.board->displayedCell(1, 1), Cell::X);
        QTRY_COMPARE(client.board->displayedCell(1, 1), Cell::X);
        QVERIFY(!button(host.window, "undoMove")->isEnabled());
        client.clickButton("undoMove");
        QTRY_VERIFY(button(host.window, "declineNetworkRequest"));
        host.clickButton("declineNetworkRequest");
        QTRY_VERIFY(client.status().startsWith(QStringLiteral("ОТМЕНА ХОДА ОТКЛОНЕНА")));
        QCOMPARE(client.board->displayedCell(1, 1), Cell::X);

        client.clickButton("undoMove");
        QTRY_VERIFY(button(host.window, "acceptNetworkRequest"));
        host.clickButton("acceptNetworkRequest");
        QTRY_COMPARE(client.board->displayedCell(1, 1), Cell::Empty);
        QCOMPARE(host.board->displayedCell(1, 1), Cell::Empty);

        playWinningMoves(client, host);
        host.clickButton("restartGame");
        QTRY_VERIFY(button(client.window, "declineNetworkRequest"));
        client.clickButton("declineNetworkRequest");
        QTRY_VERIFY(host.status().startsWith(QStringLiteral("ПЕРЕЗАПУСК ОТКЛОНЁН")));
        QCOMPARE(host.board->displayedCell(0, 0), Cell::X);
        host.clickButton("restartGame");
        QTRY_VERIFY(button(client.window, "acceptNetworkRequest"));
        client.clickButton("acceptNetworkRequest");
        QTRY_COMPARE(host.side(), QStringLiteral("Вы играете за X"));
        QTRY_COMPARE(client.side(), QStringLiteral("Вы играете за O"));
        QTRY_COMPARE(client.board->displayedCell(0, 0), Cell::Empty);
        QVERIFY(host.board->isEnabled());
        QVERIFY(!client.board->isEnabled());
    }

    void cannotJoinGameAlreadyHostedInSameWindow() {
        const quint16 port = freePort();
        QVERIFY(port);
        Ui host;
        host.host(port, QStringLiteral("Собственная партия"), QStringLiteral("X"));
        host.networkDialog([&](QDialog& dialog) {
            dialog.findChild<QTabWidget*>("networkTabs")->setCurrentIndex(1);
            auto* address = dialog.findChild<QLineEdit*>("networkAddress");
            auto* joinPort = dialog.findChild<QSpinBox*>("networkPort");
            auto* join = button(dialog, "joinNetworkGame");
            QVERIFY(address && joinPort && join);
            joinPort->setValue(port);
            address->setText(QStringLiteral("127.0.0.1"));
            QVERIFY(!join->isEnabled());
            address->setText(QStringLiteral("localhost"));
            QVERIFY(!join->isEnabled());
            for (const auto& localAddress : HostedGame::localAddresses()) {
                address->setText(localAddress);
                QVERIFY(!join->isEnabled());
            }
            address->setText(QStringLiteral("localhost"));
            joinPort->setValue(port == 65535 ? port - 1 : port + 1);
            QVERIFY(join->isEnabled());
        });
        Ui client;
        client.join(port);
        QTRY_COMPARE(client.side(), QStringLiteral("Вы играете за O"));
    }

    void showsCountdownAndAutomaticallyResumesAfterSocketLoss() {
        const quint16 port = freePort();
        QVERIFY(port);
        Ui host;
        LoopbackRelay relay;
        Ui client;
        host.host(port, QStringLiteral("Переподключение"), QStringLiteral("X"));
        QVERIFY(relay.start(port));
        client.join(relay.port());
        QTRY_VERIFY(host.board->isEnabled());
        QTRY_COMPARE(client.side(), QStringLiteral("Вы играете за O"));
        host.clickCell(1, 1);
        QTRY_COMPARE(client.board->displayedCell(1, 1), Cell::X);
        QVERIFY(client.board->isEnabled());

        relay.pause();
        const auto countdown = QStringLiteral("ОЖИДАНИЕ ВОССТАНОВЛЕНИЯ СВЯЗИ");
        QTRY_VERIFY(host.status().startsWith(countdown));
        QTRY_VERIFY(client.status().startsWith(countdown));
        QVERIFY(!host.board->isEnabled() && !client.board->isEnabled());
        QVERIFY(!button(client.window, "restartGame")->isEnabled());
        const QString firstTick = client.status();
        QTRY_VERIFY_WITH_TIMEOUT(client.status().startsWith(countdown) && client.status() != firstTick, 3500);

        relay.resume();
        QTRY_COMPARE_WITH_TIMEOUT(host.status(), QStringLiteral("ХОД: O"), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(client.status(), QStringLiteral("ХОД: O"), 5000);
        QCOMPARE(client.board->displayedCell(1, 1), Cell::X);
        QVERIFY(client.board->isEnabled());
        client.clickCell(0, 0);
        QTRY_COMPARE(host.board->displayedCell(0, 0), Cell::O);
    }

    void disablesRestartAfterDisconnectAtEndOfGame_data() {
        QTest::addColumn<bool>("socketClosed");
        QTest::newRow("tcp-closed") << true;
        QTest::newRow("heartbeat-timeout") << false;
    }

    void disablesRestartAfterDisconnectAtEndOfGame() {
        QFETCH(bool, socketClosed);
        const quint16 port = freePort();
        QVERIFY(port);
        Ui host;
        LoopbackRelay relay;
        Ui client;
        host.host(port, QStringLiteral("Обрыв после партии"), QStringLiteral("X"));
        QVERIFY(relay.start(port));
        client.join(relay.port());
        QTRY_COMPARE(client.side(), QStringLiteral("Вы играете за O"));
        playWinningMoves(host, client);
        QVERIFY(button(host.window, "restartGame")->isEnabled());
        QVERIFY(button(client.window, "restartGame")->isEnabled());
        host.clickButton("restartGame");
        QTRY_VERIFY(button(client.window, "acceptNetworkRequest"));

        if (socketClosed) {
            relay.pause();
        } else {
            relay.silence();
        }

        const int timeout = socketClosed ? 3000 : 21000;
        QTRY_VERIFY_WITH_TIMEOUT(!button(host.window, "restartGame")->isEnabled()
                                 && !button(client.window, "acceptNetworkRequest"), timeout);
        QVERIFY(!button(client.window, "restartGame")->isEnabled());
        QCOMPARE(host.status(), QStringLiteral("ПОБЕДИЛ: X"));
        QCOMPARE(client.status(), QStringLiteral("ПОБЕДИЛ: X"));
        QCOMPARE(host.board->displayedCell(0, 2), Cell::X);
        QCOMPARE(client.board->displayedCell(0, 2), Cell::X);
    }

    void fourByFourNetworkGameEndsOnlyOnFourthMark() {
        const auto port = freePort();
        QVERIFY(port);
        Ui host;
        Ui client;
        host.window.findChild<QLineEdit*>("boardSize")->setText("4");
        host.host(port, QStringLiteral("Проверка 4×4"), QStringLiteral("X"));
        client.join(port);
        QTRY_COMPARE(client.binding.controller()->board().size(), 4);
        for (int col = 0; col < 3; ++col) {
            QTRY_VERIFY(host.board->isEnabled());
            host.clickCell(0,col,4);
            QTRY_COMPARE(client.board->displayedCell(0,col), Cell::X);
            QTRY_VERIFY(client.board->isEnabled());
            client.clickCell(1,col,4);
            QTRY_COMPARE(host.board->displayedCell(1,col), Cell::O);
            QVERIFY(!host.binding.controller()->isGameOver());
        }
        QTRY_VERIFY(host.board->isEnabled());
        host.clickCell(0,3,4);
        QTRY_COMPARE(client.status(), QStringLiteral("ПОБЕДИЛ: X"));
        QCOMPARE(host.status(), client.status());
        QVERIFY(!host.board->isEnabled() && !client.board->isEnabled());
    }

    void reportsWelcomeTimeout() {
        QTcpServer silentServer;
        QVERIFY(silentServer.listen(QHostAddress::LocalHost));
        Ui client;
        client.join(silentServer.serverPort());
        QVERIFY(client.status().startsWith(QStringLiteral("ПОДКЛЮЧЕНИЕ")));
        QTRY_VERIFY(silentServer.hasPendingConnections());
        QTRY_COMPARE_WITH_TIMEOUT(client.status(), QStringLiteral("ОШИБКА: Хост не отвечает"), 12500);
        QVERIFY(!client.board->isEnabled());
    }

    void hostRejectsConnectionWithoutHelloAndCanStillPlay() {
        const quint16 port = freePort();
        QVERIFY(port);
        Ui host;
        host.host(port, QStringLiteral("Проверка таймаута"), QStringLiteral("X"));
        QTcpSocket silentClient;
        silentClient.connectToHost(QHostAddress::LocalHost, port);
        QTRY_COMPARE(silentClient.state(), QAbstractSocket::ConnectedState);
        QTRY_COMPARE_WITH_TIMEOUT(silentClient.state(), QAbstractSocket::UnconnectedState, 7000);
        QVERIFY(host.status().startsWith(QStringLiteral("ОЖИДАНИЕ СОПЕРНИКА")));
        Ui client;
        client.join(port);
        QTRY_VERIFY(host.board->isEnabled());
        QTRY_COMPARE(client.side(), QStringLiteral("Вы играете за O"));
    }
};

QTEST_MAIN(NetworkGuiTest)
#include "network_gui_test.moc"
