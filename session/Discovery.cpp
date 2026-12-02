#include "Discovery.h"
#include "GameName.h"
#include <nlohmann/json.hpp>
#include <climits>
#include <stdexcept>

using nlohmann::json;

namespace discovery {
namespace {

struct DecodeError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

const json& field(const json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end()) throw DecodeError(std::string("missing field '") + key + "'");
    return *it;
}

int getInt(const json& j, const char* key) {
    const json& v = field(j, key);
    if (!v.is_number_integer()) throw DecodeError(std::string("field '") + key + "' must be an integer");
    const long long x = v.get<long long>();
    if (x < INT_MIN || x > INT_MAX) throw DecodeError(std::string("field '") + key + "' is out of range");
    return static_cast<int>(x);
}

bool getBool(const json& j, const char* key) {
    const json& v = field(j, key);
    if (!v.is_boolean()) throw DecodeError(std::string("field '") + key + "' must be true or false");
    return v.get<bool>();
}

std::string getString(const json& j, const char* key) {
    const json& v = field(j, key);
    if (!v.is_string()) throw DecodeError(std::string("field '") + key + "' must be a string");
    return v.get<std::string>();
}

} // namespace

std::string encode(const Announcement& a) {
    json j = json::object();
    j["type"] = "announce";
    j["v"] = kVersion;
    j["name"] = a.name;
    j["port"] = a.tcpPort;
    j["boardSize"] = a.boardSize;
    j["winLength"] = a.winLength;
    j["misere"] = a.misere;
    j["open"] = a.open;
    return j.dump(-1, ' ', false, json::error_handler_t::replace);
}

DecodeResult decode(const std::string& datagram) {
    if (datagram.size() > kMaxDatagramBytes) return {std::nullopt, "datagram is too long"};
    try {
        const json j = json::parse(datagram);
        if (!j.is_object()) throw DecodeError("announcement must be a JSON object");
        if (getString(j, "type") != "announce") throw DecodeError("not an announcement");
        if (getInt(j, "v") != kVersion) throw DecodeError("unsupported discovery version");

        Announcement a;
        const std::optional<std::string> name = gamename::sanitize(getString(j, "name"));
        if (!name) throw DecodeError("invalid game name");
        a.name = *name;

        a.tcpPort = getInt(j, "port");
        if (a.tcpPort < 1 || a.tcpPort > 65535) throw DecodeError("invalid port");
        a.boardSize = getInt(j, "boardSize");
        if (a.boardSize < 1 || a.boardSize > 60) throw DecodeError("invalid board size");
        a.winLength = getInt(j, "winLength");
        if (a.winLength < 1 || a.winLength > a.boardSize) throw DecodeError("invalid win length");
        a.misere = getBool(j, "misere");
        a.open = getBool(j, "open");
        return {a, std::string()};
    } catch (const DecodeError& e) {
        return {std::nullopt, e.what()};
    } catch (const json::exception& e) {
        return {std::nullopt, std::string("invalid JSON: ") + e.what()};
    }
}

} // namespace discovery