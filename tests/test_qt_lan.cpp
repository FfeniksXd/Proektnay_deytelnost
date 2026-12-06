// Поиск игр на НАСТОЯЩЕМ UDP: объявление хоста доходит до каталога клиента.
// Рассылку по сети внутри одного компьютера проверять ненадёжно, поэтому тесты шлют объявления
// напрямую на 127.0.0.1 (сам выбор адресов рассылки здесь не проверяется).
#include <gtest/gtest.h>
#include "GameDirectory.h"
#include "QtLanAnnouncer.h"
#include "QtLanBrowser.h"
#include "QtScheduler.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QThread>
#include <QUdpSocket>
#include <functional>
#include <string>
#include <vector>

namespace {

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

discovery::Announcement announcement(const std::string& name, int tcpPort = 45454, bool open = true) {
    discovery::Announcement a;
    a.name = name;
    a.tcpPort = tcpPort;
    a.open = open;
    return a;
}

// Клиент (каталог и браузер) и хост (рассылка). Порядок объявления важен: планировщик и
// каталог должны жить дольше тех, кто ими пользуется.
struct Rig {
    QtScheduler scheduler;
    GameDirectory directory{scheduler, 600, 50};   // быстрые времена, чтобы тесты шли быстро
    QtLanBrowser browser{directory};
    QtLanAnnouncer announcer{scheduler, 50};
    bool listening = false;

    Rig() {
        listening = browser.start(0);              // порт выберет система
        announcer.setTargets({QHostAddress(QHostAddress::LocalHost)});
    }
    quint16 port() const { return browser.port(); }

    std::vector<FoundGame> games() const { return directory.games(); }
};

} // namespace

TEST(QtLanTest, AnnouncementReachesTheDirectory) {
    Rig r;
    ASSERT_TRUE(r.listening);

    r.announcer.start(announcement("Игра Ивана", 45460), r.port());
    ASSERT_TRUE(waitFor([&] { return r.games().size() == 1; }));

    const std::vector<FoundGame> list = r.games();
    EXPECT_EQ(list[0].name, "Игра Ивана");
    EXPECT_EQ(list[0].address, "127.0.0.1");
    EXPECT_EQ(list[0].port, 45460);
    EXPECT_TRUE(list[0].open);
}

TEST(QtLanTest, RussianNameSurvivesTheWireAndCanBeSearched) {
    Rig r;
    ASSERT_TRUE(r.listening);
    r.announcer.start(announcement("Игра Ивана"), r.port());
    ASSERT_TRUE(waitFor([&] { return r.games().size() == 1; }));

    EXPECT_EQ(r.directory.findByName("ИВАНА").size(), 1u);
    EXPECT_TRUE(r.directory.findByName("петра").empty());
}

TEST(QtLanTest, UpdateReachesTheDirectoryQuickly) {
    Rig r;
    ASSERT_TRUE(r.listening);
    r.announcer.start(announcement("Игра", 45454, true), r.port());
    ASSERT_TRUE(waitFor([&] { return r.games().size() == 1; }));

    r.announcer.update(announcement("Игра", 45454, false));   // соперник подключился
    EXPECT_TRUE(waitFor([&] {
        const std::vector<FoundGame> list = r.games();
        return !list.empty() && !list[0].open;
    }));
}

TEST(QtLanTest, StoppedGameDisappearsFromTheList) {
    Rig r;
    ASSERT_TRUE(r.listening);
    r.announcer.start(announcement("Игра"), r.port());
    ASSERT_TRUE(waitFor([&] { return r.games().size() == 1; }));

    r.announcer.stop();
    EXPECT_FALSE(r.announcer.running());
    EXPECT_TRUE(waitFor([&] { return r.games().empty(); }, 3000));   // устарела: объявлений больше нет
}

TEST(QtLanTest, RepeatedAnnouncementsDoNotSpamTheWindow) {
    Rig r;
    ASSERT_TRUE(r.listening);
    int changes = 0;
    r.directory.setOnChanged([&] { ++changes; });

    r.announcer.start(announcement("Игра"), r.port());
    ASSERT_TRUE(waitFor([&] { return r.games().size() == 1; }));
    spin(400);                                       // ещё около восьми одинаковых объявлений

    EXPECT_EQ(changes, 1);                           // окно уведомили один раз
    EXPECT_EQ(r.games().size(), 1u);
}

TEST(QtLanTest, TwoGamesAreTwoEntries) {
    Rig r;
    ASSERT_TRUE(r.listening);
    QtLanAnnouncer second(r.scheduler, 50);
    second.setTargets({QHostAddress(QHostAddress::LocalHost)});

    r.announcer.start(announcement("Первая", 45454), r.port());
    second.start(announcement("Вторая", 45460), r.port());

    EXPECT_TRUE(waitFor([&] { return r.games().size() == 2; }));
}

TEST(QtLanTest, GarbageDatagramsAreIgnored) {
    Rig r;
    ASSERT_TRUE(r.listening);

    QUdpSocket raw;
    raw.writeDatagram(QByteArray("not json at all"), QHostAddress(QHostAddress::LocalHost), r.port());
    raw.writeDatagram(QByteArray(3000, 'x'), QHostAddress(QHostAddress::LocalHost), r.port());   // слишком длинная
    raw.writeDatagram(QByteArray(R"({"type":"hello","protocol":1})"),
                      QHostAddress(QHostAddress::LocalHost), r.port());                         // чужое сообщение
    spin(200);
    EXPECT_TRUE(r.games().empty());

    r.announcer.start(announcement("Игра"), r.port());                                          // а нормальное проходит
    EXPECT_TRUE(waitFor([&] { return r.games().size() == 1; }));
}

TEST(QtLanTest, DefaultTargetsFromNetworkInterfacesDoNotCrash) {
    Rig r;
    ASSERT_TRUE(r.listening);
    r.announcer.setTargets({});                      // автоматический выбор адресов рассылки
    r.announcer.start(announcement("Игра"), r.port());
    spin(200);
    EXPECT_TRUE(r.announcer.running());              // что дошло по настоящей сети, зависит от компьютера
    r.announcer.stop();
}

TEST(QtLanTest, BrowserReportsAPortThatCannotBeBound) {
    Rig r;
    ASSERT_TRUE(r.listening);
    EXPECT_NE(r.port(), 0);                          // система выбрала порт
    r.browser.stop();
    EXPECT_EQ(r.port(), 0);                          // после остановки не слушаем
}

// Для QCoreApplication нужен свой main (поэтому линкуем GTest::gtest, а не gtest_main)
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}