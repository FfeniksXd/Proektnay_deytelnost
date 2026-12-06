// Хост с таймерами: ping, пауза на потерю связи, возвращение по токену, таймаут hello.
// Время изображает FakeScheduler: «60 секунд» здесь занимают микросекунды.
#include <gtest/gtest.h>
#include "FakeConnection.h"
#include "FakeScheduler.h"
#include "NetworkHost.h"
#include <initializer_list>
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
    int undoRequested = 0;
    void onBoardChanged(const Board&) override {}
    void onTurnChanged(Cell) override {}
    void onGameOver(std::optional<Cell>) override {}
    void onOpponentDisconnected(int s) override { ++disconnected; lastSeconds = s; }
    void onOpponentReconnected() override { ++reconnected; }
    void onGameAborted(const std::string&) override { ++aborted; }
    void onUndoRequested() override { ++undoRequested; }
};

// Клиент на другом конце провода; autoPong = отвечает на ping, как настоящий клиент
class Peer {
public:
    Peer(IConnection& c, bool autoPong) : conn_(c), autoPong_(autoPong) {
        conn_.setOnLine([this](const std::string& line) {
            DecodeResult r = decode(line);
            if (!r.message) return;
            inbox.push_back(*r.message);
            if (autoPong_ && std::holds_alternative<Ping>(*r.message)) send(Pong{});
        });
        conn_.setOnClosed([this] { closed = true; });
    }
    void send(const Message& m) { conn_.send(encode(m)); }
    template <class T> const T* last() const {
        for (auto it = inbox.rbegin(); it != inbox.rend(); ++it)
            if (const T* p = std::get_if<T>(&*it)) return p;
        return nullptr;
    }
    template <class T> int count() const {
        int n = 0;
        for (const Message& m : inbox) if (std::holds_alternative<T>(m)) ++n;
        return n;
    }
    std::vector<Message> inbox;
    bool closed = false;

private:
    IConnection& conn_;
    bool autoPong_;
};

void pump(std::initializer_list<FakeLink*> links) {
    for (int round = 0; round < 100; ++round) {
        bool any = false;
        for (FakeLink* l : links) {
            if (l->hasPending()) { l->deliverAll(); any = true; }
        }
        if (!any) return;
    }
}

// Пустить время вперёд шагами по 5 секунд, доставляя сообщения после каждого шага
void runFor(FakeScheduler& clock, std::initializer_list<FakeLink*> links, int totalMs) {
    for (int t = 0; t < totalMs; t += 5000) {
        clock.advance(5000);
        pump(links);
    }
}

HostOptions options(FakeScheduler& clock) {
    HostOptions o;
    o.side = HostSide::X;
    o.makeToken = [] { return std::string("T1"); };
    o.scheduler = &clock;
    return o;
}

// Хост за X с подключённым клиентом (партия идёт)
struct Rig {
    FakeScheduler clock;
    FakeLink link;
    FakeLink link2;   // для клиента, который вернётся; объявлено ДО хоста: должно жить дольше него
    Gui gui;
    NetworkHost host;
    Peer peer;

    explicit Rig(bool autoPong = false)
        : host(kClassic, options(clock)), peer(link.b(), autoPong) {
        host.setObserver(&gui);
        host.acceptConnection(link.a());
        peer.send(Hello{});
        pump({&link});
    }
};

// Клиент возвращается по токену новым соединением
struct Returner {
    FakeLink& link;
    Peer peer;
    Returner(NetworkHost& host, FakeLink& l, const std::string& token) : link(l), peer(l.b(), true) {
        host.acceptConnection(l.a());
        Hello hello;
        hello.resumeToken = token;
        peer.send(hello);
    }
};

} // namespace

// ---------- ping ----------

TEST(HostPauseTest, HostPingsTheClientEveryInterval) {
    Rig r;
    r.clock.advance(5000);
    pump({&r.link});
    EXPECT_EQ(r.peer.count<Ping>(), 1);
}

TEST(HostPauseTest, ClientAnsweringPingsKeepsTheGameAlive) {
    Rig r(true);
    runFor(r.clock, {&r.link}, 60000);
    EXPECT_EQ(r.host.state(), NetworkHost::State::Playing);
    EXPECT_EQ(r.gui.disconnected, 0);
    EXPECT_EQ(r.peer.count<Ping>(), 12);
}

// ---------- пауза ----------

TEST(HostPauseTest, SilenceStartsPause) {
    Rig r(false);                                   // клиент молчит
    runFor(r.clock, {&r.link}, 15000);

    EXPECT_EQ(r.host.state(), NetworkHost::State::Paused);
    EXPECT_EQ(r.gui.disconnected, 1);
    EXPECT_EQ(r.gui.lastSeconds, 60);
    EXPECT_EQ(r.gui.aborted, 0);                    // партия не прервана
    EXPECT_EQ(r.peer.count<Ping>(), 2);
    EXPECT_TRUE(r.peer.closed);
    EXPECT_FALSE(r.host.makeHumanMove({1, 1}));     // на паузе ходить нельзя
}

TEST(HostPauseTest, ClosedConnectionPausesImmediately) {
    Rig r;
    r.link.cut();
    pump({&r.link});
    EXPECT_EQ(r.host.state(), NetworkHost::State::Paused);
    EXPECT_EQ(r.gui.disconnected, 1);
    EXPECT_EQ(r.gui.aborted, 0);
}

TEST(HostPauseTest, PauseExpiresIntoAbort) {
    Rig r;
    r.link.cut();
    pump({&r.link});

    r.clock.advance(59999);
    EXPECT_EQ(r.host.state(), NetworkHost::State::Paused);
    r.clock.advance(1);
    EXPECT_EQ(r.host.state(), NetworkHost::State::Finished);
    EXPECT_EQ(r.gui.aborted, 1);
}

TEST(HostPauseTest, ByeStillAbortsWithoutPause) {
    Rig r;
    r.peer.send(Bye{});
    pump({&r.link});
    EXPECT_EQ(r.host.state(), NetworkHost::State::Finished);
    EXPECT_EQ(r.gui.aborted, 1);
    EXPECT_EQ(r.gui.disconnected, 0);
}

// ---------- возвращение ----------

TEST(HostPauseTest, ReturnWithTokenResumesPausedGame) {
    Rig r;
    r.link.cut();
    pump({&r.link});
    ASSERT_EQ(r.host.state(), NetworkHost::State::Paused);

    Returner back(r.host, r.link2, "T1");
    pump({&r.link, &back.link});

    ASSERT_GE(back.peer.inbox.size(), 2u);
    EXPECT_TRUE(std::holds_alternative<Welcome>(back.peer.inbox[0]));
    EXPECT_TRUE(std::holds_alternative<Sync>(back.peer.inbox[1]));
    EXPECT_EQ(r.host.state(), NetworkHost::State::Playing);
    EXPECT_EQ(r.gui.reconnected, 1);

    // Таймер паузы отменён, а новое соединение отвечает на ping: партия живёт сколько угодно
    runFor(r.clock, {&r.link, &back.link}, 120000);
    EXPECT_EQ(r.host.state(), NetworkHost::State::Playing);
    EXPECT_EQ(r.gui.aborted, 0);

    EXPECT_TRUE(r.host.makeHumanMove({1, 1}));      // и ходить снова можно
    pump({&r.link, &back.link});
    EXPECT_NE(back.peer.last<MoveApplied>(), nullptr);
}

TEST(HostPauseTest, WrongTokenDuringPauseIsRefused) {
    Rig r;
    r.link.cut();
    pump({&r.link});

    Returner stranger(r.host, r.link2, "WRONG");
    pump({&r.link, &stranger.link});

    ASSERT_NE(stranger.peer.last<Error>(), nullptr);
    EXPECT_EQ(stranger.peer.last<Error>()->code, "game_in_progress");
    EXPECT_EQ(r.host.state(), NetworkHost::State::Paused);
}

TEST(HostPauseTest, SessionSurvivesThePause) {
    Rig r;
    r.host.makeHumanMove({1, 1});
    pump({&r.link});
    r.link.cut();
    pump({&r.link});

    EXPECT_FALSE(r.host.board().isEmpty(1, 1));     // доска на месте
    EXPECT_FALSE(r.host.makeHumanMove({0, 0}));

    Returner back(r.host, r.link2, "T1");
    pump({&r.link, &back.link});
    const Sync* sync = back.peer.last<Sync>();
    ASSERT_NE(sync, nullptr);
    EXPECT_EQ(sync->board[4], Cell::X);             // клиент получит полное состояние
    EXPECT_EQ(sync->moveCount, 1);
}

TEST(HostPauseTest, PendingRequestIsForgottenOnPause) {
    Rig r;
    r.host.makeHumanMove({1, 1});
    pump({&r.link});
    r.peer.send(Move{{0, 0}});
    pump({&r.link});
    r.peer.send(UndoRequest{2});
    pump({&r.link});
    ASSERT_EQ(r.gui.undoRequested, 1);

    r.link.cut();
    pump({&r.link});
    Returner back(r.host, r.link2, "T1");
    pump({&r.link, &back.link});

    r.host.respondToUndo(true);                     // запрос ушёл вместе со старым соединением
    pump({&r.link, &back.link});
    EXPECT_FALSE(r.host.board().isEmpty(0, 0));     // откат не выполнен
}

TEST(HostPauseTest, ReplacingAnUnnoticedDeadConnectionCausesNoPause) {
    Rig r;
    Returner back(r.host, r.link2, "T1");                    // клиент вернулся, хост обрыва ещё не заметил
    pump({&r.link, &back.link});

    EXPECT_EQ(r.host.state(), NetworkHost::State::Playing);
    EXPECT_EQ(r.gui.reconnected, 0);                // паузы не было, значит и «вернулся» не нужно
    runFor(r.clock, {&r.link, &back.link}, 60000);
    EXPECT_EQ(r.host.state(), NetworkHost::State::Playing);
    EXPECT_EQ(r.gui.disconnected, 0);
}

// ---------- таймаут hello ----------

TEST(HostPauseTest, SilentNewConnectionIsClosedAfterHelloTimeout) {
    FakeScheduler clock;
    FakeLink link;
    NetworkHost host(kClassic, options(clock));
    Peer peer(link.b(), false);
    host.acceptConnection(link.a());                // подключился и молчит

    clock.advance(5000);
    pump({&link});

    ASSERT_NE(peer.last<Error>(), nullptr);
    EXPECT_EQ(peer.last<Error>()->code, "hello_timeout");
    EXPECT_TRUE(peer.closed);
    EXPECT_EQ(host.state(), NetworkHost::State::WaitingForClient);   // хост свободен для других
}

TEST(HostPauseTest, HelloInTimeCancelsTheTimer) {
    FakeScheduler clock;
    FakeLink link;
    NetworkHost host(kClassic, options(clock));
    Peer peer(link.b(), true);
    host.acceptConnection(link.a());
    peer.send(Hello{});
    pump({&link});

    runFor(clock, {&link}, 10000);                  // таймер hello уже должен был бы сработать
    EXPECT_FALSE(peer.closed);
    EXPECT_EQ(host.state(), NetworkHost::State::Playing);
}