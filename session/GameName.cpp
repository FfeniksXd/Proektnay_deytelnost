#include "GameName.h"
#include <vector>

namespace gamename {
namespace {

// Строгое чтение UTF-8: отвергает обрезанные и «раздутые» последовательности,
// суррогаты и значения за пределами Unicode.
bool decodeUtf8(const std::string& s, std::vector<char32_t>& out) {
    out.clear();
    std::size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        char32_t cp = 0;
        int extra = 0;
        if (c < 0x80) { cp = c; extra = 0; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
        else return false;

        if (extra > 0 && i + static_cast<std::size_t>(extra) >= s.size()) return false;
        for (int k = 1; k <= extra; ++k) {
            const unsigned char cc = static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]);
            if ((cc & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (extra == 1 && cp < 0x80) return false;
        if (extra == 2 && cp < 0x800) return false;
        if (extra == 3 && cp < 0x10000) return false;
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;

        out.push_back(cp);
        i += static_cast<std::size_t>(extra) + 1;
    }
    return true;
}

std::string encodeUtf8(const std::vector<char32_t>& cps) {
    std::string out;
    for (char32_t cp : cps) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    return out;
}

bool isControl(char32_t cp) {
    return cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp <= 0x9F);
}

} // namespace

std::optional<std::string> sanitize(const std::string& raw) {
    std::size_t begin = 0;
    std::size_t end = raw.size();
    while (begin < end && (raw[begin] == ' ' || raw[begin] == '\t')) ++begin;
    while (end > begin && (raw[end - 1] == ' ' || raw[end - 1] == '\t')) --end;
    if (begin == end) return std::nullopt;

    const std::string trimmed = raw.substr(begin, end - begin);
    std::vector<char32_t> cps;
    if (!decodeUtf8(trimmed, cps)) return std::nullopt;
    if (cps.empty() || cps.size() > kMaxChars) return std::nullopt;
    for (char32_t cp : cps) {
        if (isControl(cp)) return std::nullopt;
    }
    return trimmed;
}

std::string fold(const std::string& name) {
    std::vector<char32_t> cps;
    if (!decodeUtf8(name, cps)) return name;
    for (char32_t& cp : cps) {
        if (cp >= 'A' && cp <= 'Z') cp += 32;                 // латиница
        else if (cp >= 0x0410 && cp <= 0x042F) cp += 32;      // кириллица А-Я -> а-я
        else if (cp >= 0x0400 && cp <= 0x040F) cp += 80;      // Ѐ-Џ -> ѐ-џ
        if (cp == 0x0451) cp = 0x0435;                        // «ё» ищется как «е»
    }
    return encodeUtf8(cps);
}

bool contains(const std::string& name, const std::string& query) {
    const std::string needle = fold(query);
    if (needle.empty()) return true;
    return fold(name).find(needle) != std::string::npos;
}

} // namespace gamename