#pragma once
#include "common.h"

namespace razz {
// Display-only, mutually exclusive classes; never used by the solver or policy.
inline std::string hand_class_id(const std::vector<int> &cards, int street) {
    require(street >= 5 && street <= 7 && cards.size() == size_t(street),
            "Hand classes need the currently visible five to seven own cards");
    std::array<int, 13> counts{};
    for (int rank : cards) {
        require(rank >= 0 && rank < 13, "Invalid class rank");
        ++counts[rank];
    }
    std::vector<int> distinct;
    for (int rank = 0; rank < 13; ++rank)
        if (counts[rank])
            distinct.push_back(rank + 1);
    if (distinct.size() >= 5) {
        int high = distinct[4];
        return high <= 6   ? "made_6"
               : high == 7 ? "made_7"
               : high == 8 ? "made_8"
               : high == 9 ? "made_9"
                           : "worse_made";
    }
    if (street < 7 && distinct.size() == 4) {
        int high = distinct[3];
        if (high <= 8)
            return high <= 6 ? "four_to_6" : high == 7 ? "four_to_7" : "four_to_8";
    }
    return counts[cards.back()] > 1 ? "paired" : "bricked";
}
inline const std::vector<std::pair<std::string, std::string>> &hand_class_labels() {
    static const std::vector<std::pair<std::string, std::string>> labels{
        {"made_6", "Made 6-low or better"}, {"made_7", "Made 7-low"},
        {"made_8", "Made 8-low"},           {"made_9", "Made 9-low"},
        {"worse_made", "Worse made low"},   {"four_to_6", "Four to a 6 or better"},
        {"four_to_7", "Four to a 7"},       {"four_to_8", "Four to an 8"},
        {"paired", "Paired last card"},     {"bricked", "Bricked"}};
    return labels;
}
} // namespace razz
