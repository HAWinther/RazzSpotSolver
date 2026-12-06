#pragma once
#include "../vendor/json.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numeric>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace razz {
using json = nlohmann::json;
using RNG = std::mt19937_64;
inline void require(bool ok, const std::string &message) {
    if (!ok)
        throw std::runtime_error(message);
}
// Literal guards are common in numeric loops. Constructing a std::string on
// every successful check can allocate; retain the message only on failure.
inline void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
inline int rank(int card) {
    return card / 4 + 1;
}
inline int card(const std::string &s) {
    require(s.size() == 2, "Cards use two characters, e.g. Ac or Td");
    auto r = std::string("A23456789TJQK").find(s[0]);
    auto u = std::string("cdhs").find(s[1]);
    require(r != std::string::npos && u != std::string::npos, "Invalid card: " + s);
    return int(r * 4 + u);
}
inline std::string name(int c) {
    return std::string(1, "A23456789TJQK"[c / 4]) + "cdhs"[c % 4];
}
// Lexicographically smaller is better. This also ranks 1--4 exposed cards.
inline std::vector<int> low_key(const std::vector<int> &cards) {
    std::array<int, 14> count{};
    for (int c : cards)
        ++count[rank(c)];
    std::vector<std::pair<int, int>> groups;
    for (int r = 1; r <= 13; ++r)
        if (count[r])
            groups.emplace_back(count[r], r);
    std::sort(groups.rbegin(), groups.rend());
    int category = 0;
    if (groups[0].first == 4)
        category = 5;
    else if (groups[0].first == 3)
        category = groups.size() > 1 && groups[1].first == 2 ? 4 : 3;
    else if (groups[0].first == 2)
        category = groups.size() > 1 && groups[1].first == 2 ? 2 : 1;
    std::vector<int> result{category};
    for (auto [n, r] : groups) {
        (void)n;
        result.push_back(r);
    }
    return result;
}
inline std::vector<int> evaluate_reference(const std::vector<int> &cards) {
    require(cards.size() >= 5 && cards.size() <= 7, "Showdown needs 5--7 cards");
    std::vector<int> best;
    for (size_t a = 0; a < cards.size(); ++a)
        for (size_t b = a + 1; b < cards.size(); ++b)
            for (size_t c = b + 1; c < cards.size(); ++c)
                for (size_t d = c + 1; d < cards.size(); ++d)
                    for (size_t e = d + 1; e < cards.size(); ++e) {
                        auto k = low_key({cards[a], cards[b], cards[c], cards[d], cards[e]});
                        if (best.empty() || k < best)
                            best = k;
                    }
    return best;
}
inline std::vector<int> evaluate(const std::vector<int> &cards) {
    require(cards.size() >= 5 && cards.size() <= 7, "Showdown needs 5--7 cards");
    // Ace-to-five Razz ignores straights and flushes. The best five-card rank
    // therefore depends only on rank multiplicities, not on 21 suit subsets.
    std::array<int, 14> counts{};
    int distinct = 0;
    for (int c : cards) {
        require(c >= 0 && c < 52, "Invalid showdown card");
        ++counts[rank(c)];
    }
    for (int r = 1; r <= 13; ++r)
        if (counts[r]) {
            require(counts[r] <= 4, "Invalid showdown rank multiplicity");
            ++distinct;
        }
    std::vector<int> result;
    result.reserve(6);
    if (distinct >= 5) {
        std::array<int, 5> lowest{};
        int n = 0;
        for (int r = 1; r <= 13 && n < 5; ++r)
            if (counts[r])
                lowest[n++] = r;
        result.push_back(0);
        for (int i = 4; i >= 0; --i)
            result.push_back(lowest[i]);
        return result;
    }
    if (distinct == 4) {
        int paired = 1;
        while (counts[paired] < 2)
            ++paired;
        result = {1, paired};
        for (int r = 13; r >= 1; --r)
            if (counts[r] && r != paired)
                result.push_back(r);
        return result;
    }
    if (distinct == 3) {
        std::array<int, 2> pairs{};
        int n = 0;
        for (int r = 1; r <= 13 && n < 2; ++r)
            if (counts[r] >= 2)
                pairs[n++] = r;
        if (n == 2) {
            result = {2, pairs[1], pairs[0]};
            for (int r = 1; r <= 13; ++r)
                if (counts[r] && r != pairs[0] && r != pairs[1])
                    result.push_back(r);
            return result;
        }
        int tripled = 1;
        while (counts[tripled] < 3)
            ++tripled;
        result = {3, tripled};
        for (int r = 13; r >= 1; --r)
            if (counts[r] && r != tripled)
                result.push_back(r);
        return result;
    }
    if (distinct == 2) {
        for (int triple = 1; triple <= 13; ++triple)
            if (counts[triple] >= 3)
                for (int paired = 1; paired <= 13; ++paired)
                    if (paired != triple && counts[paired] >= 2)
                        return {4, triple, paired};
        for (int quad = 1; quad <= 13; ++quad)
            if (counts[quad] == 4)
                for (int kicker = 1; kicker <= 13; ++kicker)
                    if (kicker != quad && counts[kicker])
                        return {5, quad, kicker};
    }
    throw std::runtime_error("Invalid showdown rank multiplicities");
}
struct Holding {
    int a, b;
    double weight;
};
struct Spec {
    json original;
    int n, ante, bring, small, big, cap, hu_cap;
    std::vector<int> doors, dead;
    std::vector<std::vector<Holding>> ranges;
    explicit Spec(const json &j) : original(j) {
        require(j.is_object(), "Spot must be an object");
        static const std::set<std::string> keys{"doors",      "dead",      "ranges",  "ante",
                                                "bring_in",   "small_bet", "big_bet", "bet_cap",
                                                "hu_bet_cap", "title"};
        for (auto it = j.begin(); it != j.end(); ++it)
            require(keys.count(it.key()), "Unknown spot field: " + it.key());
        require(j.contains("doors") && j["doors"].is_array(), "doors must be an array");
        n = int(j["doors"].size());
        require(n == 2 || n == 3, "Choose two or three players");
        auto integer = [&](const char *key, int fallback) {
            require(!j.contains(key) || j[key].is_number_integer(),
                    std::string(key) + " must be an integer chip amount");
            return j.value(key, fallback);
        };
        ante = integer("ante", 1);
        bring = integer("bring_in", 1);
        small = integer("small_bet", 4);
        big = integer("big_bet", 8);
        cap = integer("bet_cap", 4);
        hu_cap = integer("hu_bet_cap", cap);
        require(ante >= 0 && bring > 0 && small > bring && big >= small && big <= 1000000 &&
                    ante <= 1000000,
                "Require 0 <= ante <= 1000000, 0 < bring-in < small bet <= big bet <= 1000000");
        require(cap >= 1 && cap <= 8 && hu_cap >= 1 && hu_cap <= 8,
                "Bet caps must be 1--8 total full bets per street");
        std::set<int> known;
        for (const auto &x : j["doors"]) {
            int c = card(x.get<std::string>());
            require(known.insert(c).second, "Duplicate known card");
            doors.push_back(c);
        }
        for (const auto &x : j.value("dead", json::array())) {
            int c = card(x.get<std::string>());
            require(known.insert(c).second, "Duplicate known card");
            dead.push_back(c);
        }
        require(known.size() + size_t(6 * n) <= 52, "Not enough cards for complete hands");
        json rs = j.value("ranges", json::array());
        require(rs.is_array() && (rs.empty() || rs.size() == size_t(n)),
                "ranges must contain one list per player");
        ranges.resize(n);
        for (int p = 0; p < n; ++p) {
            if (rs.empty() || rs[p].is_null()) {
                for (int a = 0; a < 52; ++a)
                    if (!known.count(a))
                        for (int b = a + 1; b < 52; ++b)
                            if (!known.count(b))
                                ranges[p].push_back({a, b, 1});
            } else {
                require(rs[p].is_array(), "Each range must be a list or null for random");
                std::set<std::pair<int, int>> seen;
                for (const auto &entry : rs[p]) {
                    require(entry.is_object() && entry.contains("cards") &&
                                entry["cards"].is_array() && entry["cards"].size() == 2,
                            "Range entry requires cards: [Ac, 2d] and optional weight");
                    int a = card(entry["cards"][0]), b = card(entry["cards"][1]);
                    if (a > b)
                        std::swap(a, b);
                    double w = entry.value("weight", 1.0);
                    require(std::isfinite(w) && w > 0 && w <= 1e12,
                            "Range weights must be finite, positive, and <= 1e12");
                    require(a != b && !known.count(a) && !known.count(b),
                            "Range contains duplicate or known cards");
                    require(seen.emplace(a, b).second, "Duplicate holding in range");
                    ranges[p].push_back({a, b, w});
                }
            }
            require(!ranges[p].empty(), "A player has an empty range");
        }
        // Exact compatibility existence check, bounded by at most 1225^2 prefixes.
        auto compatible = [&](auto &&self, int p, uint64_t mask) -> bool {
            if (p == n)
                return true;
            for (auto h : ranges[p]) {
                uint64_t bits = (1ULL << h.a) | (1ULL << h.b);
                if (!(mask & bits) && self(self, p + 1, mask | bits))
                    return true;
            }
            return false;
        };
        require(compatible(compatible, 0, 0), "Ranges have no jointly compatible deal");
    }
    std::vector<std::vector<int>> deal(RNG &rng) const {
        std::vector<std::vector<int>> hands(n);
        std::vector<std::discrete_distribution<size_t>> distributions;
        for (auto &range : ranges) {
            std::vector<double> w;
            for (auto h : range)
                w.push_back(h.weight);
            distributions.emplace_back(w.begin(), w.end());
        }
        bool accepted = false;
        for (int attempt = 0; attempt < 100000; ++attempt) {
            uint64_t mask = 0;
            bool ok = true;
            for (int p = 0; p < n; ++p) {
                auto h = ranges[p][distributions[p](rng)];
                uint64_t bits = (1ULL << h.a) | (1ULL << h.b);
                if (mask & bits)
                    ok = false;
                mask |= bits;
                hands[p] = {h.a, h.b, doors[p]};
            }
            if (ok) {
                accepted = true;
                break;
            }
        }
        require(accepted,
                "Range rejection sampler exhausted; rebalance heavily conflicting ranges");
        std::set<int> used(dead.begin(), dead.end());
        for (auto &h : hands)
            for (int c : h)
                used.insert(c);
        std::vector<int> deck;
        for (int c = 0; c < 52; ++c)
            if (!used.count(c))
                deck.push_back(c);
        std::shuffle(deck.begin(), deck.end(), rng);
        for (int street = 4; street <= 7; ++street)
            for (int p = 0; p < n; ++p) {
                hands[p].push_back(deck.back());
                deck.pop_back();
            }
        return hands;
    }
};
struct State {
    int street = 3, actor = 0, target = 0, bets = 0;
    bool forced = true, terminal = false;
    std::vector<bool> folded, pending;
    std::vector<int> paid, round;
    std::vector<std::vector<int>> hands;
    std::string history;
    // Counterfactual action branches share a dealt world. Cache only observable
    // feature inputs, so expensive made-hand features are reused across branches.
    mutable std::shared_ptr<std::unordered_map<std::string, std::string>> feature_cache;
    explicit State(const Spec &s, std::vector<std::vector<int>> h)
        : folded(s.n, false), pending(s.n, true), paid(s.n, s.ante), round(s.n, 0),
          hands(std::move(h)) {
        for (int p = 1; p < s.n; ++p)
            if (hands[p][2] > hands[actor][2])
                actor = p;
    }
    int active() const {
        return int(std::count(folded.begin(), folded.end(), false));
    }
    std::vector<int> board(int p) const {
        return {hands[p].begin() + 2, hands[p].begin() + std::min(street, 6)};
    }
    std::vector<std::string> legal(const Spec &s) const {
        if (terminal)
            return {};
        if (forced)
            return {"bring_in", "complete"};
        int cap = active() == 2 ? s.hu_cap : s.cap;
        if (target == 0)
            return {"check", "bet"};
        std::vector<std::string> a;
        if (round[actor] < target)
            a = {"fold", "call"};
        else
            a = {"check"};
        if (bets < cap)
            a.push_back(bets == 0 ? "complete" : "raise");
        return a;
    }
    void apply(const Spec &s, const std::string &a) {
        auto actions = legal(s);
        require(std::find(actions.begin(), actions.end(), a) != actions.end(),
                "Illegal action: " + a);
        int p = actor;
        int unit = street < 5 ? s.small : s.big;
        history += std::to_string(street) + ":" + std::to_string(p) + ":" + a + ";";
        bool increase = false;
        if (a == "fold")
            folded[p] = true;
        else if (a == "bring_in") {
            target = s.bring;
            increase = true;
        } else if (a == "complete" || a == "bet") {
            target = unit;
            ++bets;
            increase = true;
        } else if (a == "raise") {
            target += unit;
            ++bets;
            increase = true;
        }
        if (a != "fold" && a != "check") {
            paid[p] += target - round[p];
            round[p] = target;
        }
        forced = false;
        if (increase)
            for (int q = 0; q < s.n; ++q)
                pending[q] = !folded[q];
        pending[p] = false;
        if (active() == 1) {
            terminal = true;
            return;
        }
        bool any = false;
        for (int q = 0; q < s.n; ++q)
            if (!folded[q] && pending[q])
                any = true;
        if (!any) {
            if (street == 7) {
                terminal = true;
                return;
            }
            ++street;
            target = 0;
            bets = 0;
            std::fill(round.begin(), round.end(), 0);
            int first = -1;
            for (int q = 0; q < s.n; ++q)
                if (!folded[q]) {
                    pending[q] = true;
                    if (first < 0 || low_key(board(q)) < low_key(board(first)))
                        first = q;
                }
            actor = first;
            return;
        }
        do {
            actor = (actor + 1) % s.n;
        } while (folded[actor] || !pending[actor]);
    }
    std::vector<double> utility() const {
        require(terminal, "Utility requested before hand ends");
        std::vector<int> winners, best;
        for (size_t p = 0; p < hands.size(); ++p)
            if (!folded[p]) {
                auto k = active() == 1 ? std::vector<int>{} : evaluate(hands[p]);
                if (winners.empty() || k < best) {
                    best = k;
                    winners = {int(p)};
                } else if (k == best)
                    winners.push_back(int(p));
            }
        double pot = std::accumulate(paid.begin(), paid.end(), 0.0);
        std::vector<double> u;
        for (int p : paid)
            u.push_back(-double(p));
        for (int p : winners)
            u[p] += pot / winners.size();
        return u;
    }
    int visible(int p, int at) const {
        std::string marker = ":" + std::to_string(p) + ":fold;";
        auto pos = history.find(marker);
        return std::min({at, 6, pos == std::string::npos ? 8 : history[pos - 1] - '0'});
    }
    // Preserve every earlier ABSTRACT observation, rather than replacing it with
    // current hand strength. The trace prevents forgetting earlier draw/blocker
    // features or pairings. Opponents' private/future cards are never inspected.
    std::string feature_trace(int player, const std::vector<int> &dead,
                              bool exact_made = false) const {
        std::ostringstream signature;
        signature << exact_made << '|' << player << '|' << street << '|';
        for (int i = 0; i < street; ++i)
            signature << rank(hands[player][i]) << ',';
        for (size_t p = 0; p < hands.size(); ++p) {
            signature << '|';
            for (int i = 2; i < visible(int(p), street); ++i)
                signature << rank(hands[p][i]) << ',';
        }
        signature << '|';
        for (int c : dead)
            signature << rank(c) << ',';
        auto raw = signature.str();
        if (!feature_cache)
            feature_cache = std::make_shared<std::unordered_map<std::string, std::string>>();
        auto cached = feature_cache->find(raw);
        if (cached != feature_cache->end())
            return cached->second;
        auto bucket = [](int r) { return (r + 1) / 2; };
        std::ostringstream out;
        out << (exact_made ? "F2|" : "F1|");
        for (int at = 3; at <= street; ++at) {
            out << at << '[';
            uint64_t known = 0;
            for (int c : dead)
                known |= 1ULL << c;
            for (size_t p = 0; p < hands.size(); ++p) {
                std::vector<int> exposed;
                for (int i = 2; i < visible(int(p), at); ++i) {
                    exposed.push_back(hands[p][i]);
                    known |= 1ULL << hands[p][i];
                }
                auto k = low_key(exposed);
                out << p << ':' << k[0] << '/';
                for (size_t i = 1; i < k.size(); ++i)
                    out << bucket(k[i]) << ',';
                out << ';';
            }
            std::vector<int> own(hands[player].begin(), hands[player].begin() + at);
            std::array<int, 14> held{}, remaining{};
            remaining.fill(4);
            for (int c : own) {
                ++held[rank(c)];
                known |= 1ULL << c;
            }
            for (int c = 0; c < 52; ++c)
                if (known & (1ULL << c))
                    --remaining[rank(c)];
            auto made = at >= 5 ? evaluate(own) : low_key(own);
            out << "m" << made[0] << '/';
            for (size_t i = 1; i < made.size(); ++i)
                out << (exact_made && at >= 5 ? made[i] : bucket(made[i])) << ',';
            int distinct_low = 0, low_candidates = 0, wheel_candidates = 0;
            for (int r = 1; r <= 8; ++r) {
                if (held[r])
                    ++distinct_low;
                else {
                    low_candidates += remaining[r];
                    if (r <= 5)
                        wheel_candidates += remaining[r];
                }
            }
            out << "d" << distinct_low << "o" << low_candidates / 4 << "w" << wheel_candidates / 4
                << ']';
        }
        return feature_cache->emplace(std::move(raw), out.str()).first->second;
    }
    // Exact and legacy keys remain stable for old checkpoint compatibility.
    std::string key(int player, const std::string &abstraction,
                    const std::vector<int> &dead = {}) const {
        std::ostringstream out;
        out << player << '|' << history << '|';
        if (abstraction == "razz-features-v1" || abstraction == "razz-features-v2")
            return out.str() + feature_trace(player, dead, abstraction == "razz-features-v2");
        for (size_t p = 0; p < hands.size(); ++p) {
            int seen = std::min(street, 6);
            // Folded players retain exactly the cards they exposed before folding.
            int foldstreet = 8;
            std::string marker = ":" + std::to_string(p) + ":fold;";
            auto pos = history.find(marker);
            if (pos != std::string::npos)
                foldstreet = history[pos - 1] - '0';
            seen = std::min(seen, foldstreet);
            out << p << '[';
            for (int c = 2; c < seen; ++c)
                out << (abstraction == "public-rank-v1" ? rank(hands[p][c]) : hands[p][c]) << ',';
            out << ']';
        }
        std::vector<int> priv{rank(hands[player][0]), rank(hands[player][1])};
        std::sort(priv.begin(), priv.end());
        auto bucket = [&](int r) {
            return abstraction == "coarse-v1" && r >= 9 ? 9 + (r - 9) / 2 : r;
        };
        out << '|';
        if (abstraction == "exact-v1") {
            auto holes = std::vector<int>{hands[player][0], hands[player][1]};
            std::sort(holes.begin(), holes.end());
            for (int c : holes)
                out << c << ',';
            if (street == 7)
                out << hands[player][6];
        } else {
            for (int r : priv)
                out << bucket(r) << ',';
            if (street == 7)
                out << bucket(rank(hands[player][6]));
        }
        return out.str();
    }
};
inline json view(const State &st, const Spec &s, int hero, bool reveal = false) {
    json seats = json::array();
    for (int p = 0; p < s.n; ++p) {
        int foldstreet = 8;
        std::string marker = ":" + std::to_string(p) + ":fold;";
        auto pos = st.history.find(marker);
        if (pos != std::string::npos)
            foldstreet = st.history[pos - 1] - '0';
        int count = std::min(st.street, foldstreet);
        json cs = json::array();
        for (int i = 0; i < count; ++i) {
            bool public_card = i >= 2 && i < 6;
            cs.push_back((p == hero || reveal || public_card) ? json(name(st.hands[p][i]))
                                                              : json(nullptr));
        }
        seats.push_back({{"seat", p},
                         {"cards", cs},
                         {"folded", st.folded[p]},
                         {"paid", st.paid[p]},
                         {"round", st.round[p]}});
    }
    json result = {{"street", st.street},
                   {"actor", st.actor},
                   {"hero", hero},
                   {"terminal", st.terminal},
                   {"pot", std::accumulate(st.paid.begin(), st.paid.end(), 0)},
                   {"seats", seats},
                   {"actions", st.legal(s)},
                   {"history", st.history}};
    if (st.terminal)
        result["utility"] = st.utility();
    return result;
}
} // namespace razz
