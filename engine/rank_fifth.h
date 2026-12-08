#pragma once
#include "common.h"
#include "rank_kernel.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>

namespace razz {
#ifdef RAZZ_RANK_FLOAT32
using RankTableReal = float;
inline constexpr const char *rank_table_precision = "float32";
#else
using RankTableReal = double;
inline constexpr const char *rank_table_precision = "float64";
#endif
inline bool rank_table_finite(double x) {
    return std::isfinite(x) && std::abs(x) <= std::numeric_limits<RankTableReal>::max();
}
// Each recursion level owns its buffers; worker threads never share scratch state.
// Heap-owned frames remain stable when a deeper traversal grows the frame list.
struct RankTraversalFrame {
    std::vector<double> pi, own, opp, own7, opp7, river;
    std::array<std::vector<double>, 3> values;
    std::vector<size_t> choice;
};
struct RankTraversalScratch {
    std::vector<std::unique_ptr<RankTraversalFrame>> frames;
    size_t depth = 0;
};
struct RankTraversalLease {
    RankTraversalScratch &scratch;
    RankTraversalFrame &frame;
    static RankTraversalScratch &local() {
        static thread_local RankTraversalScratch scratch;
        return scratch;
    }
    static RankTraversalFrame &acquire(RankTraversalScratch &scratch) {
        if (scratch.depth == scratch.frames.size())
            scratch.frames.push_back(std::make_unique<RankTraversalFrame>());
        return *scratch.frames[scratch.depth++];
    }
    RankTraversalLease() : scratch(local()), frame(acquire(scratch)) {}
    ~RankTraversalLease() {
        --scratch.depth;
    }
    RankTraversalLease(const RankTraversalLease &) = delete;
    RankTraversalLease &operator=(const RankTraversalLease &) = delete;
};
struct RankTraversalProfile {
    uint64_t nodes = 0, terminals = 0, showdowns = 0, zero_opponent_nodes = 0,
             zero_opponent_terminals = 0, both_zero_nodes = 0, own_zero_opponent_live_nodes = 0;
    std::array<uint64_t, 3> nodes_by_street{}, terminal_rows_by_street{},
        zero_opponent_rows_by_street{};
    double terminal_seconds = 0;
    void visit(int street, bool terminal, int folded, size_t rows, bool own_live,
               bool opponent_live) {
        ++nodes;
        ++nodes_by_street[street - 5];
        if (!opponent_live) {
            ++zero_opponent_nodes;
            if (!own_live)
                ++both_zero_nodes;
        } else if (!own_live)
            ++own_zero_opponent_live_nodes;
        if (terminal) {
            ++terminals;
            terminal_rows_by_street[street - 5] += rows;
            if (folded < 0)
                ++showdowns;
            if (!opponent_live) {
                ++zero_opponent_terminals;
                zero_opponent_rows_by_street[street - 5] += rows;
            }
        }
    }
    json report() const {
        return {{"nodes", nodes},
                {"terminals", terminals},
                {"showdowns", showdowns},
                {"zero_opponent_nodes", zero_opponent_nodes},
                {"zero_opponent_terminals", zero_opponent_terminals},
                {"both_zero_nodes", both_zero_nodes},
                {"own_zero_opponent_live_nodes", own_zero_opponent_live_nodes},
                {"nodes_by_street", nodes_by_street},
                {"terminal_rows_by_street", terminal_rows_by_street},
                {"zero_opponent_rows_by_street", zero_opponent_rows_by_street},
                {"terminal_seconds", terminal_seconds}};
    }
};
struct RankFifthSpec {
    json original;
    std::array<std::vector<int>, 2> boards;
    std::array<int, 13> inventory{};
    std::array<int, 2> paid{};
    int bet, cap, street;
    std::vector<std::string> root_actions;
    std::array<std::vector<RankPrivate>, 2> holes;
    std::array<std::vector<double>, 2> prior;
    explicit RankFifthSpec(const json &j) : original(j) {
        auto game = j.value("game", std::string());
        street = game == "rank-hu-fifth-v1"     ? 5
                 : game == "rank-hu-sixth-v1"   ? 6
                 : game == "rank-hu-seventh-v1" ? 7
                                                : 0;
        require(street != 0, "Expected a heads-up fifth, sixth or seventh rank game");
        root_actions = j.value("root_actions", std::vector<std::string>{});
        require(root_actions.size() <= 12, "Root action prefix is too long");
        for (auto it = j.begin(); it != j.end(); ++it)
            require(std::set<std::string>{"game", "boards", "dead", "paid", "bet", "bet_cap",
                                          "ranges", "range_weighting", "root_actions"}
                        .count(it.key()),
                    "Unknown rank game field");
        require(j.value("range_weighting", std::string("per-physical-combination")) ==
                    "per-physical-combination",
                "Rank weights multiply each physical combination in that rank class");
        require(j.contains("boards") && j["boards"].is_array() && j["boards"].size() == 2,
                "Provide two rank boards");
        inventory.fill(4);
        for (int p = 0; p < 2; ++p) {
            require(j["boards"][p].is_array() &&
                        j["boards"][p].size() == size_t(street == 5 ? 3 : 4),
                    "Fifth needs three exposed ranks; sixth/seventh need four");
            for (auto &v : j["boards"][p]) {
                int r = native_rank(v);
                require(--inventory[r] >= 0, "Public/dead rank multiplicity exceeds four");
                boards[p].push_back(r);
            }
        }
        require(!j.contains("dead") || j["dead"].is_array(), "Dead ranks must be an array");
        for (auto &v : j.value("dead", json::array()))
            require(--inventory[native_rank(v)] >= 0, "Public/dead rank multiplicity exceeds four");
        require(std::accumulate(inventory.begin(), inventory.end(), 0) >= (street == 5 ? 8 : 6),
                "Insufficient cards for the selected late-street game");
        require(!j.contains("bet") || j["bet"].is_number_integer(), "Bet must be integer chips");
        require(!j.contains("bet_cap") || j["bet_cap"].is_number_integer(), "Cap must be integer");
        bet = j.value("bet", 8);
        cap = j.value("bet_cap", 1);
        require(bet >= 2 && bet <= 1000000 && cap >= 1 && cap <= 4,
                "Bet must be 2--1000000; cap 1--4");
        auto amounts = j.value("paid", json::array({16, 16}));
        require(amounts.is_array() && amounts.size() == 2, "Provide two contributions");
        for (int p = 0; p < 2; ++p) {
            require(amounts[p].is_number_integer(), "Contributions must be integer chips");
            paid[p] = amounts[p];
            require(paid[p] >= 0 && paid[p] <= 1000000, "Invalid contribution");
        }
        require(paid[0] + paid[1] > 0, "Starting pot must be positive");
        auto ranges = j.value("ranges", json::array({nullptr, nullptr}));
        require(ranges.is_array() && ranges.size() == 2, "Provide two rank ranges");
        for (int p = 0; p < 2; ++p) {
            std::set<std::tuple<int, int, int>> seen;
            auto add = [&](int a, int b, double w, int seventh = -1) {
                if (a > b)
                    std::swap(a, b);
                require(seen.emplace(a, b, seventh).second, "Duplicate rank holding");
                RankPrivate t(a, b, int(holes[p].size()), seventh);
                t.bind(inventory);
                require(t.ways > 0 && std::isfinite(w) && w >= 1e-12 && w <= 1e12,
                        "Invalid/unavailable rank holding or weight");
                holes[p].push_back(t);
                prior[p].push_back(w);
            };
            if (ranges[p].is_null()) {
                for (int a = 0; a < 13; ++a)
                    for (int b = a; b < 13; ++b)
                        if (inventory[a] > 0 && inventory[b] > int(a == b)) {
                            if (street == 7) {
                                for (int z = 0; z < 13; ++z)
                                    if (inventory[z] > int(a == z) + int(b == z))
                                        add(a, b, 1, z);
                            } else
                                add(a, b, 1);
                        }
            } else {
                require(ranges[p].is_array() && !ranges[p].empty() &&
                            ranges[p].size() <= size_t(street == 7 ? 1183 : 91),
                        "Too many or no private holdings");
                for (auto &e : ranges[p]) {
                    require(e.is_object() && e.contains("ranks") && e["ranks"].is_array() &&
                                e["ranks"].size() == 2,
                            "Rank entry needs two ranks");
                    for (auto it = e.begin(); it != e.end(); ++it)
                        require(it.key() == "ranks" || it.key() == "weight" ||
                                    (street == 7 && it.key() == "seventh"),
                                "Unknown rank range field");
                    add(native_rank(e["ranks"][0]), native_rank(e["ranks"][1]),
                        e.value("weight", 1.), street == 7 ? native_rank(e.at("seventh")) : -1);
                }
            }
            double total = 0;
            for (size_t h = 0; h < holes[p].size(); ++h)
                total += holes[p][h].ways * prior[p][h];
            require(total > 0 && std::isfinite(total), "Empty rank prior");
            for (double &w : prior[p])
                w /= total;
        }
    }
};
struct RankFifthSolver {
    struct Tree {
        int actor, street;
        bool terminal;
        int folded = -1;
        std::array<int, 2> paid;
        std::string history;
        std::vector<std::string> actions;
        std::vector<size_t> children;
    };
    struct Context {
        std::array<int, 2> sixth;
        int shape;
        double factor = 1;
        std::shared_ptr<RankKernel> holes, seventh;
        std::array<std::vector<double>, 2> prior7, marginal2, marginal3;
        std::array<std::vector<size_t>, 2> regret_class, representative;
        std::array<std::vector<double>, 2> regret_scale;
    };
    struct Block {
        size_t offset, weight_offset, n;
        int context;
        size_t node;
        size_t regret_offset, regret_n;
    };
    RankFifthSpec spec;
    Spec rules;
    std::array<std::vector<Tree>, 2> trees;
    std::vector<Context> contexts;
    std::shared_ptr<RankKernel> root_kernel;
    std::array<std::vector<double>, 2> root_marginal;
    std::vector<std::vector<size_t>> layout;
    std::vector<Block> blocks;
    std::vector<RankTableReal> regret, average, delta, average_weight;
    std::string update_mode = "serial";
    std::string player_updates = "simultaneous";
    int staged_player = -1;
    double staged_positive = 1, staged_negative = 1;
    void set_player_updates(const std::string &mode) {
        require(mode == "simultaneous" || mode == "alternating", "Unknown player update schedule");
        player_updates = mode;
    }
    std::vector<double> update_policy_cache;
    bool phase_timing = false;
    std::function<std::vector<double>(const Block &)> played_policy;
    std::function<void(const Block &, const std::vector<size_t> &)> response_observer;
    uint64_t iterations = 0, information_sets = 0, cells = 0, regret_cells = 0, touches = 0;
    double normalization = 0;
    std::string method;
    bool share_river_regrets;
    bool profiling = false;
    RankTraversalProfile *active_profile = nullptr;
    std::array<RankTraversalProfile, 2> training_profile;
    std::array<RankTraversalProfile, 3> evaluation_profile;
    std::array<double, 2> training_seconds{};
    std::array<double, 3> evaluation_seconds{};
    double clear_seconds = 0, validation_seconds = 0, commit_seconds = 0;
    bool iteration_profile_complete = false, evaluation_profile_complete = false;
    using Clock = std::chrono::steady_clock;
    static double since(Clock::time_point start) {
        return std::chrono::duration<double>(Clock::now() - start).count();
    }
    json profile_report() const {
        return {{"traversal_counters_collected", profiling},
                {"phase_timing", profiling || phase_timing},
                {"iteration_complete", iteration_profile_complete},
                {"evaluation_complete", evaluation_profile_complete},
                {"clear_seconds", clear_seconds},
                {"training_seconds", training_seconds},
                {"validation_seconds", validation_seconds},
                {"commit_seconds", commit_seconds},
                {"evaluation_seconds", evaluation_seconds},
                {"training", {training_profile[0].report(), training_profile[1].report()}},
                {"evaluation",
                 {evaluation_profile[0].report(), evaluation_profile[1].report(),
                  evaluation_profile[2].report()}}};
    }
    std::function<void()> check = [] {};
    int thread_count = 1;
    std::mutex budget_mutex;
    inline static thread_local bool parallel_worker = false;
    inline static thread_local uint64_t worker_touches = 0;
    void set_threads(int n) {
        require(n >= 1 && n <= 128, "Native threads must be 1--128");
        thread_count = n;
    }
    void set_update_mode(const std::string &mode, size_t memory_mb, bool plan_only = false) {
        require(mode == "serial" || mode == "parallel" || mode == "parallel_cached",
                "Unknown native update mode");
        update_mode = mode;
        std::vector<double>().swap(update_policy_cache);
        if (plan_only)
            return;
        if (mode == "parallel_cached") {
            uint64_t base = (regret_cells * 2 + cells + information_sets) * sizeof(RankTableReal);
            require(base + regret_cells * sizeof(double) <= memory_mb * 1024ULL * 1024,
                    "Cached updates exceed numeric memory budget");
            check();
            update_policy_cache.resize(regret_cells);
            check();
        }
    }
    // Workers start only after every thread has been created. Commit kernels
    // allocate nothing and perform no budget callbacks after validation passes.
    template <class F> void for_update_blocks(F function, bool check_budget = true) {
        if (thread_count == 1 || blocks.size() < 2) {
            for (size_t i = 0; i < blocks.size(); ++i) {
                if (check_budget && (i & 63) == 0)
                    check();
                function(blocks[i]);
            }
            return;
        }
        std::atomic<size_t> next{0};
        std::atomic<bool> cancel{false};
        std::exception_ptr failure;
        std::mutex failure_mutex, gate_mutex;
        std::condition_variable gate;
        bool started = false;
        std::vector<std::thread> workers;
        workers.reserve(std::min(size_t(thread_count), blocks.size()));
        auto work = [&]() {
            {
                std::unique_lock<std::mutex> lock(gate_mutex);
                gate.wait(lock, [&]() { return started; });
            }
            try {
                while (!cancel.load()) {
                    size_t begin = next.fetch_add(64);
                    if (begin >= blocks.size())
                        break;
                    if (check_budget) {
                        std::lock_guard<std::mutex> lock(budget_mutex);
                        check();
                    }
                    size_t end = std::min(begin + 64, blocks.size());
                    for (size_t i = begin; i < end; ++i)
                        function(blocks[i]);
                }
            } catch (...) {
                std::lock_guard<std::mutex> lock(failure_mutex);
                if (!failure)
                    failure = std::current_exception();
                cancel = true;
            }
        };
        try {
            for (size_t i = 0; i < std::min(size_t(thread_count), blocks.size()); ++i)
                workers.emplace_back(work);
        } catch (...) {
            cancel = true;
            {
                std::lock_guard<std::mutex> lock(gate_mutex);
                started = true;
            }
            gate.notify_all();
            for (auto &worker : workers)
                worker.join();
            throw;
        }
        {
            std::lock_guard<std::mutex> lock(gate_mutex);
            started = true;
        }
        gate.notify_all();
        for (auto &worker : workers)
            worker.join();
        if (failure)
            std::rethrow_exception(failure);
    }
    std::array<double, 3> current_group_policy(const Block &b, size_t group) const {
        size_t actions = node(b.context, b.node).actions.size(),
               base = b.regret_offset + group * actions;
        std::array<double, 3> pi{};
        double total = 0;
        for (size_t a = 0; a < actions; ++a) {
            pi[a] = std::max(0., double(regret[base + a]));
            total += pi[a];
        }
        for (size_t a = 0; a < actions; ++a)
            pi[a] = total > 0 ? pi[a] / total : 1. / actions;
        return pi;
    }
    // Contexts own disjoint staged rows; preserve serial reduction order.
    template <class F> std::vector<double> sum_contexts(size_t n, F function) {
        std::vector<double> result(n);
        if (thread_count == 1) {
            for (size_t c = 0; c < contexts.size(); ++c) {
                auto value = function(c);
                for (size_t h = 0; h < n; ++h)
                    result[h] += value[h];
            }
            return result;
        }
        require(!profiling, "Traversal profiling requires threads=1");
        std::vector<std::vector<double>> values(contexts.size());
        std::atomic<size_t> next{0};
        std::atomic<bool> cancel{false};
        std::exception_ptr failure;
        std::mutex failure_mutex;
        std::vector<std::thread> workers;
        auto work = [&]() {
            parallel_worker = true;
            try {
                while (!cancel.load()) {
                    size_t c = next.fetch_add(1);
                    if (c >= contexts.size())
                        break;
                    {
                        std::lock_guard<std::mutex> lock(budget_mutex);
                        check();
                    }
                    values[c] = function(c);
                }
            } catch (...) {
                std::lock_guard<std::mutex> lock(failure_mutex);
                if (!failure)
                    failure = std::current_exception();
                cancel = true;
            }
            parallel_worker = false;
        };
        try {
            for (size_t i = 0; i < std::min(size_t(thread_count), contexts.size()); ++i)
                workers.emplace_back(work);
        } catch (...) {
            cancel = true;
            for (auto &worker : workers)
                worker.join();
            throw;
        }
        for (auto &worker : workers)
            worker.join();
        if (failure)
            std::rethrow_exception(failure);
        for (size_t c = 0; c < contexts.size(); ++c)
            for (size_t h = 0; h < n; ++h)
                result[h] += values[c][h];
        return result;
    }
    static json rule_spec(const RankFifthSpec &s) {
        std::array<int, 13> seen{};
        json doors = json::array();
        for (auto &b : s.boards)
            doors.push_back(name(4 * b[0] + seen[b[0]]++));
        return {{"doors", doors},   {"ante", 0},        {"bring_in", 1},      {"small_bet", s.bet},
                {"big_bet", s.bet}, {"bet_cap", s.cap}, {"hu_bet_cap", s.cap}};
    }
    int root_ctx = -1;
    size_t root_node = 0;
    int root_context() const {
        return root_ctx;
    }
    State initial_state(std::vector<std::vector<int>> hands) const {
        State root(rules, std::move(hands));
        root.street = spec.street;
        root.forced = false;
        root.paid = {spec.paid[0], spec.paid[1]};
        root.actor = low_key(root.board(0)) <= low_key(root.board(1)) ? 0 : 1;
        for (auto &action : spec.root_actions) {
            root.apply(rules, action);
            require(!root.terminal && root.street == spec.street,
                    "Root prefix must stop at a live decision on the selected street");
        }
        for (int p = 0; p < 2; ++p)
            require(spec.paid[p] >= root.round[p],
                    "Committed chips are less than the current round contribution");
        // paid already includes these bets; prefix reconstructs only betting state.
        root.paid = {spec.paid[0], spec.paid[1]};
        root.history.clear();
        return root;
    }
    void initialize_late_root(size_t memory_mb, size_t max_infos, bool plan_only) {
        share_river_regrets = false;
        root_ctx = 0;
        root_kernel = spec.street == 7
                          ? std::make_shared<RankKernel>(spec.inventory, spec.holes, spec.boards)
                          : std::make_shared<RankKernel>(spec.inventory, spec.holes);
        for (int p = 0; p < 2; ++p)
            root_marginal[p] = root_kernel->masses(p, spec.prior[1 - p]);
        normalization = std::inner_product(spec.prior[0].begin(), spec.prior[0].end(),
                                           root_marginal[0].begin(), 0.);
        require(normalization > 0, "Rank ranges have no compatible joint deal");
        Context c;
        c.sixth = {spec.boards[0][3], spec.boards[1][3]};
        c.shape = 0; // Both root templates have the actual opener; river keeps that public opener.
        auto key = [](const std::vector<int> &ranks) {
            std::vector<int> cards;
            for (int x : ranks)
                cards.push_back(4 * x);
            return low_key(cards);
        };
        c.shape = key(spec.boards[0]) <= key(spec.boards[1]) ? 0 : 1;
        c.holes = root_kernel;
        if (spec.street == 7) {
            c.seventh = root_kernel;
            c.prior7 = spec.prior;
        } else {
            std::array<std::vector<RankPrivate>, 2> types;
            for (int p = 0; p < 2; ++p)
                for (size_t h = 0; h < spec.holes[p].size(); ++h) {
                    std::vector<int> pair;
                    for (int x = 0; x < 13; ++x)
                        for (int k = 0; k < spec.holes[p][h].count[x]; ++k)
                            pair.push_back(x);
                    for (int z = 0; z < 13; ++z) {
                        RankPrivate t(pair[0], pair[1], int(h), z);
                        t.bind(spec.inventory);
                        if (t.ways > 0) {
                            types[p].push_back(t);
                            c.prior7[p].push_back(spec.prior[p][h]);
                        }
                    }
                }
            c.seventh = std::make_shared<RankKernel>(spec.inventory, std::move(types), spec.boards);
        }
        for (int p = 0; p < 2; ++p) {
            c.marginal2[p] = root_marginal[p];
            c.marginal3[p] = c.seventh->masses(p, c.prior7[1 - p]);
            for (size_t h = 0; h < c.seventh->types[p].size(); ++h) {
                c.regret_class[p].push_back(h);
                c.representative[p].push_back(h);
                c.regret_scale[p].push_back(1);
            }
        }
        contexts.push_back(std::move(c));
        layout.assign(2, std::vector<size_t>(trees[0].size(), SIZE_MAX));
        size_t weights = 0;
        for (size_t id = 0; id < trees[0].size(); ++id) {
            auto &t = trees[contexts[0].shape][id];
            if (t.terminal)
                continue;
            size_t n = t.street == 7 ? contexts[0].seventh->types[t.actor].size()
                                     : spec.holes[t.actor].size();
            layout[1][id] = blocks.size();
            blocks.push_back({size_t(cells), weights, n, 0, id, size_t(regret_cells), n});
            cells += n * t.actions.size();
            regret_cells += n * t.actions.size();
            weights += n;
            information_sets += n;
        }
        if (plan_only)
            return;
        require(information_sets <= max_infos,
                "Native information-set budget exceeded before allocation");
        require((regret_cells * 2 + cells + weights) * sizeof(RankTableReal) <=
                    memory_mb * 1024ULL * 1024,
                "Late-root numeric memory budget exceeded");
        check();
        regret.resize(regret_cells);
        average.resize(cells);
        delta.resize(regret_cells);
        average_weight.resize(weights);
        check();
    }
    explicit RankFifthSolver(
        const json &j, const std::string &variant = "dcfr", size_t memory_mb = 2048,
        size_t max_infos = 20000000, std::function<void()> budget = [] {}, bool plan_only = false,
        bool share = true)
        : spec(j), rules(rule_spec(spec)), method(variant), share_river_regrets(share),
          check(std::move(budget)) {
        require(method == "cfr" || method == "dcfr", "Native method must be cfr or dcfr");
        check();
        std::array<std::vector<int>, 2> physical;
        std::array<int, 13> used{};
        for (int p = 0; p < 2; ++p) {
            physical[p] = {0, 0};
            for (int r : spec.boards[p])
                physical[p].push_back(4 * r + used[r]++);
            while (physical[p].size() < 7)
                physical[p].push_back(0);
        }
        // Betting templates use no hidden-card evaluation. Rank context selects
        // the real opener; subsequent HU turn order depends only on actions.
        for (int shape = 0; shape < 2; ++shape) {
            State root = initial_state({physical[0], physical[1]});
            auto build = [&](auto &&self, const State &st) -> size_t {
                size_t id = trees[shape].size();
                Tree t;
                t.actor = st.actor;
                t.street = st.street;
                t.terminal = st.terminal;
                t.history = st.history;
                t.actions = st.legal(rules);
                t.paid = {st.paid[0], st.paid[1]};
                for (int p = 0; p < 2; ++p)
                    if (st.folded[p])
                        t.folded = p;
                trees[shape].push_back(t);
                for (auto &a : t.actions) {
                    auto next = st;
                    next.apply(rules, a);
                    if (!next.terminal && next.street != st.street)
                        next.actor = shape;
                    size_t child = self(self, next);
                    trees[shape][id].children.push_back(child);
                }
                return id;
            };
            build(build, root);
        }
        require(trees[0].size() == trees[1].size(), "Native betting templates disagree");
        if (spec.street >= 6) {
            initialize_late_root(memory_mb, max_infos, plan_only);
            return;
        }
        root_kernel = std::make_shared<RankKernel>(spec.inventory, spec.holes);
        for (int p = 0; p < 2; ++p)
            root_marginal[p] = root_kernel->masses(p, spec.prior[1 - p]);
        for (size_t i = 0; i < spec.prior[0].size(); ++i)
            normalization += spec.prior[0][i] * root_marginal[0][i];
        require(normalization > 0, "Rank ranges have no compatible joint deal");
        int unknown = std::accumulate(spec.inventory.begin(), spec.inventory.end(), 0),
            future = unknown - 4;
        double public_mass = 0;
        for (int x = 0; x < 13; ++x)
            for (int y = 0; y < 13; ++y) {
                check();
                if (spec.inventory[x] == 0 || spec.inventory[y] <= int(x == y))
                    continue;
                auto n = spec.inventory;
                --n[x];
                --n[y];
                Context c;
                c.sixth = {x, y};
                c.factor = double(spec.inventory[x]) * (spec.inventory[y] - int(x == y)) /
                           (future * (future - 1));
                c.holes = std::make_shared<RankKernel>(n, spec.holes);
                // Removal contractions can leave a positive floating residual for
                // an impossible joint deal. Public topology uses integer cards.
                bool feasible = false;
                for (auto &a : c.holes->types[0]) {
                    if (a.ways == 0)
                        continue;
                    for (auto &b : c.holes->types[1])
                        if (b.ways > 0 && RankKernel::direct(a, b, n) > 0) {
                            feasible = true;
                            break;
                        }
                    if (feasible)
                        break;
                }
                if (!feasible)
                    continue;
                for (int p = 0; p < 2; ++p)
                    c.marginal2[p] = c.holes->masses(p, spec.prior[1 - p]);
                double mass = 0;
                for (size_t h = 0; h < spec.prior[0].size(); ++h)
                    mass += spec.prior[0][h] * c.marginal2[0][h];
                require(std::isfinite(mass) && mass > 0,
                        "Positive rank chance mass lost numerically");
                public_mass += c.factor * mass / normalization;
                auto boards = spec.boards;
                boards[0].push_back(x);
                boards[1].push_back(y);
                auto board_key = [](const std::vector<int> &ranks) {
                    std::vector<int> cards;
                    for (int r : ranks)
                        cards.push_back(4 * r);
                    return low_key(cards);
                };
                c.shape = board_key(boards[0]) <= board_key(boards[1]) ? 0 : 1;
                std::array<std::vector<RankPrivate>, 2> types;
                for (int p = 0; p < 2; ++p)
                    for (size_t h = 0; h < spec.holes[p].size(); ++h) {
                        std::vector<int> ranks;
                        for (int r = 0; r < 13; ++r)
                            for (int k = 0; k < spec.holes[p][h].count[r]; ++k)
                                ranks.push_back(r);
                        for (int z = 0; z < 13; ++z) {
                            RankPrivate t(ranks[0], ranks[1], int(h), z);
                            t.bind(n);
                            if (t.ways > 0) {
                                types[p].push_back(t);
                                c.prior7[p].push_back(spec.prior[p][h]);
                            }
                        }
                    }
                c.seventh = std::make_shared<RankKernel>(n, std::move(types), boards);
                double denominator = (future - 2) * (future - 3);
                for (int p = 0; p < 2; ++p) {
                    c.marginal3[p] = c.seventh->masses(p, c.prior7[1 - p]);
                    std::vector<double> sum(spec.holes[p].size());
                    for (size_t t = 0; t < c.seventh->types[p].size(); ++t)
                        sum[c.seventh->types[p][t].hole_index] += c.marginal3[p][t] / denominator;
                    for (size_t h = 0; h < sum.size(); ++h)
                        require(std::abs(sum[h] - c.marginal2[p][h]) <= 1e-9 * std::max(1., sum[h]),
                                "Private rank chance mass is incomplete");
                }
                // Within one public action history, three-private-rank permutations
                // have identical removal/equity vectors up to their hole factorial.
                // Their counterfactual regret updates are proportional by the fixed
                // prior[h]/divisor, independent of their own earlier action reach.
                // CFR/DCFR therefore give identical CURRENT policies from zero.
                // Average policies still retain every original private history.
                for (int p = 0; p < 2; ++p) {
                    std::map<std::array<uint8_t, 13>, size_t> classes;
                    auto &rows = c.seventh->types[p];
                    for (size_t h = 0; h < rows.size(); ++h) {
                        size_t g = c.representative[p].size();
                        if (share) {
                            auto entry = classes.emplace(rows[h].count, g);
                            g = entry.first->second;
                            if (entry.second)
                                c.representative[p].push_back(h);
                        } else
                            c.representative[p].push_back(h);
                        size_t rep = c.representative[p][g];
                        c.regret_class[p].push_back(g);
                        c.regret_scale[p].push_back((c.prior7[p][h] / rows[h].divisor) /
                                                    (c.prior7[p][rep] / rows[rep].divisor));
                    }
                }
                contexts.push_back(std::move(c));
            }
        require(std::abs(public_mass - 1) < 1e-10, "Public rank chance mass is incomplete");
        layout.assign(contexts.size() + 1, std::vector<size_t>(trees[0].size(), SIZE_MAX));
        size_t weights = 0;
        auto add = [&](int context, size_t id) {
            auto &t = trees[context < 0 ? 0 : contexts[context].shape][id];
            if (t.terminal)
                return;
            size_t n = t.street < 7 ? spec.holes[t.actor].size()
                                    : contexts[context].seventh->types[t.actor].size(),
                   rn = t.street < 7 ? n : contexts[context].representative[t.actor].size();
            layout[context + 1][id] = blocks.size();
            blocks.push_back({size_t(cells), weights, n, context, id, size_t(regret_cells), rn});
            cells += n * t.actions.size();
            regret_cells += rn * t.actions.size();
            weights += n;
            information_sets += n;
        };
        for (size_t id = 0; id < trees[0].size(); ++id)
            if (trees[0][id].street == 5)
                add(-1, id);
        for (size_t c = 0; c < contexts.size(); ++c)
            for (size_t id = 0; id < trees[0].size(); ++id)
                if (trees[contexts[c].shape][id].street >= 6)
                    add(int(c), id);
        uint64_t estimated = (regret_cells * 2 + cells + weights) * sizeof(RankTableReal);
        if (plan_only)
            return;
        require(information_sets <= max_infos,
                "Native information-set budget exceeded before allocation");
        require(estimated <= memory_mb * 1024ULL * 1024,
                "Native vector table exceeds memory budget before allocation");
        check();
        regret.resize(regret_cells);
        average.resize(cells);
        delta.resize(regret_cells);
        average_weight.resize(weights);
        check();
    }
    // A conditional sixth-street view shares immutable rank kernels with its
    // parent and allocates only the selected sixth/river subtree. Internal
    // posterior weights may be zero; unshared rows avoid zero-prior ratios.
    RankFifthSolver(const RankFifthSolver &source, size_t context, size_t root,
                    const std::array<std::vector<double>, 2> &posterior, size_t memory_mb)
        : spec(source.spec), rules(source.rules), trees(source.trees), method(source.method),
          share_river_regrets(false), check(source.check) {
        player_updates = source.player_updates;
        require(context < source.contexts.size() && root < source.trees[0].size(),
                "Invalid sixth subtree");
        root_ctx = 0;
        root_node = root;
        contexts.push_back(source.contexts[context]);
        auto &c = contexts[0];
        require(trees[c.shape][root].street == 6 && !trees[c.shape][root].terminal,
                "Sixth subtree must start at a live sixth decision");
        spec.prior = posterior;
        for (int p = 0; p < 2; ++p) {
            require(spec.prior[p].size() == spec.holes[p].size(), "Sixth posterior size mismatch");
            double z = 0;
            for (size_t h = 0; h < spec.prior[p].size(); ++h) {
                double w = spec.prior[p][h];
                require(std::isfinite(w) && w >= 0, "Invalid sixth posterior");
                z += w * c.holes->types[p][h].ways;
            }
            require(z > 0, "Empty sixth posterior");
            for (double &w : spec.prior[p])
                w /= z;
            c.prior7[p].clear();
            for (auto &t : c.seventh->types[p])
                c.prior7[p].push_back(spec.prior[p][t.hole_index]);
            c.regret_class[p].clear();
            c.representative[p].clear();
            c.regret_scale[p].clear();
            for (size_t h = 0; h < c.seventh->types[p].size(); ++h) {
                c.regret_class[p].push_back(h);
                c.representative[p].push_back(h);
                c.regret_scale[p].push_back(1);
            }
        }
        for (int p = 0; p < 2; ++p) {
            c.marginal2[p] = c.holes->masses(p, spec.prior[1 - p]);
            c.marginal3[p] = c.seventh->masses(p, c.prior7[1 - p]);
        }
        normalization = std::inner_product(spec.prior[0].begin(), spec.prior[0].end(),
                                           c.marginal2[0].begin(), 0.);
        require(normalization > 0, "Incompatible sixth posterior");
        layout.assign(2, std::vector<size_t>(trees[0].size(), SIZE_MAX));
        size_t weights = 0;
        auto add = [&](auto &&self, size_t id) -> void {
            auto &t = trees[c.shape][id];
            if (t.terminal)
                return;
            size_t n =
                t.street == 7 ? c.seventh->types[t.actor].size() : spec.holes[t.actor].size();
            layout[1][id] = blocks.size();
            blocks.push_back({size_t(cells), weights, n, 0, id, size_t(regret_cells), n});
            cells += n * t.actions.size();
            regret_cells += n * t.actions.size();
            weights += n;
            information_sets += n;
            for (size_t child : t.children)
                self(self, child);
        };
        add(add, root);
        require((regret_cells * 2 + cells + weights) * sizeof(RankTableReal) <=
                    memory_mb * 1024ULL * 1024,
                "Sixth subtree exceeds numeric memory budget");
        check();
        regret.resize(regret_cells);
        average.resize(cells);
        delta.resize(regret_cells);
        average_weight.resize(weights);
        check();
    }
    void tick() {
        if (parallel_worker) {
            if ((++worker_touches & 255) == 0) {
                std::lock_guard<std::mutex> lock(budget_mutex);
                check();
            }
        } else if ((++touches & 255) == 0)
            check();
    }
    const Tree &node(int context, size_t id) const {
        return trees[context < 0 ? 0 : contexts[context].shape][id];
    }
    const Block &block(int context, size_t id) const {
        return blocks[layout[node(context, id).street == 5 ? 0 : context + 1][id]];
    }
    const RankKernel &kernel(int context, int street) const {
        return context < 0   ? *root_kernel
               : street == 7 ? *contexts[context].seventh
                             : *contexts[context].holes;
    }
    size_t regret_group(const Block &b, size_t h) const {
        return node(b.context, b.node).street == 7
                   ? contexts[b.context].regret_class[node(b.context, b.node).actor][h]
                   : h;
    }
    size_t representative(const Block &b, size_t g) const {
        return node(b.context, b.node).street == 7
                   ? contexts[b.context].representative[node(b.context, b.node).actor][g]
                   : g;
    }
    void policy_into(const Block &b, bool mean, std::vector<double> &p) const {
        if (mean && played_policy) {
            p = played_policy(b);
            return;
        }
        auto &t = node(b.context, b.node);
        size_t a = t.actions.size();
        p.resize(b.n * a);
        for (size_t h = 0; h < b.n; ++h) {
            double total = 0;
            size_t base = mean ? b.offset + h * a : b.regret_offset + regret_group(b, h) * a;
            for (size_t k = 0; k < a; ++k) {
                double value = mean ? average[base + k] : regret[base + k];
                if (!mean && t.actor == staged_player) {
                    double next = double(regret[base + k]) + double(delta[base + k]);
                    // Match the precision and discount of an actual first-player commit.
                    value = RankTableReal(next * (next >= 0 ? staged_positive : staged_negative));
                    require(rank_table_finite(RankTableReal(value)), "Native CFR numeric overflow");
                }
                p[h * a + k] = std::max(0., value);
                total += p[h * a + k];
            }
            for (size_t k = 0; k < a; ++k)
                p[h * a + k] = total > 0 ? p[h * a + k] / total : 1. / a;
        }
    }
    std::vector<double> policy(const Block &b, bool mean) const {
        std::vector<double> p;
        policy_into(b, mean, p);
        return p;
    }
    void expand_into(const std::vector<double> &v, int context, int player,
                     std::vector<double> &r) const {
        const auto &types = contexts[context].seventh->types[player];
        r.resize(types.size());
        for (size_t h = 0; h < types.size(); ++h)
            r[h] = v[types[h].hole_index];
    }
    std::vector<double> expand(const std::vector<double> &v, int context, int player) const {
        std::vector<double> r;
        expand_into(v, context, player, r);
        return r;
    }
    void collapse_into(const std::vector<double> &v, int context, int player,
                       std::vector<double> &r) const {
        r.assign(spec.holes[player].size(), 0);
        for (size_t t = 0; t < v.size(); ++t)
            r[contexts[context].seventh->types[player][t].hole_index] += v[t];
    }
    std::vector<double> collapse(const std::vector<double> &v, int context, int player) const {
        std::vector<double> r;
        collapse_into(v, context, player, r);
        return r;
    }
    double private_denominator() const {
        int n = std::accumulate(spec.inventory.begin(), spec.inventory.end(), 0) -
                (spec.street == 5 ? 6 : 4);
        return double(n) * (n - 1);
    }
    bool has_support(const std::vector<double> &reach, int player, int context, int street) const {
        auto &types = kernel(context, street).types[player];
        for (size_t h = 0; h < reach.size(); ++h)
            if (reach[h] != 0 && types[h].ways > 0)
                return true;
        return false;
    }
    void terminal_values_into(int player, int context, const Tree &t,
                              const std::vector<double> &opp, std::vector<double> &v) {
        auto begin = active_profile ? Clock::now() : Clock::time_point{};
        kernel(context, t.street).terminal_into(player, opp, t.paid, t.folded, v);
        if (active_profile)
            active_profile->terminal_seconds += since(begin);
    }
    std::vector<double> train(int player, int context, size_t id, const std::vector<double> &own,
                              const std::vector<double> &opp, double factor, bool own_live = true,
                              bool opponent_live = true) {
        std::vector<double> result;
        train_into(player, context, id, own, opp, factor, own_live, opponent_live, result);
        return result;
    }
    void train_into(int player, int context, size_t id, const std::vector<double> &own,
                    const std::vector<double> &opp, double factor, bool own_live,
                    bool opponent_live, std::vector<double> &result) {
        tick();
        auto &t = node(context, id);
        if (active_profile)
            active_profile->visit(t.street, t.terminal, t.folded, own.size(), own_live,
                                  opponent_live);
        if (t.terminal) {
            terminal_values_into(player, context, t, opp, result);
            for (double &x : result)
                x *= factor;
            return;
        }
        auto &b = block(context, id);
        RankTraversalLease lease;
        auto &frame = lease.frame;
        auto &pi = frame.pi;
        policy_into(b, false, pi);
        size_t actions = t.actions.size();
        auto &values = frame.values;
        result.assign(own.size(), 0);
        for (size_t a = 0; a < actions; ++a) {
            // Only the acting player's reach changes; the other input stays borrowed.
            auto &next_own = frame.own;
            auto &next_opp = frame.opp;
            if (t.actor == player)
                next_own.assign(own.begin(), own.end());
            else
                next_opp.assign(opp.begin(), opp.end());
            const auto &child_own = t.actor == player ? next_own : own;
            const auto &child_opp = t.actor == player ? opp : next_opp;
            bool next_own_live = own_live, next_opponent_live = opponent_live;
            if (t.actor == player) {
                if (profiling)
                    next_own_live = false;
                for (size_t h = 0; h < own.size(); ++h) {
                    next_own[h] *= pi[h * actions + a];
                    if (profiling && next_own[h] != 0 &&
                        kernel(context, t.street).types[player][h].ways > 0)
                        next_own_live = true;
                }
            } else {
                if (profiling)
                    next_opponent_live = false;
                for (size_t h = 0; h < opp.size(); ++h) {
                    next_opp[h] *= pi[h * actions + a];
                    if (profiling && next_opp[h] != 0 &&
                        kernel(context, t.street).types[1 - player][h].ways > 0)
                        next_opponent_live = true;
                }
            }
            size_t child = t.children[a];
            auto &v = values[a];
            if (t.street == 5 && node(context, child).street == 6) {
                v = sum_contexts(own.size(), [&](size_t c) {
                    return train(player, int(c), child, child_own, child_opp,
                                 factor * contexts[c].factor,
                                 profiling ? has_support(child_own, player, int(c), 6) : true,
                                 profiling ? has_support(child_opp, 1 - player, int(c), 6) : true);
                });
            } else if (t.street == 6 && node(context, child).street == 7) {
                expand_into(child_own, context, player, frame.own7);
                expand_into(child_opp, context, 1 - player, frame.opp7);
                train_into(player, context, child, frame.own7, frame.opp7,
                           factor / private_denominator(),
                           profiling ? has_support(frame.own7, player, context, 7) : true,
                           profiling ? has_support(frame.opp7, 1 - player, context, 7) : true,
                           frame.river);
                collapse_into(frame.river, context, player, v);
            } else
                train_into(player, context, child, child_own, child_opp, factor, next_own_live,
                           next_opponent_live, v);
            for (size_t h = 0; h < result.size(); ++h)
                result[h] += v[h] * (t.actor == player ? pi[h * actions + a] : 1.);
        }
        if (t.actor == player) {
            auto &marginal = context < 0 ? root_marginal[player]
                                         : (t.street == 7 ? contexts[context].marginal3[player]
                                                          : contexts[context].marginal2[player]);
            auto &prior = t.street == 7 ? contexts[context].prior7[player] : spec.prior[player];
            for (size_t h = 0; h < b.n; ++h) {
                average_weight[b.weight_offset + h] = factor * marginal[h] * own[h];
                size_t g = regret_group(b, h);
                if (representative(b, g) == h)
                    for (size_t a = 0; a < actions; ++a)
                        delta[b.regret_offset + g * actions + a] =
                            prior[h] * (values[a][h] - result[h]);
            }
        }
    }
    void clear_staged() {
        if (update_mode == "serial") {
            std::fill(delta.begin(), delta.end(), 0);
            std::fill(average_weight.begin(), average_weight.end(), 0);
        } else
            for_update_blocks([&](const Block &b) {
                size_t actions = node(b.context, b.node).actions.size();
                std::fill(delta.begin() + b.regret_offset,
                          delta.begin() + b.regret_offset + b.regret_n * actions, 0);
                std::fill(average_weight.begin() + b.weight_offset,
                          average_weight.begin() + b.weight_offset + b.n, 0);
            });
    }
    void iteration() {
        require(!played_policy, "Read-only played policy cannot train");
        bool timed = profiling || phase_timing;
        auto phase = timed ? Clock::now() : Clock::time_point{};
        if (profiling)
            training_profile = {};
        if (timed) {
            training_seconds = {};
            iteration_profile_complete = false;
        }
        clear_staged();
        if (timed)
            clear_seconds = since(phase);
        const double t = double(iterations + 1), power = std::pow(t, 1.5);
        staged_positive = method == "dcfr" ? power / (power + 1) : 1;
        staged_negative = method == "dcfr" ? .5 : 1;
        try {
            for (int p = 0; p < 2; ++p) {
                // The second traversal sees P0's staged update. Persistent tables
                // remain untouched until both traversals and validation succeed.
                staged_player = player_updates == "alternating" && p == 1 ? 0 : -1;
                active_profile = profiling ? &training_profile[p] : nullptr;
                if (timed)
                    phase = Clock::now();
                train(p, root_context(), root_node, spec.prior[p], spec.prior[1 - p],
                      1 / normalization);
                if (timed)
                    training_seconds[p] = since(phase);
            }
        } catch (...) {
            staged_player = -1;
            active_profile = nullptr;
            throw;
        }
        staged_player = -1;
        active_profile = nullptr;
        commit_staged();
    }
    // Validate every candidate update before publishing any persistent cell.
    void commit_staged() {
        require(!played_policy, "Read-only played policy cannot train");
        check();
        bool timed = profiling || phase_timing;
        auto phase = timed ? Clock::now() : Clock::time_point{};
        double t = double(iterations + 1),
               positive = method == "dcfr" ? std::pow(t, 1.5) / (std::pow(t, 1.5) + 1) : 1,
               negative = method == "dcfr" ? .5 : 1,
               averaging = method == "dcfr" ? std::pow(t / (t + 1), 2) : 1;
        if (update_mode == "serial") {
            for (auto &b : blocks) {
                size_t actions = node(b.context, b.node).actions.size();
                auto pi = policy(b, false);
                for (size_t h = 0; h < b.n; ++h)
                    for (size_t a = 0; a < actions; ++a) {
                        size_t k = b.offset + h * actions + a;
                        require(rank_table_finite(average[k] + average_weight[b.weight_offset + h] *
                                                                   pi[h * actions + a]),
                                "Native CFR numeric overflow");
                    }
                for (size_t k = b.regret_offset; k < b.regret_offset + b.regret_n * actions; ++k)
                    require(rank_table_finite(double(regret[k]) + double(delta[k])),
                            "Native CFR numeric overflow");
            }
        } else {
            bool cached = update_mode == "parallel_cached";
            for_update_blocks([&](const Block &b) {
                size_t actions = node(b.context, b.node).actions.size();
                for (size_t g = 0; g < b.regret_n; ++g) {
                    auto pi = cached ? current_group_policy(b, g) : std::array<double, 3>{};
                    for (size_t a = 0; a < actions; ++a) {
                        size_t k = b.regret_offset + g * actions + a;
                        require(rank_table_finite(double(regret[k]) + double(delta[k])),
                                "Native CFR numeric overflow");
                        if (cached)
                            update_policy_cache[k] = pi[a];
                    }
                }
                for (size_t h = 0; h < b.n; ++h) {
                    size_t g = regret_group(b, h);
                    auto local = cached ? std::array<double, 3>{} : current_group_policy(b, g);
                    const double *pi =
                        cached ? update_policy_cache.data() + b.regret_offset + g * actions
                               : local.data();
                    for (size_t a = 0; a < actions; ++a) {
                        size_t k = b.offset + h * actions + a;
                        require(rank_table_finite(average[k] +
                                                  average_weight[b.weight_offset + h] * pi[a]),
                                "Native CFR numeric overflow");
                    }
                }
            });
        }
        if (timed) {
            validation_seconds = since(phase);
            phase = Clock::now();
        }
        if (update_mode == "serial") {
            for (auto &b : blocks) {
                size_t actions = node(b.context, b.node).actions.size();
                auto pi = policy(b, false);
                for (size_t h = 0; h < b.n; ++h)
                    for (size_t a = 0; a < actions; ++a) {
                        size_t k = b.offset + h * actions + a;
                        average[k] = averaging * (average[k] + average_weight[b.weight_offset + h] *
                                                                   pi[h * actions + a]);
                    }
                for (size_t k = b.regret_offset; k < b.regret_offset + b.regret_n * actions; ++k) {
                    double r = double(regret[k]) + double(delta[k]);
                    regret[k] = r * (r >= 0 ? positive : negative);
                }
            }
        } else {
            bool cached = update_mode == "parallel_cached";
            for_update_blocks(
                [&](const Block &b) {
                    size_t actions = node(b.context, b.node).actions.size();
                    for (size_t h = 0; h < b.n; ++h) {
                        size_t g = regret_group(b, h);
                        auto local = cached ? std::array<double, 3>{} : current_group_policy(b, g);
                        const double *pi =
                            cached ? update_policy_cache.data() + b.regret_offset + g * actions
                                   : local.data();
                        for (size_t a = 0; a < actions; ++a) {
                            size_t k = b.offset + h * actions + a;
                            average[k] = averaging *
                                         (average[k] + average_weight[b.weight_offset + h] * pi[a]);
                        }
                    }
                    for (size_t k = b.regret_offset; k < b.regret_offset + b.regret_n * actions;
                         ++k) {
                        double r = double(regret[k]) + double(delta[k]);
                        regret[k] = r * (r >= 0 ? positive : negative);
                    }
                },
                false);
        }
        ++iterations;
        if (timed) {
            commit_seconds = since(phase);
            iteration_profile_complete = true;
        }
    }
    std::vector<double> evaluate(int player, int context, size_t id, const std::vector<double> &opp,
                                 double factor, bool response, bool opponent_live = true) {
        std::vector<double> result;
        evaluate_into(player, context, id, opp, factor, response, opponent_live, result);
        return result;
    }
    void evaluate_into(int player, int context, size_t id, const std::vector<double> &opp,
                       double factor, bool response, bool opponent_live,
                       std::vector<double> &result) {
        tick();
        auto &t = node(context, id);
        if (active_profile)
            active_profile->visit(t.street, t.terminal, t.folded,
                                  kernel(context, t.street).types[player].size(), true,
                                  opponent_live);
        if (t.terminal) {
            terminal_values_into(player, context, t, opp, result);
            for (double &x : result)
                x *= factor;
            return;
        }
        auto &b = block(context, id);
        RankTraversalLease lease;
        auto &frame = lease.frame;
        auto &pi = frame.pi;
        policy_into(b, true, pi);
        size_t actions = t.actions.size();
        size_t n = kernel(context, t.street).types[player].size();
        result.assign(n,
                      response && t.actor == player ? -std::numeric_limits<double>::infinity() : 0);
        auto &choice = frame.choice;
        choice.assign(response_observer && response && t.actor == player ? n : 0, 0);
        for (size_t a = 0; a < actions; ++a) {
            auto &next = frame.opp;
            if (t.actor != player)
                next.assign(opp.begin(), opp.end());
            const auto &child_opp = t.actor != player ? next : opp;
            bool next_live = opponent_live;
            if (t.actor != player) {
                if (profiling)
                    next_live = false;
                for (size_t h = 0; h < opp.size(); ++h) {
                    next[h] *= pi[h * actions + a];
                    if (profiling && next[h] != 0 &&
                        kernel(context, t.street).types[1 - player][h].ways > 0)
                        next_live = true;
                }
            }
            size_t child = t.children[a];
            auto &v = frame.values[0];
            if (t.street == 5 && node(context, child).street == 6) {
                v = sum_contexts(n, [&](size_t c) {
                    return evaluate(
                        player, int(c), child, child_opp, factor * contexts[c].factor, response,
                        profiling ? has_support(child_opp, 1 - player, int(c), 6) : true);
                });
            } else if (t.street == 6 && node(context, child).street == 7) {
                expand_into(child_opp, context, 1 - player, frame.opp7);
                evaluate_into(player, context, child, frame.opp7, factor / private_denominator(),
                              response,
                              profiling ? has_support(frame.opp7, 1 - player, context, 7) : true,
                              frame.river);
                collapse_into(frame.river, context, player, v);
            } else
                evaluate_into(player, context, child, child_opp, factor, response, next_live, v);
            for (size_t h = 0; h < n; ++h) {
                if (t.actor == player && response) {
                    if (v[h] > result[h]) {
                        result[h] = v[h];
                        if (!choice.empty())
                            choice[h] = a;
                    }
                } else
                    result[h] += v[h] * (t.actor == player ? pi[h * actions + a] : 1.);
            }
        }
        if (!choice.empty())
            response_observer(b, choice);
    }
    json quality() {
        bool timed = profiling || phase_timing;
        if (timed) {
            evaluation_profile = {};
            evaluation_seconds = {};
            evaluation_profile_complete = false;
        }
        auto run = [&](int index, int player, bool response) {
            active_profile = profiling ? &evaluation_profile[index] : nullptr;
            auto begin = timed ? Clock::now() : Clock::time_point{};
            auto v = evaluate(player, root_context(), root_node, spec.prior[1 - player],
                              1 / normalization, response);
            if (timed)
                evaluation_seconds[index] = since(begin);
            active_profile = nullptr;
            return v;
        };
        auto v = run(0, 0, false);
        double value = std::inner_product(v.begin(), v.end(), spec.prior[0].begin(), 0.);
        std::array<double, 2> br{};
        for (int p = 0; p < 2; ++p) {
            auto u = run(p + 1, p, true);
            br[p] = std::inner_product(u.begin(), u.end(), spec.prior[p].begin(), 0.);
        }
        if (timed)
            evaluation_profile_complete = true;
        double gap = std::max(0., (br[0] + br[1]) / 2);
        return {{"value_seat0", value},
                {"best_response_values", br},
                {"exploitability_chips", gap},
                {"exploitability_mbb", 1000 * gap / spec.bet},
                {"exploitability_percent_starting_pot", 100 * gap / (spec.paid[0] + spec.paid[1])},
                {"starting_pot_chips", spec.paid[0] + spec.paid[1]},
                {"big_bet_chips", spec.bet},
                {"scope", "Complete specified rank-exchangeable conditional HU fifth-to-seventh "
                          "game; exact public/private rank chance and information-respecting best "
                          "responses, floating point, no full-hand claim"}};
    }
    json summary() {
        uint64_t cache = update_mode == "parallel_cached" ? regret_cells * sizeof(double) : 0;
        return {{"update_mode", update_mode},
                {"player_updates", player_updates},
                {"update_cache_bytes", cache},
                {"threads", thread_count},
                {"precision", rank_table_precision},
                {"game", spec.original.at("game")},
                {"root_street", spec.street},
                {"method", method},
                {"iterations", iterations},
                {"range_sizes", {spec.holes[0].size(), spec.holes[1].size()}},
                {"public_rank_contexts", contexts.size()},
                {"information_sets", information_sets},
                {"numeric_table_bytes",
                 (regret_cells * 2 + cells + information_sets) * sizeof(RankTableReal) + cache},
                {"unshared_numeric_table_bytes",
                 (cells * 3 + information_sets) * sizeof(RankTableReal) +
                     (update_mode == "parallel_cached" ? cells * sizeof(double) : 0)},
                {"regret_action_cells", regret_cells},
                {"share_river_regrets", share_river_regrets},
                {"joint_worlds_materialized", 0},
                {"root_joint_normalization", normalization},
                {"spot", spec.original}};
    }
    std::vector<double> expanded_regret(const Block &b) const {
        auto &t = node(b.context, b.node);
        size_t a = t.actions.size();
        std::vector<double> r(b.n * a);
        for (size_t h = 0; h < b.n; ++h) {
            size_t g = regret_group(b, h);
            double scale = t.street == 7 ? contexts[b.context].regret_scale[t.actor][h] : 1;
            for (size_t k = 0; k < a; ++k)
                r[h * a + k] = scale * regret[b.regret_offset + g * a + k];
        }
        return r;
    }
    json strategy() const {
        json rows = json::array();
        for (auto &b : blocks) {
            auto &t = node(b.context, b.node);
            json r = {
                {"street", t.street},
                {"actor", t.actor},
                {"history", t.history},
                {"actions", t.actions},
                {"probabilities", policy(b, true)},
                {"regret", expanded_regret(b)},
                {"sum", std::vector<double>(average.begin() + b.offset,
                                            average.begin() + b.offset + b.n * t.actions.size())},
                {"private", json::array()}};
            if (b.context >= 0)
                r["sixth_ranks"] = {native_rank_name(contexts[b.context].sixth[0]),
                                    native_rank_name(contexts[b.context].sixth[1])};
            for (auto &type : kernel(b.context, t.street).types[t.actor]) {
                json ranks = json::array();
                for (int q = 0; q < 13; ++q)
                    for (int k = 0; k < type.count[q]; ++k)
                        ranks.push_back(native_rank_name(q));
                r["private"].push_back(
                    {{"ranks", ranks},
                     {"hole_index", type.hole_index},
                     {"seventh",
                      type.seventh >= 0 ? json(native_rank_name(type.seventh)) : json(nullptr)}});
            }
            rows.push_back(std::move(r));
        }
        return rows;
    }
};
} // namespace razz
