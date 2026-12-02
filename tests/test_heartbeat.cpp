#include <gtest/gtest.h>
#include "FakeScheduler.h"
#include "Heartbeat.h"

namespace {

struct Rig {
    FakeScheduler clock;
    int pings = 0;
    int silences = 0;
    Heartbeat heartbeat{clock, 5000, 15000, [this] { ++pings; }, [this] { ++silences; }};
};

} // namespace

TEST(HeartbeatTest, PingsEveryInterval) {
    Rig r;
    r.heartbeat.start();
    r.clock.advance(4999);
    EXPECT_EQ(r.pings, 0);
    r.clock.advance(1);
    EXPECT_EQ(r.pings, 1);
    r.clock.advance(5000);
    EXPECT_EQ(r.pings, 2);
}

TEST(HeartbeatTest, SilenceIsReportedOnceAndStops) {
    Rig r;
    r.heartbeat.start();
    r.clock.advance(15000);
    EXPECT_EQ(r.silences, 1);
    EXPECT_EQ(r.pings, 2);                  // 5 и 10 секунд: пинги, на 15-й уже тишина
    EXPECT_FALSE(r.heartbeat.running());

    r.clock.advance(100000);
    EXPECT_EQ(r.silences, 1);               // повторно не сообщает
    EXPECT_EQ(r.pings, 2);
    EXPECT_EQ(r.clock.pending(), 0u);
}

TEST(HeartbeatTest, ReceivedMessagesKeepItAlive) {
    Rig r;
    r.heartbeat.start();
    for (int i = 0; i < 12; ++i) {
        r.clock.advance(5000);
        r.heartbeat.onReceived();           // собеседник отвечает
    }
    EXPECT_EQ(r.silences, 0);
    EXPECT_EQ(r.pings, 12);
    EXPECT_TRUE(r.heartbeat.running());
}

TEST(HeartbeatTest, StopCancelsEverything) {
    Rig r;
    r.heartbeat.start();
    r.heartbeat.stop();
    r.clock.advance(100000);
    EXPECT_EQ(r.pings, 0);
    EXPECT_EQ(r.silences, 0);
    EXPECT_EQ(r.clock.pending(), 0u);
}

TEST(HeartbeatTest, StartAgainRestartsTheSilenceCountdown) {
    Rig r;
    r.heartbeat.start();
    r.clock.advance(10000);
    r.heartbeat.start();                    // например, клиент вернулся с новым соединением
    r.clock.advance(14999);
    EXPECT_EQ(r.silences, 0);
    r.clock.advance(1);
    EXPECT_EQ(r.silences, 1);
}

TEST(HeartbeatTest, PingHandlerMayStopIt) {
    FakeScheduler clock;
    int pings = 0;
    Heartbeat* self = nullptr;
    Heartbeat heartbeat(clock, 5000, 15000, [&] { ++pings; self->stop(); }, [] {});
    self = &heartbeat;

    heartbeat.start();
    clock.advance(100000);
    EXPECT_EQ(pings, 1);                    // остановился изнутри и больше не планирует себя
    EXPECT_EQ(clock.pending(), 0u);
}