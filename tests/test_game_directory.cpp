#include <gtest/gtest.h>
#include "FakeScheduler.h"
#include "GameDirectory.h"
#include <string>
#include <vector>

namespace {

discovery::Announcement announce(const std::string& name, int port = 45454, bool open = true) {
    discovery::Announcement a;
    a.name = name;
    a.tcpPort = port;
    a.open = open;
    return a;
}

std::vector<std::string> names(const std::vector<FoundGame>& games) {
    std::vector<std::string> out;
    for (const FoundGame& g : games) out.push_back(g.name);
    return out;
}

} // namespace

TEST(GameDirectoryTest, NewAnnouncementAppearsAndNotifiesOnce) {
    FakeScheduler clock;
    GameDirectory dir(clock);
    int changes = 0;
    dir.setOnChanged([&] { ++changes; });

    dir.onAnnouncement("192.168.0.15", announce("Игра Ивана"));

    const std::vector<FoundGame> list = dir.games();   // копия: ссылка на элемент временного списка повисла бы
    ASSERT_EQ(list.size(), 1u);
    const FoundGame& g = list[0];
    EXPECT_EQ(g.name, "Игра Ивана");
    EXPECT_EQ(g.address, "192.168.0.15");
    EXPECT_EQ(g.port, 45454);
    EXPECT_TRUE(g.open);
    EXPECT_EQ(changes, 1);
}

TEST(GameDirectoryTest, RepeatedAnnouncementsKeepTheGameWithoutNotifying) {
    FakeScheduler clock;
    GameDirectory dir(clock);
    int changes = 0;
    dir.setOnChanged([&] { ++changes; });

    for (int i = 0; i < 15; ++i) {                  // объявления каждые 2 секунды, полминуты
        dir.onAnnouncement("10.0.0.2", announce("Игра"));
        clock.advance(2000);
    }

    EXPECT_EQ(dir.games().size(), 1u);              // не пропала: её регулярно слышно
    EXPECT_EQ(changes, 1);                          // а окно беспокоили только один раз
}

TEST(GameDirectoryTest, ChangedDataNotifiesAgain) {
    FakeScheduler clock;
    GameDirectory dir(clock);
    int changes = 0;
    dir.setOnChanged([&] { ++changes; });

    dir.onAnnouncement("10.0.0.2", announce("Игра", 45454, true));
    dir.onAnnouncement("10.0.0.2", announce("Игра", 45454, false));   // соперник подключился

    EXPECT_EQ(changes, 2);
    EXPECT_FALSE(dir.games()[0].open);
}

TEST(GameDirectoryTest, SilentGameDisappearsAfterTimeout) {
    FakeScheduler clock;
    GameDirectory dir(clock);
    int changes = 0;
    dir.setOnChanged([&] { ++changes; });
    dir.onAnnouncement("10.0.0.2", announce("Игра"));

    clock.advance(5999);
    EXPECT_EQ(dir.games().size(), 1u);
    clock.advance(1);
    EXPECT_TRUE(dir.games().empty());
    EXPECT_EQ(changes, 2);                          // появилась и пропала
    EXPECT_EQ(clock.pending(), 0u);                 // таймер проверки остановился: каталог пуст
}

TEST(GameDirectoryTest, SameNameOnDifferentHostsAreSeparateGames) {
    FakeScheduler clock;
    GameDirectory dir(clock);
    dir.onAnnouncement("10.0.0.2", announce("Игра"));
    dir.onAnnouncement("10.0.0.3", announce("Игра"));
    EXPECT_EQ(dir.games().size(), 2u);
}

TEST(GameDirectoryTest, SameAddressDifferentPortsAreSeparateGames) {
    FakeScheduler clock;
    GameDirectory dir(clock);
    dir.onAnnouncement("10.0.0.2", announce("Первая", 45454));
    dir.onAnnouncement("10.0.0.2", announce("Вторая", 45460));   // две копии программы на одном компьютере
    EXPECT_EQ(dir.games().size(), 2u);
}

TEST(GameDirectoryTest, FindByNameIsPartialAndIgnoresCase) {
    FakeScheduler clock;
    GameDirectory dir(clock);
    dir.onAnnouncement("10.0.0.2", announce("Игра Ивана", 1));
    dir.onAnnouncement("10.0.0.3", announce("Комната 3", 1));
    dir.onAnnouncement("10.0.0.4", announce("ИГРА Петра", 1));

    EXPECT_EQ(names(dir.findByName("игра")), (std::vector<std::string>{"Игра Ивана", "ИГРА Петра"}));
    EXPECT_EQ(names(dir.findByName("ИВАНА")), (std::vector<std::string>{"Игра Ивана"}));
    EXPECT_EQ(names(dir.findByName("комната 3")), (std::vector<std::string>{"Комната 3"}));
    EXPECT_TRUE(dir.findByName("нет такой").empty());
    EXPECT_EQ(dir.findByName("").size(), 3u);        // пустой запрос: все игры
}

TEST(GameDirectoryTest, ExactNameComesBeforePartialAndOpenBeforeBusy) {
    FakeScheduler clock;
    GameDirectory dir(clock);
    dir.onAnnouncement("10.0.0.2", announce("Игра 2", 1, true));
    dir.onAnnouncement("10.0.0.3", announce("Игра", 1, true));
    dir.onAnnouncement("10.0.0.4", announce("Игра", 1, false));      // такая же, но занята

    std::vector<FoundGame> found = dir.findByName("игра");
    ASSERT_EQ(found.size(), 3u);
    EXPECT_EQ(found[0].address, "10.0.0.3");         // точное и свободная
    EXPECT_EQ(found[1].address, "10.0.0.2");         // частичное и свободная
    EXPECT_EQ(found[2].address, "10.0.0.4");         // занятая в конце
}

TEST(GameDirectoryTest, GamesListPutsOpenOnesFirst) {
    FakeScheduler clock;
    GameDirectory dir(clock);
    dir.onAnnouncement("10.0.0.2", announce("Яблоко", 1, false));
    dir.onAnnouncement("10.0.0.3", announce("Арбуз", 1, true));
    dir.onAnnouncement("10.0.0.4", announce("Банан", 1, true));
    EXPECT_EQ(names(dir.games()), (std::vector<std::string>{"Арбуз", "Банан", "Яблоко"}));
}

TEST(GameDirectoryTest, FloodOfAnnouncementsIsLimited) {
    FakeScheduler clock;
    GameDirectory dir(clock);
    for (int i = 0; i < 150; ++i) {
        dir.onAnnouncement("10.0.0.2", announce("Игра " + std::to_string(i), 1000 + i));
    }
    EXPECT_EQ(dir.games().size(), GameDirectory::kMaxEntries);
}

TEST(GameDirectoryTest, ClearRemovesEverythingAndStopsTheTimer) {
    FakeScheduler clock;
    GameDirectory dir(clock);
    int changes = 0;
    dir.setOnChanged([&] { ++changes; });
    dir.onAnnouncement("10.0.0.2", announce("Игра"));

    dir.clear();
    EXPECT_TRUE(dir.games().empty());
    EXPECT_EQ(changes, 2);
    EXPECT_EQ(clock.pending(), 0u);

    dir.clear();                                     // повторная очистка безвредна и молчит
    EXPECT_EQ(changes, 2);
}

TEST(GameDirectoryTest, DestroyingTheDirectoryCancelsItsTimer) {
    FakeScheduler clock;
    {
        GameDirectory dir(clock);
        dir.onAnnouncement("10.0.0.2", announce("Игра"));
        EXPECT_EQ(clock.pending(), 1u);
    }
    EXPECT_EQ(clock.pending(), 0u);
    clock.advance(100000);                           // таймер не должен тронуть уничтоженный каталог
}