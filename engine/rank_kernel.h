#pragma once
#include "game.h"
#include <limits>

namespace razz {
inline int native_rank(const json &v) {
    if (v.is_number_integer()) {
        int r = v;
        require(r >= 1 && r <= 13, "Rank must be 1--13");
        return r - 1;
    }
    require(v.is_string(), "Expected a rank");
    auto s = v.get<std::string>();
    require(s.size() == 1, "Rank-native inputs use ranks, not physical cards");
    auto r = std::string("A23456789TJQK").find(s);
    require(r != std::string::npos, "Invalid rank");
    return int(r);
}
inline std::string native_rank_name(int r) {
    return std::string(1, "A23456789TJQK"[r]);
}
inline uint32_t rank_strength(const std::vector<int> &ranks) {
    std::array<int, 13> seen{};
    std::vector<int> cards;
    for (int r : ranks) {
        require(r >= 0 && r < 13 && seen[r] < 4, "Invalid rank hand");
        cards.push_back(r * 4 + seen[r]++);
    }
    auto k = evaluate(cards);
    uint32_t result = k[0];
    for (size_t i = 1; i <= 5; ++i)
        result = result * 14 + (i < k.size() ? uint32_t(k[i]) : 0);
    return result;
}
struct RankPrivate {
    std::array<uint8_t, 13> count{};
    struct Feature {
        uint16_t code = 0;
        uint8_t multiplicity = 0;
    };
    std::array<Feature, 8> features{};
    uint8_t feature_count = 0;
    int hole_index = 0, seventh = -1;
    uint32_t strength = 0;
    double ways = 0;
    int divisor = 1;
    RankPrivate(int a, int b, int h = 0, int z = -1)
        : hole_index(h), seventh(z), divisor(a == b ? 2 : 1) {
        std::vector<int> ranks{a, b};
        if (z >= 0)
            ranks.push_back(z);
        std::sort(ranks.begin(), ranks.end());
        for (int r : ranks) {
            require(r >= 0 && r < 13, "Invalid private rank");
            ++count[r];
        }
        for (unsigned mask = 0; mask < (1u << ranks.size()); ++mask) {
            uint16_t code = 0, scale = 1;
            for (size_t j = 0; j < ranks.size(); ++j)
                if (mask & (1u << j)) {
                    code += uint16_t((ranks[j] + 1) * scale);
                    scale *= 14;
                }
            size_t i = 0;
            for (; i < feature_count; ++i)
                if (features[i].code == code)
                    break;
            if (i == feature_count) {
                require(feature_count < 8, "Too many rank subsets");
                features[feature_count++] = {code, 0};
            }
            ++features[i].multiplicity;
        }
    }
    std::vector<int> hole_ranks() const {
        std::vector<int> result;
        for (int r = 0; r < 13; ++r)
            for (int k = 0; k < count[r] - int(r == seventh); ++k)
                result.push_back(r);
        return result;
    }
    void bind(const std::array<int, 13> &inventory, const std::vector<int> &board = {}) {
        ways = 1;
        for (int r = 0; r < 13; ++r)
            for (int k = 0; k < count[r]; ++k) {
                if (inventory[r] <= k) {
                    ways = 0;
                    break;
                }
                ways *= inventory[r] - k;
            }
        ways /= divisor;
        if (ways > 0 && !board.empty()) {
            auto ranks = board;
            for (int r = 0; r < 13; ++r)
                for (int k = 0; k < count[r]; ++k)
                    ranks.push_back(r);
            strength = rank_strength(ranks);
        }
    }
};
// Inclusion-exclusion over shared physical cards, grouped by their rank multiset.
// K(i,j)=A(i)A(j) sum_d (-1)^|d| prod_r[d_r!/(N_r)_d_r]
//                         *prod_r C(i_r,d_r)C(j_r,d_r).
// A includes the unordered-hole factorial, with a distinguished seventh card.
// Each 2/3-card private type has at most 4/8 nonzero subset features. Prefix
// aggregates therefore give exact rank-removal corrections in linear time after
// sorting by showdown strength. No joint-world or private-pair table is built.
struct RankKernel {
    static constexpr size_t dimensions = 14 * 14 * 14;
    using Aggregate = std::array<double, dimensions>;
    std::array<int, 13> inventory;
    std::array<std::vector<RankPrivate>, 2> types;
    std::array<std::vector<size_t>, 2> order, group, representatives;
    std::array<std::vector<double>, 2> scale;
    Aggregate coefficient{};
    RankKernel(const std::array<int, 13> &n, std::array<std::vector<RankPrivate>, 2> rows,
               const std::array<std::vector<int>, 2> &boards = {})
        : inventory(n), types(std::move(rows)) {
        for (int v : n)
            require(v >= 0 && v <= 4, "Rank inventory counts must be 0--4");
        auto set = [&](int a, int b, int c) {
            std::array<int, 13> counts{};
            int degree = 0;
            size_t code = 0, scale = 1;
            for (int r : {a, b, c})
                if (r) {
                    ++counts[r - 1];
                    ++degree;
                    code += size_t(r) * scale;
                    scale *= 14;
                }
            double value = degree % 2 ? -1 : 1;
            for (int r = 0; r < 13; ++r)
                for (int k = 0; k < counts[r]; ++k) {
                    if (n[r] <= k) {
                        value = 0;
                        break;
                    }
                    value *= double(k + 1) / (n[r] - k);
                }
            coefficient[code] = value;
        };
        set(0, 0, 0);
        for (int a = 1; a <= 13; ++a) {
            set(a, 0, 0);
            for (int b = a; b <= 13; ++b) {
                set(a, b, 0);
                for (int c = b; c <= 13; ++c)
                    set(a, b, c);
            }
        }
        for (int p = 0; p < 2; ++p) {
            std::map<std::array<uint8_t, 13>, size_t> classes;
            for (size_t h = 0; h < types[p].size(); ++h) {
                auto &t = types[p][h];
                t.bind(n, boards[p]);
                auto entry = classes.emplace(t.count, representatives[p].size());
                size_t g = entry.first->second;
                if (entry.second)
                    representatives[p].push_back(h);
                size_t rep = representatives[p][g];
                group[p].push_back(g);
                scale[p].push_back(double(types[p][rep].divisor) / t.divisor);
            }
            order[p] = representatives[p];
            std::stable_sort(order[p].begin(), order[p].end(), [&](size_t a, size_t b) {
                return types[p][a].strength > types[p][b].strength;
            });
        }
    }
    static void add(Aggregate &a, const RankPrivate &t, double reach) {
        double w = t.ways * reach;
        for (size_t k = 0; k < t.feature_count; ++k)
            a[t.features[k].code] += w * t.features[k].multiplicity;
    }
    double query(const Aggregate &a, const RankPrivate &t) const {
        long double result = 0;
        for (size_t k = 0; k < t.feature_count; ++k) {
            auto f = t.features[k];
            result += static_cast<long double>(coefficient[f.code]) * f.multiplicity * a[f.code];
        }
        double value = t.ways * double(result);
        require(value >= -1e-10 * std::max(1e-300, t.ways * std::abs(a[0])),
                "Rank-removal mass became negative");
        return std::max(0., value);
    }
    // This is a linear payoff contraction, not a strategy/history merge.
    // Equal rank-count rows/columns differ only by their hole factorial.
    void grouped_reach_into(int opponent, const std::vector<double> &reach,
                            std::vector<double> &r) const {
        require(reach.size() == types[opponent].size(), "Rank range vector size mismatch");
        r.assign(representatives[opponent].size(), 0);
        for (size_t j = 0; j < reach.size(); ++j) {
            require(std::isfinite(reach[j]) && reach[j] >= 0,
                    "Range reach must be finite and nonnegative");
            r[group[opponent][j]] += scale[opponent][j] * reach[j];
        }
    }
    std::vector<double> grouped_reach(int opponent, const std::vector<double> &reach) const {
        std::vector<double> r;
        grouped_reach_into(opponent, reach, r);
        return r;
    }
    Aggregate aggregate_groups(int opponent, const std::vector<double> &reach) const {
        Aggregate a{};
        for (size_t g = 0; g < reach.size(); ++g)
            add(a, types[opponent][representatives[opponent][g]], reach[g]);
        return a;
    }
    Aggregate aggregate(int opponent, const std::vector<double> &reach) const {
        return aggregate_groups(opponent, grouped_reach(opponent, reach));
    }
    void expand_values(int player, std::vector<double> &values, std::vector<double> &v) const {
        v.resize(representatives[player].size());
        for (size_t g = 0; g < v.size(); ++g)
            v[g] = values[representatives[player][g]];
        for (size_t h = 0; h < values.size(); ++h)
            values[h] = scale[player][h] * v[group[player][h]];
    }
    void expand_values(int player, std::vector<double> &values) const {
        std::vector<double> v;
        expand_values(player, values, v);
    }
    std::vector<double> masses(int player, const std::vector<double> &opponent_reach) const {
        auto a = aggregate(1 - player, opponent_reach);
        std::vector<double> values(types[player].size());
        for (size_t h : representatives[player])
            values[h] = query(a, types[player][h]);
        expand_values(player, values);
        return values;
    }
    std::vector<double> terminal(int player, const std::vector<double> &opponent_reach,
                                 const std::array<int, 2> &paid, int folded = -1) const {
        std::vector<double> values;
        terminal_into(player, opponent_reach, paid, folded, values);
        return values;
    }
    void terminal_into(int player, const std::vector<double> &opponent_reach,
                       const std::array<int, 2> &paid, int folded,
                       std::vector<double> &values) const {
        // No recursive calls or callbacks occur inside a terminal contraction.
        // Reset contents each call; capacities survive across terminals on this thread.
        struct Scratch {
            std::vector<double> reach, representatives;
            std::vector<uint16_t> touched;
        };
        static thread_local Scratch scratch;
        auto &reach = scratch.reach;
        auto &touched = scratch.touched;
        touched.clear();
        grouped_reach_into(1 - player, opponent_reach, reach);
        auto total = aggregate_groups(1 - player, reach);
        values.resize(types[player].size());
        double pot = paid[0] + paid[1];
        if (folded >= 0) {
            double utility = folded == player ? -double(paid[player]) : double(paid[1 - player]);
            for (size_t i : representatives[player])
                values[i] = utility * query(total, types[player][i]);
            expand_values(player, values, scratch.representatives);
            return;
        }
        Aggregate wins{}, ties{};
        size_t cursor = 0, own = 0;
        auto &opponent = types[1 - player];
        auto &sorted = order[1 - player];
        auto &hero = types[player];
        auto &own_order = order[player];
        while (own < own_order.size()) {
            uint32_t rank = hero[own_order[own]].strength;
            while (cursor < sorted.size() && opponent[sorted[cursor]].strength > rank) {
                size_t j = sorted[cursor++];
                add(wins, opponent[j], reach[group[1 - player][j]]);
            }
            while (cursor < sorted.size() && opponent[sorted[cursor]].strength == rank) {
                size_t j = sorted[cursor++];
                auto &t = opponent[j];
                for (size_t k = 0; k < t.feature_count; ++k)
                    if (ties[t.features[k].code] == 0)
                        touched.push_back(t.features[k].code);
                add(ties, t, reach[group[1 - player][j]]);
            }
            while (own < own_order.size() && hero[own_order[own]].strength == rank) {
                size_t i = own_order[own++];
                double mass = query(total, hero[i]), won = query(wins, hero[i]),
                       tied = query(ties, hero[i]);
                values[i] = pot * (won + .5 * tied) - paid[player] * mass;
            }
            for (uint16_t code : touched) {
                wins[code] += ties[code];
                ties[code] = 0;
            }
            touched.clear();
        }
        expand_values(player, values, scratch.representatives);
    }
    static double direct(const RankPrivate &a, const RankPrivate &b, const std::array<int, 13> &n) {
        double value = 1;
        for (int r = 0; r < 13; ++r)
            for (int k = 0; k < a.count[r] + b.count[r]; ++k) {
                if (n[r] <= k)
                    return 0;
                value *= n[r] - k;
            }
        return value / (a.divisor * b.divisor);
    }
};
} // namespace razz
