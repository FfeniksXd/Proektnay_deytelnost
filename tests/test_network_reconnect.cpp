// Клиент с таймерами: ping, возвращение в партию после потери связи, таймаут подключения.
// Настоящие хост и клиент, общие часы (FakeScheduler), новые «провода» на каждую попытку.
#include <gtest/gtest.h>
#include "FakeConnection.h"
#include "FakeScheduler.h"
#include "NetworkClient.h"
#include "NetworkHost.h"
#include <memory>
#include <string>
#include <vector>

using namespace proto;

namespace {

const GameMode kClassic{"Classic", 3, 3, false};

struct Gui : IGameObserver {
    int disconnected = 0;
    int lastSeconds = -1;
    int reconnected = 0;
    int aborted = 0;
    std::string abortReason;
    std::vector<std::string> errors;
    void onBoardChanged(const Board&) override {}
    void onTurnChanged(Cell) override {}
    void onGameOver(std::optional<Cell>) override {}
    void onOpponentDisconnected(int s) override { ++disconnected; lastSeconds = s; }
    void onOpponentReconnected() override { ++reconnected; }
    void onGameAborted(const std::string& reason) override { ++aborted; abortReason = reason; }
    void onError(const std::string& code, const std::string&) override { errors.push_back(code); }
};

// Хост, которого изображаем вручную (для проверки того, что отправляет клиент)
class Peer {
public:
    explicit Peer(IConnection& c) : conn_(c) {
        conn_.setOnLine([this](const std::string& line) {
            DecodeResult r = decode(line);
            if (r.message) inbox.push_back(*r.message);
        });
    }
    void send(const Message& m) { conn_.send(encode(m)); }
    template <class T> int count() const {
        int n = 0;
        for (const Message& m : inbox) if (std::holds_alternative<T>(m)) ++n;
        return n;
    }
    std::vector<Message> inbox;

private:
    IConnection& conn_;
};

HostOptions hostOptions(FakeScheduler& clock) {
    HostOptions o;
    o.side = HostSide::X;
    o.makeToken = [] { return std::string("T1"); };
    o.scheduler = &clock;
    return o;
}

int filled(const Board& b) {
    int n = 0;
    for (int r = 0; r < b.size(); ++r)
        for (int c = 0; c < b.size(); ++c)
            if (!b.isEmpty(r, c)) ++n;
    return n;
}

// Хост за X и клиент за O, оба с таймерами; клиент умеет возвращаться через фабрику.
// Каждое новое соединение это новый «провод». Порядок объявления важен: провода
// объявлены ДО хостов и клиента, потому что должны жить дольше них.
struct Rig {
    FakeScheduler clock;
    std::vector<std::unique_ptr<FakeLink>> links;
    Gui hostGui, clientGui, otherGui;
    NetworkHost host;
    NetworkHost otherHost;          // «чужой» хост без этой партии (для проверки отказа)
    NetworkClient client;

    bool hostReachable = true;      // false: попытки подключиться не удаются (как «хост выключен»)
    bool useOtherHost = false;      // true: фабрика соединяет с чужим хостом
    int attempts = 0;               // сколько раз клиент просил новое соединение

    explicit Rig(bool withFactory = true)
        : host(kClassic, hostOptions(clock)),
          otherHost(kClassic, hostOptions(clock)),
          client(&clock) {
        host.setObserver(&hostGui);
        otherHost.setObserver(&otherGui);
        client.setObserver(&clientGui);
        if (withFactory) client.setConnectionFactory([this] { return newConnection(); });

        FakeLink& first = addLink();
        host.acceptConnection(first.a());
        client.connect(first.b());
        pumpAll();
    }

    FakeLink& addLink() {
        links.push_back(std::make_unique<FakeLink>());
        return *links.back();
    }

    IConnection* newConnection() {
        ++attempts;
        FakeLink& l = addLink();
        if (useOtherHost) otherHost.acceptConnection(l.a());
        else if (hostReachable) host.acceptConnection(l.a());
        else l.cut();               // подключиться не удалось
        return &l.b();
    }

    void pumpAll() {
        for (int round = 0; round < 200; ++round) {
            bool any = false;
            for (std::size_t i = 0; i < links.size(); ++i) {   // links может расти прямо во время доставки
                FakeLink* l = links[i].get();
                if (l->hasPending()) { l->deliverAll(); any = true; }
            }
            if (!any) return;
        }
    }

    void runFor(int totalMs, int stepMs = 1000) {
        for (int t = 0; t < totalMs; t += stepMs) {
            clock.advance(stepMs);
            pumpAll();
        }
    }

    void cutLatest() {
        links.back()->cut();
        pumpAll();
    }

    // X(1,1) хоста и O(0,0) клиента
    void playTwoMoves() {
        host.makeHumanMove({1, 1});
        pumpAll();
        client.makeHumanMove({0, 0});
        pumpAll();
    }
};

} // namespace

// ---------- ping и таймаут подключения ----------

TEST(ReconnectTest, BothSidesPingAndKeepAGameAliveForMinutes) {
    Rig r;
    r.runFor(120000);
    EXPECT_EQ(r.client.state(), NetworkClient::State::Playing);
    EXPECT_EQ(r.host.state(), NetworkHost::State::Playing);
    EXPECT_EQ(r.clientGui.disconnected, 0);
    EXPECT_EQ(r.hostGui.disconnected, 0);
    EXPECT_EQ(r.attempts, 0);                       // возвращаться не приходилось
}

TEST(ReconnectTest, ClientSendsPings) {
    FakeScheduler clock;
    FakeLink link;
    Gui gui;
    NetworkClient client(&clock);
    client.setObserver(&gui);
    Peer peer(link.a());
    client.connect(link.b());
    Welcome w;
    w.mode = kClassic;
    w.yourSymbol = Cell::O;
    w.resumeToken = "T";
    peer.send(w);
    link.deliverAll();

    clock.advance(5000);
    link.deliverAll();
    EXPECT_EQ(peer.count<Ping>(), 1);
}

TEST(ReconnectTest, FirstConnectionTimesOutIfHostNeverAnswers) {
    FakeScheduler clock;
    FakeLink link;
    Gui gui;
    NetworkClient client(&clock);
    client.setObserver(&gui);
    client.connect(link.b());                       // на другом конце никого нет

    clock.advance(9999);
    EXPECT_EQ(client.state(), NetworkClient::State::Connecting);
    clock.advance(1);
    EXPECT_EQ(client.state(), NetworkClient::State::Finished);
    ASSERT_EQ(gui.errors.size(), 1u);
    EXPECT_EQ(gui.errors[0], "connection_failed");
    EXPECT_EQ(gui.aborted, 0);                      // партия и не начиналась
}

// ---------- возвращение ----------

TEST(ReconnectTest, TwentySecondOutageIsSurvived) {
    Rig r;
    r.playTwoMoves();
    ASSERT_EQ(filled(r.host.board()), 2);

    r.hostReachable = false;                        // хост «пропал»: попытки не удаются
    r.cutLatest();
    EXPECT_EQ(r.client.state(), NetworkClient::State::Reconnecting);
    EXPECT_EQ(r.host.state(), NetworkHost::State::Paused);
    EXPECT_EQ(r.clientGui.disconnected, 1);
    EXPECT_EQ(r.clientGui.lastSeconds, 60);

    r.runFor(20000);
    EXPECT_GE(r.attempts, 15);                      // примерно раз в секунду
    EXPECT_EQ(r.client.state(), NetworkClient::State::Reconnecting);
    EXPECT_EQ(r.clientGui.aborted, 0);

    r.hostReachable = true;                         // хост «вернулся»
    r.runFor(3000);

    EXPECT_EQ(r.client.state(), NetworkClient::State::Playing);
    EXPECT_EQ(r.host.state(), NetworkHost::State::Playing);
    EXPECT_EQ(r.clientGui.reconnected, 1);
    EXPECT_EQ(r.hostGui.reconnected, 1);
    EXPECT_EQ(filled(r.client.board()), 2);         // партия на месте

    EXPECT_TRUE(r.host.makeHumanMove({2, 2}));      // и игра идёт дальше
    r.pumpAll();
    EXPECT_FALSE(r.client.board().isEmpty(2, 2));
}

TEST(ReconnectTest, ImmediateReturnWhenHostIsStillThere) {
    Rig r;
    r.playTwoMoves();
    r.cutLatest();                                  // обрыв, но хост на месте

    EXPECT_EQ(r.client.state(), NetworkClient::State::Playing);   // вернулся сразу, без ожидания
    EXPECT_EQ(r.host.state(), NetworkHost::State::Playing);
    EXPECT_EQ(r.attempts, 1);
    EXPECT_EQ(r.clientGui.disconnected, 1);
    EXPECT_EQ(r.clientGui.reconnected, 1);
    EXPECT_EQ(filled(r.client.board()), 2);
}

TEST(ReconnectTest, LongOutageAbortsBothSides) {
    Rig r;
    r.playTwoMoves();
    r.hostReachable = false;
    r.cutLatest();

    r.runFor(61000);

    EXPECT_EQ(r.client.state(), NetworkClient::State::Finished);
    EXPECT_EQ(r.clientGui.aborted, 1);
    EXPECT_EQ(r.host.state(), NetworkHost::State::Finished);
    EXPECT_EQ(r.hostGui.aborted, 1);

    const int attemptsAtEnd = r.attempts;
    r.runFor(5000);
    EXPECT_EQ(r.attempts, attemptsAtEnd);           // после отказа попытки прекращены
}

TEST(ReconnectTest, SilentDeathIsDetectedByPingAndRepaired) {
    Rig r;
    r.playTwoMoves();
    r.links.back()->setSilentDrop(true);            // «выдернули кабель»: никто ничего не узнал

    r.runFor(30000);

    EXPECT_EQ(r.client.state(), NetworkClient::State::Playing);
    EXPECT_EQ(r.host.state(), NetworkHost::State::Playing);
    EXPECT_EQ(r.clientGui.aborted, 0);
    EXPECT_EQ(r.hostGui.aborted, 0);
    EXPECT_EQ(r.clientGui.disconnected, 1);         // клиент заметил и вернулся
    EXPECT_EQ(r.clientGui.reconnected, 1);
    EXPECT_GE(r.attempts, 1);

    EXPECT_TRUE(r.host.makeHumanMove({2, 2}));
    r.pumpAll();
    EXPECT_FALSE(r.client.board().isEmpty(2, 2));   // сообщения снова ходят
}

TEST(ReconnectTest, MoveLostInTransitCanBeRepeatedAfterReturn) {
    Rig r;
    r.host.makeHumanMove({1, 1});
    r.pumpAll();                                    // теперь ход клиента
    r.links.back()->setSilentDrop(true);

    EXPECT_TRUE(r.client.makeHumanMove({0, 0}));    // ход «потерялся» по дороге
    r.pumpAll();
    EXPECT_TRUE(r.host.board().isEmpty(0, 0));
    EXPECT_FALSE(r.client.makeHumanMove({2, 2}));   // подтверждения нет, ждём

    r.runFor(30000);
    EXPECT_EQ(r.client.state(), NetworkClient::State::Playing);
    EXPECT_TRUE(r.client.board().isEmpty(0, 0));    // после sync потерянного хода нет нигде
    EXPECT_TRUE(r.client.makeHumanMove({0, 0}));    // и его можно повторить
    r.pumpAll();
    EXPECT_FALSE(r.host.board().isEmpty(0, 0));
}

// ---------- когда возвращаться бессмысленно ----------

TEST(ReconnectTest, RefusalFromHostStopsTheAttempts) {
    Rig r;
    r.playTwoMoves();
    r.useOtherHost = true;                          // на этом адресе уже другой хост без нашей партии
    r.cutLatest();
    r.runFor(3000);

    EXPECT_EQ(r.client.state(), NetworkClient::State::Finished);
    ASSERT_EQ(r.clientGui.errors.size(), 1u);
    EXPECT_EQ(r.clientGui.errors[0], "unknown_session");
    EXPECT_EQ(r.clientGui.aborted, 1);
    EXPECT_EQ(r.attempts, 1);                       // повторных попыток нет
}

TEST(ReconnectTest, WithoutFactoryLossAbortsTheGame) {
    Rig r(false);
    r.playTwoMoves();
    r.cutLatest();

    EXPECT_EQ(r.client.state(), NetworkClient::State::Finished);
    EXPECT_EQ(r.clientGui.aborted, 1);
    EXPECT_EQ(r.host.state(), NetworkHost::State::Paused);   // хост ждёт, но клиент вернуться не умеет
}

TEST(ReconnectTest, DisconnectDuringReturnStopsEverything) {
    Rig r;
    r.hostReachable = false;
    r.cutLatest();
    r.runFor(3000);
    ASSERT_EQ(r.client.state(), NetworkClient::State::Reconnecting);

    const int before = r.attempts;
    r.client.disconnect();
    r.runFor(10000);

    EXPECT_EQ(r.attempts, before);                  // попыток больше нет
    EXPECT_EQ(r.client.state(), NetworkClient::State::Finished);
    EXPECT_EQ(r.clientGui.aborted, 0);              // игрок вышел сам: это не «прервана»
}