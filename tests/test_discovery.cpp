// Кодек объявлений об играх (использует nlohmann/json, как и основной кодек)
#include <gtest/gtest.h>
#include "Discovery.h"
#include <string>
#include <vector>

using namespace discovery;

TEST(DiscoveryCodecTest, AnnouncementSurvivesRoundTrip) {
    Announcement a;
    a.name = "Игра Ивана";
    a.tcpPort = 45460;
    a.boardSize = 5;
    a.winLength = 4;
    a.misere = true;
    a.open = false;

    DecodeResult r = decode(encode(a));
    ASSERT_TRUE(r.announcement.has_value()) << r.error;
    EXPECT_EQ(r.announcement->name, "Игра Ивана");
    EXPECT_EQ(r.announcement->tcpPort, 45460);
    EXPECT_EQ(r.announcement->boardSize, 5);
    EXPECT_EQ(r.announcement->winLength, 4);
    EXPECT_TRUE(r.announcement->misere);
    EXPECT_FALSE(r.announcement->open);
}

TEST(DiscoveryCodecTest, EncodedFormFitsInOneSmallDatagram) {
    Announcement a;
    a.name = std::string(32, 'a');
    EXPECT_LE(encode(a).size(), kMaxDatagramBytes);
    EXPECT_EQ(encode(a).find('\n'), std::string::npos);
}

TEST(DiscoveryCodecTest, NameIsTrimmedOnDecode) {
    DecodeResult r = decode(R"({"type":"announce","v":1,"name":"  Игра  ","port":45454,"boardSize":3,"winLength":3,"misere":false,"open":true})");
    ASSERT_TRUE(r.announcement.has_value()) << r.error;
    EXPECT_EQ(r.announcement->name, "Игра");
}

TEST(DiscoveryCodecTest, UnknownFieldsAreIgnored) {
    DecodeResult r = decode(R"({"type":"announce","v":1,"name":"G","port":45454,"boardSize":3,"winLength":3,"misere":false,"open":true,"future":123})");
    EXPECT_TRUE(r.announcement.has_value()) << r.error;
}

TEST(DiscoveryCodecTest, GarbageIsRejectedWithoutExceptions) {
    const std::vector<std::string> bad = {
        "not json",
        "[1,2,3]",
        "{}",
        R"({"type":"hello"})",                                                          // чужое сообщение
        R"({"type":"announce","v":2,"name":"G","port":1,"boardSize":3,"winLength":3,"misere":false,"open":true})",   // версия
        R"({"type":"announce","v":1,"name":"","port":1,"boardSize":3,"winLength":3,"misere":false,"open":true})",    // пустое название
        R"({"type":"announce","v":1,"name":"two\nlines","port":1,"boardSize":3,"winLength":3,"misere":false,"open":true})",
        R"({"type":"announce","v":1,"name":"G","port":0,"boardSize":3,"winLength":3,"misere":false,"open":true})",   // порт
        R"({"type":"announce","v":1,"name":"G","port":70000,"boardSize":3,"winLength":3,"misere":false,"open":true})",
        R"({"type":"announce","v":1,"name":"G","port":1,"boardSize":0,"winLength":3,"misere":false,"open":true})",   // размер доски
        R"({"type":"announce","v":1,"name":"G","port":1,"boardSize":99,"winLength":3,"misere":false,"open":true})",
        R"({"type":"announce","v":1,"name":"G","port":1,"boardSize":3,"winLength":4,"misere":false,"open":true})",   // длина больше доски
        R"({"type":"announce","v":1,"name":"G","port":1,"boardSize":3,"winLength":3,"misere":"no","open":true})",    // не тот тип
        R"({"type":"announce","v":1,"name":5,"port":1,"boardSize":3,"winLength":3,"misere":false,"open":true})",
        R"({"type":"announce","v":1,"name":"G","boardSize":3,"winLength":3,"misere":false,"open":true})",            // нет порта
    };
    for (const std::string& datagram : bad) {
        DecodeResult r = decode(datagram);
        EXPECT_FALSE(r.announcement.has_value()) << datagram;
        EXPECT_FALSE(r.error.empty()) << datagram;
    }
}

TEST(DiscoveryCodecTest, TooLongDatagramIsRejected) {
    const std::string datagram = R"({"type":"announce","v":1,"name":")" + std::string(kMaxDatagramBytes, 'a') + R"("})";
    EXPECT_FALSE(decode(datagram).announcement.has_value());
}