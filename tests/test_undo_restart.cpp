// Отмена хода и перезапуск партии по сети: настоящие хост и клиент через FakeLink
// (плюс несколько тестов, где хост изображаем вручную).
#include <gtest/gtest.h>
#include "FakeConnection.h"
#include "NetworkClient.h"
#include "NetworkHost.h"
#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

using namespace proto;

namespace {

const GameMode kClassic{"Classic", 3, 3, false};

// Окно: считает события
struct Gui : IGameObserver {
    int undoRequested = 0, undoDeclined = 0, restartRequested = 0, restartDeclined = 0;
    int startedCount = 0;
    std::optional<Cell> started;
    std::vector<std::string> errors;

    void onBoardChanged(const Board&) override {}
    void onTurnChanged(Cell) override {}
    void onGameOver(std::optional<Cell>) override {}
    void onGameStarted(Cell c) override { started = c; ++startedCount; }
    void onUndoRequested() override { ++undoRequested; }
    void onUndoDeclined() override { ++undoDeclined; }
    void onRestartRequested() override { ++restartRequested; }
    void onRestartDeclined() override { ++restartDeclined; }
    void onError(const std::string& code, const std::string&) override { errors.push_back(code); }
};

class Peer {
public:
    explicit Peer(IConnection& c) : conn_(c) {
        conn_.setOnLine([this](const std::string& line) {
            DecodeResult r = decode(line);
            if (r.message) inbox.push_back(*r.message);
        });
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

private:
    IConnection& conn_;
};

void pump(FakeLink& link) {
    for (int round = 0; round < 100 && link.hasPending(); ++round) link.deliverAll();
}

int filled(const Board& b) {
    int n = 0;
    for (int r = 0; r < b.size(); ++r)
        for (int c = 0; c < b.size(); ++c)
            if (!b.isEmpty(r, c)) ++n;
    return n;
}

// Хост за X, клиент за O, обе стороны подключены; сыграны два хода: X(1,1), O(0,0)
struct Game {
    FakeLink link;
    NetworkHost host;
    NetworkClient client;
    Gui hostGui, clientGui;

    explicit Game(bool playTwoMoves = true) : host(kClassic, options()) {
        host.setObserver(&hostGui);
        client.setObserver(&clientGui);
        host.acceptConnection(link.a());
        client.connect(link.b());
        pump(link);
        if (playTwoMoves) {
            host.makeHumanMove({1, 1});
            pump(link);
            client.makeHumanMove({0, 0});
            pump(link);
        }
    }
    static HostOptions options() {
        HostOptions o;
        o.side = HostSide::X;
        o.makeToken = [] { return std::string("T1"); };
        return o;
    }
};

} // namespace

// ================= Отмена хода =================

TEST(UndoTest, ClientUndoAcceptedByHost) {
    Game g;
    ASSERT_EQ(filled(g.host.board()), 2);

    g.client.requestUndo();
    pump(g.link);
    EXPECT_EQ(g.hostGui.undoRequested, 1);          // хост спрашивает своё окно
    EXPECT_EQ(filled(g.host.board()), 2);           // пока ничего не откатилось

    g.host.respondToUndo(true);
    pump(g.link);

    EXPECT_TRUE(g.host.board().isEmpty(0, 0));
    EXPECT_TRUE(g.client.board().isEmpty(0, 0));
    EXPECT_FALSE(g.client.board().isEmpty(1, 1));   // ход хоста на месте
    EXPECT_EQ(g.host.currentPlayer(), Cell::O);
    EXPECT_EQ(g.client.currentPlayer(), Cell::O);
    EXPECT_TRUE(g.client.makeHumanMove({2, 2}));    // клиент снова может ходить
    pump(g.link);
    EXPECT_FALSE(g.host.board().isEmpty(2, 2));
}

TEST(UndoTest, ClientUndoDeclinedByHost) {
    Game g;
    g.client.requestUndo();
    pump(g.link);

    g.host.respondToUndo(false);
    pump(g.link);

    EXPECT_EQ(g.clientGui.undoDeclined, 1);
    EXPECT_FALSE(g.host.board().isEmpty(0, 0));     // ничего не изменилось
    EXPECT_FALSE(g.client.board().isEmpty(0, 0));
    EXPECT_TRUE(g.host.makeHumanMove({2, 2}));      // игра продолжается
}

TEST(UndoTest, StaleClientRequestIsDeclinedByHostWithoutAskingTheWindow) {
    Game g;
    g.client.requestUndo();                         // запрос ещё в пути...
    EXPECT_TRUE(g.host.makeHumanMove({2, 2}));      // ...а хост уже успел сходить
    pump(g.link);

    EXPECT_EQ(g.hostGui.undoRequested, 0);          // хост окну даже не показал
    EXPECT_EQ(g.clientGui.undoDeclined, 1);
    EXPECT_FALSE(g.client.board().isEmpty(2, 2));   // ход хоста клиент получил
    EXPECT_FALSE(g.client.board().isEmpty(0, 0));   // а его собственный ход остался
}

TEST(UndoTest, HostUndoAcceptedByClient) {
    Game g(false);
    g.host.makeHumanMove({1, 1});
    pump(g.link);                                   // последним ходил хост, очередь клиента

    g.host.requestUndo();
    pump(g.link);
    EXPECT_EQ(g.clientGui.undoRequested, 1);

    g.client.respondToUndo(true);
    pump(g.link);

    EXPECT_TRUE(g.host.board().isEmpty(1, 1));
    EXPECT_TRUE(g.client.board().isEmpty(1, 1));
    EXPECT_EQ(g.host.currentPlayer(), Cell::X);
    EXPECT_EQ(g.client.currentPlayer(), Cell::X);
    EXPECT_TRUE(g.host.makeHumanMove({0, 0}));      // хост снова может ходить
}

TEST(UndoTest, HostUndoDeclinedByClient) {
    Game g(false);
    g.host.makeHumanMove({1, 1});
    pump(g.link);
    g.host.requestUndo();
    pump(g.link);

    g.client.respondToUndo(false);
    pump(g.link);

    EXPECT_EQ(g.hostGui.undoDeclined, 1);
    EXPECT_FALSE(g.host.board().isEmpty(1, 1));
    EXPECT_TRUE(g.client.makeHumanMove({0, 0}));    // клиент снова может ходить
}

TEST(UndoTest, MovesAreBlockedWhileRequestWaits) {
    Game g;
    g.client.requestUndo();
    pump(g.link);

    EXPECT_FALSE(g.host.makeHumanMove({2, 2}));     // окну хоста ходить нельзя, пока не ответил
    g.host.respondToUndo(false);
    EXPECT_TRUE(g.host.makeHumanMove({2, 2}));      // ответил: можно
}

TEST(UndoTest, ClientCannotMoveWhileHostRequestWaits) {
    Game g(false);
    g.host.makeHumanMove({1, 1});
    pump(g.link);
    g.host.requestUndo();
    pump(g.link);                                   // клиенту пришёл запрос, окно ещё не ответило

    EXPECT_FALSE(g.client.makeHumanMove({0, 0}));
    g.client.respondToUndo(false);
    EXPECT_TRUE(g.client.makeHumanMove({0, 0}));
}

TEST(UndoTest, CannotUndoTheOpponentsMoveOrAnEmptyBoard) {
    Game g(false);
    g.client.requestUndo();                         // ходов ещё нет
    g.host.requestUndo();
    pump(g.link);
    EXPECT_EQ(g.hostGui.undoRequested + g.clientGui.undoRequested, 0);

    g.host.makeHumanMove({1, 1});
    pump(g.link);
    g.client.requestUndo();                         // последним ходил хост: клиенту нельзя
    pump(g.link);
    EXPECT_EQ(g.hostGui.undoRequested, 0);
    EXPECT_FALSE(g.host.board().isEmpty(1, 1));
}

TEST(UndoTest, SecondRequestWhileOneIsPendingIsIgnored) {
    Game g;
    g.client.requestUndo();
    g.client.requestUndo();                         // повторный запрос не уходит
    pump(g.link);
    EXPECT_EQ(g.hostGui.undoRequested, 1);
}

TEST(UndoTest, ClientAutoDeclinesStaleRequestFromHost) {
    FakeLink link;
    NetworkClient client;
    Gui gui;
    client.setObserver(&gui);
    Peer peer(link.a());
    client.connect(link.b());
    Welcome w;
    w.mode = kClassic;
    w.yourSymbol = Cell::O;
    w.resumeToken = "T";
    peer.send(w);
    peer.send(MoveApplied{1, Cell::X, {1, 1}});
    pump(link);

    peer.send(UndoRequest{5});                      // такого хода нет
    pump(link);
    EXPECT_EQ(gui.undoRequested, 0);                // окну клиент не беспокоит
    ASSERT_NE(peer.last<UndoResponse>(), nullptr);
    EXPECT_FALSE(peer.last<UndoResponse>()->accept);

    peer.send(UndoRequest{1});                      // а этот верный
    pump(link);
    EXPECT_EQ(gui.undoRequested, 1);
}

// ================= Перезапуск =================

TEST(RestartTest, ClientRestartAcceptedSwapsSides) {
    Game g;
    g.client.requestRestart();
    pump(g.link);
    EXPECT_EQ(g.hostGui.restartRequested, 1);

    g.host.respondToRestart(true);
    pump(g.link);

    EXPECT_EQ(filled(g.host.board()), 0);
    EXPECT_EQ(filled(g.client.board()), 0);
    ASSERT_TRUE(g.hostGui.started.has_value());
    EXPECT_EQ(*g.hostGui.started, Cell::O);         // хост был X, стал O
    EXPECT_EQ(g.client.mySymbol(), Cell::X);        // клиент был O, стал X
    EXPECT_EQ(*g.clientGui.started, Cell::X);

    EXPECT_TRUE(g.client.makeHumanMove({0, 0}));    // теперь клиент ходит первым
    pump(g.link);
    EXPECT_EQ(g.host.board().get(0, 0), Cell::X);
    EXPECT_TRUE(g.host.makeHumanMove({1, 1}));      // и хост отвечает
    pump(g.link);
    EXPECT_EQ(g.client.board().get(1, 1), Cell::O);
}

TEST(RestartTest, RestartDeclined) {
    Game g;
    g.client.requestRestart();
    pump(g.link);

    g.host.respondToRestart(false);
    pump(g.link);

    EXPECT_EQ(g.clientGui.restartDeclined, 1);
    EXPECT_EQ(filled(g.host.board()), 2);           // партия продолжается как была
    EXPECT_TRUE(g.host.makeHumanMove({2, 2}));
}

TEST(RestartTest, HostRestartAcceptedByClient) {
    Game g;
    g.host.requestRestart();
    pump(g.link);
    EXPECT_EQ(g.clientGui.restartRequested, 1);

    g.client.respondToRestart(true);
    pump(g.link);

    EXPECT_EQ(filled(g.host.board()), 0);
    EXPECT_EQ(g.client.mySymbol(), Cell::X);
    EXPECT_EQ(*g.hostGui.started, Cell::O);
    EXPECT_TRUE(g.client.makeHumanMove({0, 0}));
}

TEST(RestartTest, HostRestartDeclinedByClient) {
    Game g;
    g.host.requestRestart();
    pump(g.link);

    g.client.respondToRestart(false);
    pump(g.link);

    EXPECT_EQ(g.hostGui.restartDeclined, 1);
    EXPECT_EQ(filled(g.host.board()), 2);
}

TEST(RestartTest, SimultaneousRequestsRestartExactlyOnce) {
    Game g;
    g.host.requestRestart();
    g.client.requestRestart();
    pump(g.link);                                   // без ответов окон: это обоюдное согласие

    EXPECT_EQ(filled(g.host.board()), 0);
    EXPECT_EQ(g.hostGui.startedCount, 2);           // начало + один перезапуск
    EXPECT_EQ(g.clientGui.startedCount, 2);
    EXPECT_EQ(g.client.mySymbol(), Cell::X);
    EXPECT_TRUE(g.client.makeHumanMove({0, 0}));    // и ничего не зависло
}

TEST(RestartTest, TwoRestartsInARowReturnTheOriginalSides) {
    Game g;
    g.client.requestRestart();
    pump(g.link);
    g.host.respondToRestart(true);
    pump(g.link);
    g.client.requestRestart();
    pump(g.link);
    g.host.respondToRestart(true);
    pump(g.link);

    EXPECT_EQ(*g.hostGui.started, Cell::X);         // стороны вернулись к исходным
    EXPECT_EQ(g.client.mySymbol(), Cell::O);
    EXPECT_TRUE(g.host.makeHumanMove({1, 1}));
}

TEST(RestartTest, ClientRestartAfterGameOver) {
    // Конец партии изображаем вручную: настоящие правила здесь не нужны
    FakeLink link;
    NetworkClient client;
    Gui gui;
    client.setObserver(&gui);
    Peer peer(link.a());
    client.connect(link.b());
    Welcome w;
    w.mode = kClassic;
    w.yourSymbol = Cell::O;
    w.resumeToken = "T";
    peer.send(w);
    peer.send(MoveApplied{1, Cell::X, {0, 0}});
    peer.send(GameOver{Cell::X});
    pump(link);
    ASSERT_TRUE(client.isGameOver());

    client.requestRestart();
    pump(link);
    EXPECT_EQ(peer.count<RestartRequest>(), 1);

    peer.send(RestartApplied{Cell::X});             // хост согласился: стороны поменялись
    pump(link);
    EXPECT_FALSE(client.isGameOver());
    EXPECT_EQ(client.mySymbol(), Cell::X);
    EXPECT_EQ(client.state(), NetworkClient::State::Playing);
    EXPECT_TRUE(client.board().isEmpty(0, 0));
    EXPECT_TRUE(client.makeHumanMove({1, 1}));
}

TEST(RestartTest, ClientAutoDeclinesRestartWhenItCannot) {
    FakeLink link;
    NetworkClient client;
    Peer peer(link.a());
    client.connect(link.b());                       // welcome ещё не пришёл
    peer.send(RestartRequest{});
    pump(link);

    ASSERT_NE(peer.last<RestartResponse>(), nullptr);
    EXPECT_FALSE(peer.last<RestartResponse>()->accept);
}

TEST(RestartTest, UnrequestedRestartAppliedIsIgnored) {
    FakeLink link;
    NetworkClient client;
    Gui gui;
    client.setObserver(&gui);
    Peer peer(link.a());
    client.connect(link.b());
    Welcome w;
    w.mode = kClassic;
    w.yourSymbol = Cell::O;
    w.resumeToken = "T";
    peer.send(w);
    pump(link);

    peer.send(RestartApplied{Cell::X});             // никто не просил
    pump(link);
    EXPECT_EQ(client.mySymbol(), Cell::O);          // состояние не тронуто
    ASSERT_EQ(gui.errors.size(), 1u);
    EXPECT_EQ(gui.errors[0], "unexpected_message");
}

TEST(RestartTest, RequestsAreRefusedAfterConnectionLoss) {
    Game g;
    g.link.cut();
    pump(g.link);

    g.client.requestRestart();                      // связи нет: запрос не уходит и не зависает
    g.host.requestRestart();
    pump(g.link);
    EXPECT_EQ(g.hostGui.restartRequested + g.clientGui.restartRequested, 0);
}