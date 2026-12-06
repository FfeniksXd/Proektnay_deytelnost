
// Интеграционные тесты фасадов: создание игры, поиск, подключение и возвращение в партию.
#include <gtest/gtest.h>
#include "HostedGame.h"
#include "JoinedGame.h"
#include "LanGameCatalog.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostAddress>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

const GameMode kClassic{"Classic", 3, 3, false};

// Крутим цикл событий Qt, пока не выполнится условие (или не истечёт время)
bool waitFor(const std::function<bool()>& condition, int timeoutMs = 3000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition()) {
        if (timer.elapsed() > timeoutMs) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return true;
}

void spin(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
}

// Вместо настоящего окна записываем события контроллера.
struct Gui : IGameObserver {
    int started = 0;
    int boardChanges = 0;
    int disconnected = 0;
    int reconnected = 0;
    int aborted = 0;
    Cell mySymbol = Cell::Empty;
    std::vector<std::string> errors;

    void onBoardChanged(const Board&) override { ++boardChanges; }
    void onTurnChanged(Cell) override {}
    void onGameOver(std::optional<Cell>) override {}

    void onGameStarted(Cell symbol) override {
        mySymbol = symbol;
        ++started;
    }

    void onOpponentDisconnected(int) override { ++disconnected; }
    void onOpponentReconnected() override { ++reconnected; }
    void onGameAborted(const std::string&) override { ++aborted; }
    void onError(const std::string& code, const std::string&) override { errors.push_back(code); }
};

// TCP-посредник между хостом и клиентом. Позволяет оборвать соединение,
// не уничтожая саму партию и не вызывая добровольный выход клиента.
class TcpProxy {
public:
    explicit TcpProxy(quint16 targetPort) : targetPort_(targetPort) {
        QObject::connect(&server_, &QTcpServer::newConnection, &server_,
                         [this] { acceptConnections(); });
    }

    ~TcpProxy() {
        server_.close();

        // Отцепляем обработчики до уничтожения сокетов.
        const auto sockets = server_.findChildren<QTcpSocket*>();
        for (auto* socket : sockets) {
            QObject::disconnect(socket, nullptr, nullptr, nullptr);
        }
    }

    bool start() { return server_.listen(QHostAddress::LocalHost, 0); }
    quint16 port() const { return server_.serverPort(); }

    void dropConnection() {
        auto front = front_;
        auto back = back_;
        if (front) front->abort();
        if (back) back->abort();
    }

private:
    void acceptConnections() {
        while (auto* front = server_.nextPendingConnection()) {
            auto* back = new QTcpSocket(front);
            front_ = front;
            back_ = back;

            QObject::connect(front, &QTcpSocket::readyRead, front, [front, back] {
                if (back->state() == QAbstractSocket::ConnectedState) {
                    back->write(front->readAll());
                }
            });

            // Данные могли прийти до установки соединения с хостом.
            QObject::connect(back, &QTcpSocket::connected, front, [front, back] {
                back->write(front->readAll());
            });

            QObject::connect(back, &QTcpSocket::readyRead, front, [front, back] {
                front->write(back->readAll());
            });

            QObject::connect(front, &QTcpSocket::disconnected, front, [front, back] {
                back->abort();
                front->deleteLater();
            });

            QObject::connect(back, &QTcpSocket::disconnected, front, [front] {
                front->abort();
            });

            QObject::connect(back, &QTcpSocket::errorOccurred, front,
                             [front](QAbstractSocket::SocketError) { front->abort(); });

            back->connectToHost(QHostAddress::LocalHost, targetPort_);
        }
    }

    quint16 targetPort_;
    QPointer<QTcpSocket> front_;
    QPointer<QTcpSocket> back_;
    QTcpServer server_;
};

} // namespace

// ---------- Создание игры ----------

TEST(HostedGameTest, HostStarts) {
    HostedGame host(kClassic, HostSide::X);
    ASSERT_TRUE(host.start("Test Game", 0));

    EXPECT_GT(host.port(), 0);
    ASSERT_NE(host.controller(), nullptr);
    EXPECT_EQ(host.controller()->board().size(), 3);
}

TEST(HostedGameTest, InvalidGameName) {
    HostedGame host(kClassic);

    EXPECT_FALSE(host.start("", 0));
    EXPECT_FALSE(host.errorString().isEmpty());
    EXPECT_FALSE(host.start("   ", 0));
}

TEST(HostedGameTest, InvalidGameMode) {
    GameMode invalid{"Invalid", -1, 3, false};
    EXPECT_THROW({ HostedGame host(invalid); }, std::invalid_argument);
}

TEST(HostedGameTest, PortAlreadyInUse) {
    HostedGame first(kClassic);
    HostedGame second(kClassic);

    ASSERT_TRUE(first.start("First Game", 0));
    ASSERT_GT(first.port(), 0);

    EXPECT_FALSE(second.start("Second Game", first.port()));
    EXPECT_FALSE(second.errorString().isEmpty());
}

TEST(HostedGameTest, AnnouncementBecomesBusy) {
    Gui gui;
    LanGameCatalog catalog;
    ASSERT_TRUE(catalog.start(0));

    HostedGame host(kClassic, HostSide::X);
    host.setAnnouncementTargets({QHostAddress(QHostAddress::LocalHost)});
    ASSERT_TRUE(host.start("Test Game", 0, catalog.port()));

    ASSERT_TRUE(waitFor([&] {
        const auto games = catalog.games();
        return games.size() == 1 && games[0].open;
    }));

    JoinedGame client;
    client.controller()->setObserver(&gui);
    ASSERT_TRUE(client.connectToHost("127.0.0.1", host.port()));

    ASSERT_TRUE(waitFor([&] { return gui.started == 1; }));

    ASSERT_TRUE(waitFor([&] {
        const auto games = catalog.games();
        return games.size() == 1 && !games[0].open;
    }));
}

// ---------- Подключение к игре ----------

TEST(JoinedGameTest, ClientJoinsByAddress) {
    Gui hostGui;
    Gui clientGui;
    HostedGame host(kClassic, HostSide::X);
    JoinedGame client;

    host.controller()->setObserver(&hostGui);
    client.controller()->setObserver(&clientGui);

    ASSERT_TRUE(host.start("Test Game", 0));
    ASSERT_TRUE(client.connectToHost("127.0.0.1", host.port()));

    ASSERT_TRUE(waitFor([&] {
        return hostGui.started == 1 && clientGui.started == 1;
    }));

    EXPECT_EQ(hostGui.mySymbol, Cell::X);
    EXPECT_EQ(clientGui.mySymbol, Cell::O);
    EXPECT_TRUE(hostGui.errors.empty());
    EXPECT_TRUE(clientGui.errors.empty());
}

TEST(JoinedGameTest, ClientJoinsFoundGame) {
    Gui gui;
    LanGameCatalog catalog;
    ASSERT_TRUE(catalog.start(0));

    HostedGame host(kClassic, HostSide::X);
    host.setAnnouncementTargets({QHostAddress(QHostAddress::LocalHost)});
    ASSERT_TRUE(host.start("Test Game", 0, catalog.port()));

    ASSERT_TRUE(waitFor([&] { return catalog.games().size() == 1; }));
    const FoundGame game = catalog.games().front();

    JoinedGame client;
    client.controller()->setObserver(&gui);
    ASSERT_TRUE(client.connectToGame(game));

    ASSERT_TRUE(waitFor([&] { return gui.started == 1; }));
    EXPECT_EQ(gui.mySymbol, Cell::O);
    EXPECT_TRUE(gui.errors.empty());
}

TEST(JoinedGameTest, InvalidClientAddress) {
    JoinedGame client;

    EXPECT_FALSE(client.connectToHost("", 45454));
    EXPECT_FALSE(client.connectToHost("   ", 45454));
    EXPECT_FALSE(client.connectToHost("127.0.0.1", 0));
}

TEST(JoinedGameTest, BusyGameCannotBeJoined) {
    JoinedGame client;

    FoundGame game;
    game.name = "Busy Game";
    game.address = "127.0.0.1";
    game.port = 45454;
    game.open = false;

    EXPECT_FALSE(client.connectToGame(game));
}

TEST(JoinedGameTest, ClientCanBeDestroyedWhileConnecting) {
    HostedGame host(kClassic);
    ASSERT_TRUE(host.start("Test Game", 0));

    {
        JoinedGame client;
        ASSERT_TRUE(client.connectToHost("127.0.0.1", host.port()));
    }

    // Отложенное подключение не должно обратиться к уничтоженному фасаду.
    spin(100);
    SUCCEED();
}

// ---------- Поиск игр в локальной сети ----------

TEST(LanGameCatalogTest, GameAppearsInCatalog) {
    LanGameCatalog catalog;
    ASSERT_TRUE(catalog.start(0));

    HostedGame host(kClassic);
    host.setAnnouncementTargets({QHostAddress(QHostAddress::LocalHost)});
    ASSERT_TRUE(host.start("Test Game", 0, catalog.port()));

    ASSERT_TRUE(waitFor([&] { return catalog.games().size() == 1; }));

    const auto games = catalog.games();
    EXPECT_EQ(games[0].name, "Test Game");
    EXPECT_EQ(games[0].address, "127.0.0.1");
    EXPECT_EQ(games[0].port, host.port());
    EXPECT_EQ(games[0].boardSize, 3);
    EXPECT_EQ(games[0].winLength, 3);
    EXPECT_FALSE(games[0].misere);
    EXPECT_TRUE(games[0].open);
}

TEST(LanGameCatalogTest, CatalogSearch) {
    LanGameCatalog catalog;
    ASSERT_TRUE(catalog.start(0));

    HostedGame host(kClassic);
    host.setAnnouncementTargets({QHostAddress(QHostAddress::LocalHost)});
    ASSERT_TRUE(host.start("Classic Game", 0, catalog.port()));

    ASSERT_TRUE(waitFor([&] { return catalog.games().size() == 1; }));

    EXPECT_EQ(catalog.findByName("classic").size(), 1u);
    EXPECT_EQ(catalog.findByName("GAME").size(), 1u);
    EXPECT_TRUE(catalog.findByName("Unknown").empty());
}

TEST(LanGameCatalogTest, CatalogStopClearsGames) {
    int changes = 0;
    LanGameCatalog catalog;
    catalog.setOnChanged([&] { ++changes; });
    ASSERT_TRUE(catalog.start(0));

    HostedGame host(kClassic);
    host.setAnnouncementTargets({QHostAddress(QHostAddress::LocalHost)});
    ASSERT_TRUE(host.start("Test Game", 0, catalog.port()));

    ASSERT_TRUE(waitFor([&] { return catalog.games().size() == 1; }));
    EXPECT_GT(changes, 0);

    const int beforeStop = changes;
    catalog.stop();

    EXPECT_TRUE(catalog.games().empty());
    EXPECT_GT(changes, beforeStop);
}

// ---------- Партия между двумя фасадами ----------

TEST(FacadesIntegrationTest, MovesAreSynchronized) {
    Gui hostGui;
    Gui clientGui;
    HostedGame host(kClassic, HostSide::X);
    JoinedGame client;

    auto* hostController = host.controller();
    auto* clientController = client.controller();

    hostController->setObserver(&hostGui);
    clientController->setObserver(&clientGui);

    ASSERT_TRUE(host.start("Test Game", 0));
    ASSERT_TRUE(client.connectToHost("127.0.0.1", host.port()));

    ASSERT_TRUE(waitFor([&] {
        return hostGui.started == 1 && clientGui.started == 1;
    }));

    ASSERT_TRUE(hostController->makeHumanMove({0, 0}));
    ASSERT_TRUE(waitFor([&] {
        return clientController->board().get(0, 0) == Cell::X &&
               clientController->currentPlayer() == Cell::O;
    }));

    ASSERT_TRUE(clientController->makeHumanMove({1, 1}));
    ASSERT_TRUE(waitFor([&] {
        return hostController->board().get(1, 1) == Cell::O &&
               clientController->board().get(1, 1) == Cell::O &&
               clientController->currentPlayer() == Cell::X;
    }));

    EXPECT_EQ(hostController->board().cells(), clientController->board().cells());
    EXPECT_EQ(hostController->currentPlayer(), clientController->currentPlayer());
}

// ---------- Возвращение в партию ----------

TEST(FacadesIntegrationTest, ClientReconnectsAfterConnectionLoss) {
    Gui hostGui;
    Gui clientGui;

    HostedGame host(kClassic, HostSide::X);
    host.controller()->setObserver(&hostGui);
    ASSERT_TRUE(host.start("Test Game", 0));

    TcpProxy proxy(host.port());
    ASSERT_TRUE(proxy.start());

    NetTiming timing;
    timing.retryDelayMs = 100;
    timing.connectTimeoutMs = 1000;

    JoinedGame client(timing);
    client.controller()->setObserver(&clientGui);
    ASSERT_TRUE(client.connectToHost("127.0.0.1", proxy.port()));

    ASSERT_TRUE(waitFor([&] {
        return hostGui.started == 1 && clientGui.started == 1;
    }));

    ASSERT_TRUE(host.controller()->makeHumanMove({0, 0}));
    ASSERT_TRUE(waitFor([&] {
        return client.controller()->board().get(0, 0) == Cell::X &&
               client.controller()->currentPlayer() == Cell::O;
    }));

    const int beforeSync = clientGui.boardChanges;
    proxy.dropConnection();

    ASSERT_TRUE(waitFor([&] { return clientGui.disconnected == 1; }));

    // Ждём не только welcome, но и синхронизацию состояния партии.
    ASSERT_TRUE(waitFor([&] {
        return clientGui.reconnected == 1 && clientGui.boardChanges > beforeSync;
    }, 5000));

    EXPECT_EQ(client.controller()->board().get(0, 0), Cell::X);
    EXPECT_EQ(clientGui.started, 1);

    ASSERT_TRUE(client.controller()->makeHumanMove({1, 1}));

    ASSERT_TRUE(waitFor([&] {
        return host.controller()->board().get(1, 1) == Cell::O &&
               client.controller()->board().get(1, 1) == Cell::O;
    }));

    EXPECT_EQ(host.controller()->board().cells(), client.controller()->board().cells());
    EXPECT_EQ(clientGui.aborted, 0);
    EXPECT_EQ(hostGui.aborted, 0);
}

TEST(FacadesIntegrationTest, ClientReconnectsSeveralTimes) {
    Gui hostGui;
    Gui clientGui;

    HostedGame host(kClassic, HostSide::X);
    host.controller()->setObserver(&hostGui);
    ASSERT_TRUE(host.start("Test Game", 0));

    TcpProxy proxy(host.port());
    ASSERT_TRUE(proxy.start());

    NetTiming timing;
    timing.retryDelayMs = 100;
    timing.connectTimeoutMs = 1000;

    JoinedGame client(timing);
    client.controller()->setObserver(&clientGui);
    ASSERT_TRUE(client.connectToHost("127.0.0.1", proxy.port()));

    ASSERT_TRUE(waitFor([&] {
        return hostGui.started == 1 && clientGui.started == 1;
    }));

    // Делаем ход, чтобы после обрывов проверять сохранение состояния.
    ASSERT_TRUE(host.controller()->makeHumanMove({0, 0}));
    ASSERT_TRUE(waitFor([&] {
        return client.controller()->board().get(0, 0) == Cell::X &&
               client.controller()->currentPlayer() == Cell::O;
    }));

    const auto savedBoard = host.controller()->board().cells();
    const Cell savedTurn = host.controller()->currentPlayer();

    // Три последовательных обрыва в рамках одной партии.
    for (int i = 1; i <= 3; ++i) {
        SCOPED_TRACE(i);

        const int beforeSync = clientGui.boardChanges;
        proxy.dropConnection();

        ASSERT_TRUE(waitFor([&] { return clientGui.disconnected == i; }));

        ASSERT_TRUE(waitFor([&] {
            return clientGui.reconnected == i && clientGui.boardChanges > beforeSync;
        }, 5000));

        EXPECT_EQ(host.controller()->board().cells(), savedBoard);
        EXPECT_EQ(client.controller()->board().cells(), savedBoard);

        EXPECT_EQ(host.controller()->currentPlayer(), savedTurn);
        EXPECT_EQ(client.controller()->currentPlayer(), savedTurn);

        EXPECT_EQ(hostGui.started, 1);
        EXPECT_EQ(clientGui.started, 1);
        EXPECT_EQ(hostGui.aborted, 0);
        EXPECT_EQ(clientGui.aborted, 0);

        spin(50);                       // даём фасадам удалить старые соединения
    }

    // После всех обрывов партия должна оставаться рабочей.
    ASSERT_TRUE(client.controller()->makeHumanMove({1, 1}));
    ASSERT_TRUE(waitFor([&] {
        return host.controller()->board().get(1, 1) == Cell::O &&
               client.controller()->board().get(1, 1) == Cell::O;
    }));

    EXPECT_EQ(host.controller()->board().cells(), client.controller()->board().cells());
    EXPECT_EQ(host.controller()->currentPlayer(), client.controller()->currentPlayer());
    EXPECT_EQ(clientGui.disconnected, 3);
    EXPECT_EQ(clientGui.reconnected, 3);
    EXPECT_EQ(clientGui.aborted, 0);
    EXPECT_EQ(hostGui.aborted, 0);
    EXPECT_TRUE(clientGui.errors.empty());
    EXPECT_TRUE(hostGui.errors.empty());
}

// Для QCoreApplication нужен свой main.
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
