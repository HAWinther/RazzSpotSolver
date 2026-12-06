#pragma once
#include "common.h"
namespace razz {
inline std::vector<std::pair<int, std::string>> events(const std::string &history) {
    std::vector<std::pair<int, std::string>> result;
    std::istringstream in(history);
    std::string event;
    while (std::getline(in, event, ';'))
        if (!event.empty()) {
            require(event.size() >= 5 && event[1] == ':' && event[3] == ':', "Invalid history");
            result.emplace_back(event[2] - '0', event.substr(4));
        }
    return result;
}
inline json serialize(const State &s, int hero, const RNG &rng) {
    std::ostringstream out;
    out << rng;
    return {{"hands", s.hands}, {"history", s.history}, {"hero", hero}, {"rng", out.str()}};
}
} // namespace razz
