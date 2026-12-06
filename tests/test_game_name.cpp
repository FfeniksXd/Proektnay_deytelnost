#include <gtest/gtest.h>
#include "GameName.h"
#include <string>

using namespace gamename;

TEST(GameNameTest, ReasonableNamesAreAccepted) {
    EXPECT_EQ(*sanitize("Game 1"), "Game 1");
    EXPECT_EQ(*sanitize("Игра Ивана"), "Игра Ивана");
    EXPECT_EQ(*sanitize("Комната №3 :)"), "Комната №3 :)");
}

TEST(GameNameTest, SpacesAroundAreTrimmed) {
    EXPECT_EQ(*sanitize("   Игра  "), "Игра");
    EXPECT_EQ(*sanitize("\tИгра\t"), "Игра");
    EXPECT_EQ(*sanitize("Две  пробела"), "Две  пробела");   // внутри не трогаем
}

TEST(GameNameTest, EmptyOrBlankIsRejected) {
    EXPECT_FALSE(sanitize("").has_value());
    EXPECT_FALSE(sanitize("    ").has_value());
    EXPECT_FALSE(sanitize("\t \t").has_value());
}

TEST(GameNameTest, LengthIsCountedInCharactersNotBytes) {
    std::string cyr32;
    for (int i = 0; i < 32; ++i) cyr32 += "я";               // 32 символа, 64 байта
    EXPECT_TRUE(sanitize(cyr32).has_value());
    EXPECT_FALSE(sanitize(cyr32 + "я").has_value());          // 33 символа

    EXPECT_TRUE(sanitize(std::string(32, 'a')).has_value());
    EXPECT_FALSE(sanitize(std::string(33, 'a')).has_value());
}

TEST(GameNameTest, ControlCharactersAreRejected) {
    EXPECT_FALSE(sanitize("two\nlines").has_value());
    EXPECT_FALSE(sanitize("tab\tinside").has_value());
    EXPECT_FALSE(sanitize(std::string("nul\0inside", 10)).has_value());
    EXPECT_FALSE(sanitize("bell\a").has_value());
}

TEST(GameNameTest, BrokenUtf8IsRejected) {
    EXPECT_FALSE(sanitize("\xFF\xFE").has_value());                 // не UTF-8
    EXPECT_FALSE(sanitize("\xD0").has_value());                     // обрезанная последовательность
    EXPECT_FALSE(sanitize("\xC0\x80").has_value());                 // «раздутый» нуль
    EXPECT_FALSE(sanitize("\xED\xA0\x80").has_value());             // суррогат
    EXPECT_FALSE(sanitize("a\x80" "b").has_value());                // одинокий продолжающий байт
}

TEST(GameNameTest, FoldIgnoresCaseForLatinAndCyrillic) {
    EXPECT_EQ(fold("GAME"), fold("game"));
    EXPECT_EQ(fold("ИГРА Ивана"), fold("игра ивана"));
    EXPECT_EQ(fold("Ёлка"), fold("елка"));                  // «ё» и «е» одинаковы
    EXPECT_NE(fold("игра"), fold("игры"));
}

TEST(GameNameTest, ContainsFindsPartsRegardlessOfCase) {
    EXPECT_TRUE(contains("Игра Ивана", "иван"));
    EXPECT_TRUE(contains("Игра Ивана", "ИГРА"));
    EXPECT_TRUE(contains("Игра Ивана", "а и"));
    EXPECT_FALSE(contains("Игра Ивана", "пётр"));
    EXPECT_TRUE(contains("anything", ""));                  // пустой запрос подходит всем
}