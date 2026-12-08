#pragma once
#include "hand_classes.h"
#include "rank_checkpoint.h"
#include "session.h"

namespace razz {
// Practice loads only normalized integer policies and coverage bits. A pack's
// actual played profile is re-evaluated, rather than inheriting a source gap.
struct RankPracticePack {
    static constexpr uint32_t denominator = 65535;
    std::unique_ptr<RankFifthSolver> owned_solver;
    RankFifthSolver *solver;
    const std::vector<uint8_t> *external_coverage = nullptr;
    std::vector<uint16_t> weights;
    std::vector<uint8_t> coverage;
    json measured, source_quality;
    double target = .01, grading_target = .01, max_probability_error = 0;
    std::string title, range_note;
    std::array<std::vector<int>, 2> boards;
    std::vector<int> dead;
    std::set<int> known;
    std::array<std::array<int, 169>, 2> hole_index;
    std::array<std::array<int, 2197>, 2> triple_index;
    std::array<int, 169> context_index;
    std::array<std::unordered_map<std::string, size_t>, 2> nodes;
    std::array<std::vector<std::vector<int>>, 2> river_index;

    RankPracticePack(const json &spot, const std::string &method, bool share, size_t memory,
                     std::function<void()> check)
        : owned_solver(std::make_unique<RankFifthSolver>(spot, method, memory, 200000000, check,
                                                         true, share)),
          solver(owned_solver.get()) {
        require(solver->information_sets <= 200000000, "Practice pack information budget exceeded");
        require((solver->cells - solver->information_sets) * 2 +
                        (solver->information_sets + 7) / 8 <=
                    memory * 1024ULL * 1024,
                "Practice policy exceeds memory budget");
    }
    explicit RankPracticePack(RankFifthSolver &existing) : solver(&existing) {}
    RankPracticePack(const RankPracticePack &) = delete;
    RankPracticePack &operator=(const RankPracticePack &) = delete;
    bool covered(const RankFifthSolver::Block &b, size_t h) const {
        if (!owned_solver && !solver->average.empty()) {
            size_t actions = solver->node(b.context, b.node).actions.size();
            double mass = 0;
            for (size_t a = 0; a < actions; ++a)
                mass += solver->average[b.offset + h * actions + a];
            return mass > 0;
        }
        const auto &bits = external_coverage ? *external_coverage : coverage;
        size_t bit = b.weight_offset + h;
        return bits[bit / 8] & (1u << (bit % 8));
    }
    static std::vector<double> decode(const RankFifthSolver &s, const RankFifthSolver::Block &b,
                                      const std::vector<uint16_t> &w) {
        size_t actions = s.node(b.context, b.node).actions.size(),
               base = b.offset - b.weight_offset;
        std::vector<double> v(b.n * actions);
        for (size_t h = 0; h < b.n; ++h) {
            uint32_t sum = 0;
            for (size_t a = 0; a + 1 < actions; ++a) {
                uint16_t q = w[base + h * (actions - 1) + a];
                sum += q;
                v[h * actions + a] = double(q) / denominator;
            }
            require(sum <= denominator, "Practice row is not normalized");
            v[(h + 1) * actions - 1] = double(denominator - sum) / denominator;
        }
        return v;
    }
    std::vector<double> mean(const RankFifthSolver::Block &b) const {
        return owned_solver ? decode(*solver, b, weights) : solver->policy(b, true);
    }
    void prepare() {
        if (owned_solver)
            solver->played_policy = [this](const auto &b) { return mean(b); };
        for (int p = 0; p < 2; ++p) {
            boards[p].push_back(solver->rules.doors[p]);
            known.insert(boards[p][0]);
            hole_index[p].fill(-1);
            triple_index[p].fill(-1);
        }
        auto take = [&](int r) {
            for (int u = 0; u < 4; ++u)
                if (!known.count(4 * r + u)) {
                    known.insert(4 * r + u);
                    return 4 * r + u;
                }
            throw std::runtime_error("Invalid pack rank stock");
        };
        for (int at = 1; at < int(solver->spec.boards[0].size()); ++at)
            for (int p = 0; p < 2; ++p)
                boards[p].push_back(take(solver->spec.boards[p][at]));
        for (auto &v : solver->spec.original.value("dead", json::array()))
            dead.push_back(take(native_rank(v)));
        for (int p = 0; p < 2; ++p)
            for (size_t h = 0; h < solver->spec.holes[p].size(); ++h) {
                auto &type = solver->spec.holes[p][h];
                auto r = type.hole_ranks();
                hole_index[p][r[0] * 13 + r[1]] = int(h);
                if (type.seventh >= 0)
                    triple_index[p][(r[0] * 13 + r[1]) * 13 + type.seventh] = int(h);
            }
        for (int shape = 0; shape < 2; ++shape)
            for (size_t n = 0; n < solver->trees[shape].size(); ++n)
                nodes[shape].emplace(solver->trees[shape][n].history, n);
        context_index.fill(-1);
        for (size_t c = 0; c < solver->contexts.size(); ++c) {
            auto &ctx = solver->contexts[c];
            context_index[13 * ctx.sixth[0] + ctx.sixth[1]] = int(c);
            for (int p = 0; p < 2; ++p) {
                std::vector<int> index(solver->spec.holes[p].size() * 13, -1);
                for (size_t h = 0; h < ctx.seventh->types[p].size(); ++h) {
                    auto &t = ctx.seventh->types[p][h];
                    index[t.hole_index * 13 + t.seventh] = int(h);
                }
                river_index[p].push_back(std::move(index));
            }
        }
    }
    State root(std::vector<std::vector<int>> hands) const {
        return solver->initial_state(std::move(hands));
    }
    State deal(RNG &random) const {
        std::array<size_t, 2> h;
        std::vector<double> w;
        for (size_t k = 0; k < solver->spec.holes[0].size(); ++k)
            w.push_back(solver->spec.prior[0][k] * solver->root_marginal[0][k]);
        h[0] = std::discrete_distribution<size_t>(w.begin(), w.end())(random);
        w.clear();
        for (size_t k = 0; k < solver->spec.holes[1].size(); ++k)
            w.push_back(solver->spec.prior[1][k] * RankKernel::direct(solver->spec.holes[0][h[0]],
                                                                      solver->spec.holes[1][k],
                                                                      solver->spec.inventory));
        h[1] = std::discrete_distribution<size_t>(w.begin(), w.end())(random);
        auto used = known;
        std::vector<std::vector<int>> hands(2, std::vector<int>(7, -1));
        auto take = [&](int r) {
            std::vector<int> available;
            for (int u = 0; u < 4; ++u)
                if (!used.count(4 * r + u))
                    available.push_back(4 * r + u);
            require(!available.empty(), "Invalid sampled private ranks");
            int c =
                available[std::uniform_int_distribution<size_t>(0, available.size() - 1)(random)];
            used.insert(c);
            return c;
        };
        for (int p = 0; p < 2; ++p) {
            std::copy(boards[p].begin(), boards[p].end(), hands[p].begin() + 2);
            auto &type = solver->spec.holes[p][h[p]];
            auto pair = type.hole_ranks();
            hands[p][0] = take(pair[0]);
            hands[p][1] = take(pair[1]);
            if (hands[p][0] > hands[p][1])
                std::swap(hands[p][0], hands[p][1]);
            if (type.seventh >= 0)
                hands[p][6] = take(type.seventh);
        }
        std::vector<int> deck;
        for (int c = 0; c < 52; ++c)
            if (!used.count(c))
                deck.push_back(c);
        std::shuffle(deck.begin(), deck.end(), random);
        for (int at = solver->spec.street == 5 ? 5 : solver->spec.street == 6 ? 6 : 7; at < 7; ++at)
            for (int p = 0; p < 2; ++p) {
                hands[p][at] = deck.back();
                deck.pop_back();
            }
        return root(std::move(hands));
    }
    int holding(const State &st, int p) const {
        int a = st.hands[p][0] / 4, b = st.hands[p][1] / 4;
        if (a > b)
            std::swap(a, b);
        int h = solver->spec.street == 7 ? triple_index[p][(13 * a + b) * 13 + st.hands[p][6] / 4]
                                         : hole_index[p][13 * a + b];
        require(h >= 0, "Private holding outside practice range");
        return h;
    }
    std::pair<int, size_t> location(const State &st) const {
        int ctx =
            st.street < 6 ? -1 : context_index[13 * (st.hands[0][5] / 4) + st.hands[1][5] / 4];
        require(st.street < 6 || ctx >= 0, "Impossible public sixth ranks");
        int shape = ctx < 0 ? 0 : solver->contexts[ctx].shape;
        auto it = nodes[shape].find(st.history);
        require(it != nodes[shape].end(), "Unknown practice history");
        auto &t = solver->node(ctx, it->second);
        require(t.street == st.street && t.actor == st.actor && t.terminal == st.terminal,
                "Practice state differs from policy tree");
        return {ctx, it->second};
    }
    size_t row(const State &st, int p, int ctx) const {
        int h = holding(st, p);
        if (st.street < 7 || solver->spec.street == 7)
            return size_t(h);
        int r = river_index[p][ctx][h * 13 + st.hands[p][6] / 4];
        require(r >= 0, "Impossible private seventh rank");
        return size_t(r);
    }
    State restore_state(const json &j) const {
        require(j.at("game") == "rank-trainer-pack-v1", "Wrong practice session game");
        auto hands = j.at("hands").get<std::vector<std::vector<int>>>();
        require(hands.size() == 2, "Invalid practice hands");
        std::set<int> seen(dead.begin(), dead.end());
        for (int p = 0; p < 2; ++p) {
            require(hands[p].size() == 7, "Practice hand needs seven cards");
            for (int c : hands[p])
                require(c >= 0 && c < 52 && seen.insert(c).second, "Duplicate/dead practice card");
            for (int k = 0; k < int(boards[p].size()); ++k)
                require(hands[p][k + 2] == boards[p][k], "Practice board changed");
        }
        auto st = root(std::move(hands));
        for (int p = 0; p < 2; ++p)
            holding(st, p);
        for (auto [p, a] : events(j.at("history"))) {
            require(!st.terminal && st.actor == p, "Invalid practice actor order");
            st.apply(solver->rules, a);
        }
        require(st.history == j.at("history"), "Practice street/history mismatch");
        location(st);
        return st;
    }
    json row_policy(int ctx, size_t id, size_t h) const {
        auto &b = solver->block(ctx, id);
        auto &t = solver->node(ctx, id);
        size_t a = t.actions.size();
        auto all = mean(b);
        std::vector<double> pi(all.begin() + h * a, all.begin() + (h + 1) * a);
        return {{"actions", t.actions},
                {"probabilities", pi},
                {"covered", covered(b, h)},
                {"graded", false},
                {"visits", 0},
                {"average_samples", solver->iterations},
                {"average_effective_samples", nullptr},
                {"source", "native-pack-average"}};
    }
    json policy(const State &st) const {
        if (st.terminal)
            return nullptr;
        auto [ctx, id] = location(st);
        return row_policy(ctx, id, row(st, st.actor, ctx));
    }
    std::string act(const State &st, RNG &random) const {
        auto p = policy(st);
        auto v = p["probabilities"].get<std::vector<double>>();
        return p["actions"][std::discrete_distribution<size_t>(v.begin(), v.end())(random)];
    }
    json quality() const {
        auto q = measured;
        double tolerance = (solver->spec.paid[0] + solver->spec.paid[1]) * target;
        q["exploitability"] = q["exploitability_chips"];
        q["tolerance"] = tolerance;
        q["meets_tolerance"] = q["exploitability_chips"].get<double>() <= tolerance;
        q["grading_tolerance"] = grading_target * (solver->spec.paid[0] + solver->spec.paid[1]);
        q["meets_grading_tolerance"] =
            q["exploitability_chips"].get<double>() <= q["grading_tolerance"].get<double>();
        q["label"] = "Conditional strategy: exact played-policy gap " +
                     std::to_string(q["exploitability_percent_starting_pot"].get<double>()) +
                     "% of starting pot. Local advice guards apply.";
        return q;
    }
    json metadata() const {
        return {{"native_format", "rank-trainer-pack-v1"},
                {"game", solver->spec.original.at("game")},
                {"practice_pack", true},
                {"read_only", true},
                {"title", title},
                {"range_note", range_note},
                {"spot", solver->spec.original},
                {"seed", 0},
                {"method", solver->method},
                {"iterations", solver->iterations},
                {"information_sets", solver->information_sets},
                {"abstraction", "rank-native-exact-observations"},
                {"quality", quality()},
                {"policy_bytes", weights.size() * 2 + coverage.size()},
                {"probability_denominator", denominator}};
    }
    std::vector<double> after_action(int hero, int ctx, size_t id, size_t a,
                                     const std::vector<double> &opp, bool response) {
        auto &t = solver->node(ctx, id);
        size_t child = t.children[a];
        auto &next = solver->node(ctx, child);
        if (t.street == 5 && next.street == 6)
            return solver->sum_contexts(solver->spec.holes[hero].size(), [&](size_t c) {
                return solver->evaluate(hero, int(c), child, opp, solver->contexts[c].factor,
                                        response);
            });
        if (t.street == 6 && next.street == 7)
            return solver->collapse(solver->evaluate(hero, ctx, child,
                                                     solver->expand(opp, ctx, 1 - hero),
                                                     1 / solver->private_denominator(), response),
                                    ctx, hero);
        return solver->evaluate(hero, ctx, child, opp, 1, response);
    }
    json advice(const State &st, int hero) {
        require(!st.terminal && st.actor == hero, "Advice requires a hero decision");
        auto where = location(st);
        int ctx = where.first;
        size_t id = where.second;
        return advice_at(hero, ctx, id, row(st, hero, ctx));
    }
    json advice_at(int hero, int ctx, size_t id, size_t observed_row) {
        int replay_ctx = solver->root_context();
        size_t replay_id = solver->root_node;
        const int street = solver->node(ctx, id).street;
        auto opp = solver->spec.prior[1 - hero];
        bool expanded = solver->spec.street == 7;
        auto &current = solver->kernel(ctx, street);
        auto &own_type = current.types[hero][observed_row];
        auto &other_holes = ctx < 0 ? solver->root_kernel->types[1 - hero]
                                    : solver->contexts[ctx].holes->types[1 - hero];
        for (size_t k = 0; k < opp.size(); ++k)
            if (RankKernel::direct(own_type, other_holes[k], current.inventory) == 0)
                opp[k] = 0;
        auto normalize = [&]() {
            double z = std::accumulate(opp.begin(), opp.end(), 0.);
            require(z > 0 && std::isfinite(z),
                    "Observation has zero probability against saved opponent");
            for (double &v : opp)
                v /= z;
        };
        auto expand = [&]() {
            opp = solver->expand(opp, ctx, 1 - hero);
            for (size_t k = 0; k < opp.size(); ++k)
                if (RankKernel::direct(own_type, current.types[1 - hero][k], current.inventory) ==
                    0)
                    opp[k] = 0;
            expanded = true;
            normalize();
        };
        normalize();
        for (auto [p, a] : events(solver->node(ctx, id).history)) {
            if (solver->node(replay_ctx, replay_id).street == 7 && !expanded) {
                expand();
            }
            int c = replay_ctx;
            size_t n = replay_id;
            auto &t = solver->node(c, n);
            size_t action =
                size_t(std::find(t.actions.begin(), t.actions.end(), a) - t.actions.begin());
            require(action < t.actions.size(), "Invalid practice history action");
            if (p != hero) {
                auto pi = mean(solver->block(c, n));
                for (size_t h = 0; h < opp.size(); ++h)
                    opp[h] *= pi[h * t.actions.size() + action];
                normalize();
            }
            require(t.actor == p, "Invalid decision probe actor order");
            size_t child = t.children[action];
            if (t.street == 5 && solver->node(c, child).street == 6)
                replay_ctx = ctx;
            replay_id = child;
        }
        if (street == 7 && !expanded)
            expand();
        size_t h = observed_row;
        auto masses = solver->kernel(ctx, street).masses(hero, opp);
        double mass = masses[h];
        require(mass > 0 && std::isfinite(mass),
                "Observation has zero probability against saved opponent");
        auto pi = row_policy(ctx, id, h);
        auto probabilities = pi["probabilities"].get<std::vector<double>>();
        auto &t = solver->node(ctx, id);
        std::vector<double> values;
        double profile = 0;
        for (size_t a = 0; a < t.actions.size(); ++a) {
            double v = after_action(hero, ctx, id, a, opp, false)[h] / mass;
            values.push_back(v);
            profile += probabilities[a] * v;
        }
        double best = *std::max_element(values.begin(), values.end()),
               br = solver->evaluate(hero, ctx, id, opp, 1, true)[h] / mass,
               local = std::max(0., br - profile),
               tolerance = grading_target * (solver->spec.paid[0] + solver->spec.paid[1]);
        bool graded = pi["covered"].get<bool>() &&
                      quality()["meets_grading_tolerance"].get<bool>() && local <= tolerance;
        json actions = json::array();
        for (size_t a = 0; a < t.actions.size(); ++a)
            actions.push_back({{"action", t.actions[a]},
                               {"ev", values[a]},
                               {"standard_error", 0},
                               {"estimated_loss", std::max(0., best - values[a])},
                               {"loss_standard_error", 0}});
        json reasons = json::array();
        if (!pi["covered"].get<bool>())
            reasons.push_back("no_coverage");
        if (!quality()["meets_grading_tolerance"].get<bool>())
            reasons.push_back("global_regret");
        if (local > tolerance)
            reasons.push_back("local_regret");
        pi["graded"] = graded;
        return {{"evaluation", "exact-rank-pack"},
                {"policy", pi},
                {"actions", actions},
                {"samples", 0},
                {"effective_samples", 0},
                {"local_regret", local},
                {"one_step_regret", std::max(0., best - profile)},
                {"local_tolerance_met", local <= tolerance},
                {"comparison_tolerance", tolerance},
                {"graded", graded},
                {"grading_reasons", reasons},
                {"continuation_fallback_fraction", 0},
                {"quality", quality()},
                {"note",
                 "Exact rank integration against the saved opponent, following the played policy "
                 "after this action. Opponent private cards and future draws are marginalized. "
                 "Grading also checks local best-response regret. This is the specified "
                 "conditional range game, not a full-hand or off-path Nash certificate."}};
    }
    json probe_advice(const json &probe) {
        int hero = probe.at("hero"), street = probe.at("street");
        require(hero == 0 || hero == 1, "Invalid decision probe seat");
        require(street >= solver->spec.street && street <= 7, "Invalid decision probe street");
        auto priv = probe.at("private").get<std::vector<int>>();
        require(priv.size() == size_t(street == 7 ? 3 : 2), "Invalid observable private ranks");
        for (int r : priv)
            require(r >= 0 && r < 13, "Invalid decision probe rank");
        if (priv[0] > priv[1])
            std::swap(priv[0], priv[1]);
        int ctx = -1;
        if (street >= 6) {
            auto sixth = probe.at("sixth").get<std::vector<int>>();
            require(sixth.size() == 2 && sixth[0] >= 0 && sixth[0] < 13 && sixth[1] >= 0 &&
                        sixth[1] < 13,
                    "Invalid public sixth ranks");
            ctx = context_index[sixth[0] * 13 + sixth[1]];
            require(ctx >= 0, "Impossible decision probe public cards");
        }
        int shape = ctx < 0 ? 0 : solver->contexts[ctx].shape;
        auto it = nodes[shape].find(probe.at("history").get<std::string>());
        require(it != nodes[shape].end(), "Unknown decision probe history");
        auto &t = solver->node(ctx, it->second);
        require(!t.terminal && t.actor == hero && t.street == street,
                "Probe is not this player's decision");
        int h = solver->spec.street == 7
                    ? triple_index[hero][(priv[0] * 13 + priv[1]) * 13 + priv[2]]
                    : hole_index[hero][priv[0] * 13 + priv[1]];
        require(h >= 0, "Probe private holding outside range");
        if (street == 7 && solver->spec.street != 7)
            h = river_index[hero][ctx][h * 13 + priv[2]];
        require(h >= 0, "Impossible private seventh rank");
        return advice_at(hero, ctx, it->second, size_t(h));
    }
    std::array<std::vector<double>, 2> node_reaches(int target_context, size_t target) const {
        auto reach = solver->spec.prior;
        int context = solver->root_context();
        size_t id = solver->root_node;
        auto scale = [&]() {
            for (auto &v : reach) {
                double maximum = *std::max_element(v.begin(), v.end());
                if (maximum > 0)
                    for (double &weight : v)
                        weight /= maximum;
            }
        };
        scale();
        for (auto [actor, action_name] : events(solver->node(target_context, target).history)) {
            const auto &t = solver->node(context, id);
            require(!t.terminal && t.actor == actor, "Invalid aggregate history");
            auto it = std::find(t.actions.begin(), t.actions.end(), action_name);
            require(it != t.actions.end(), "Invalid aggregate action");
            size_t action = it - t.actions.begin();
            auto pi = mean(solver->block(context, id));
            for (size_t h = 0; h < reach[actor].size(); ++h)
                reach[actor][h] *= pi[h * t.actions.size() + action];
            size_t child = t.children[action];
            int next_street = solver->node(context, child).street;
            if (t.street == 5 && next_street == 6) {
                require(target_context >= 0, "Aggregate needs the public sixth draw");
                context = target_context;
            } else if (t.street == 6 && next_street == 7) {
                for (int p = 0; p < 2; ++p)
                    reach[p] = solver->expand(reach[p], context, p);
            }
            id = child;
            scale();
        }
        require(id == target && context == target_context,
                "Aggregate node differs from requested history");
        return reach;
    }
    json class_summary(int context, size_t id, int seventh, bool include_evs, json &rows) {
        const auto &t = solver->node(context, id);
        auto reach = node_reaches(context, id);
        int hero = t.actor, other = 1 - hero;
        const auto &kernel = solver->kernel(context, t.street);
        const auto &types = kernel.types[hero];
        auto pi = mean(solver->block(context, id));
        size_t actions = t.actions.size();
        // Display only: positive rank-pair contraction avoids phantom mass in
        // impossible or very sparse observations. No physical worlds/table stored.
        std::vector<double> masses(kernel.types[hero].size());
        for (size_t h = 0; h < masses.size(); ++h)
            if (reach[hero][h] > 0 && kernel.types[hero][h].ways > 0 &&
                (t.street != 7 || seventh < 0 || kernel.types[hero][h].seventh == seventh)) {
                long double mass = 0;
                for (size_t k = 0; k < reach[other].size(); ++k)
                    if (reach[other][k] > 0)
                        mass += static_cast<long double>(reach[other][k]) *
                                RankKernel::direct(kernel.types[hero][h], kernel.types[other][k],
                                                   kernel.inventory);
                masses[h] = double(mass);
            }
        std::vector<double> weights(types.size());
        std::vector<std::string> classes(types.size());
        double total = 0;
        for (size_t h = 0; h < types.size(); ++h) {
            const auto &type = types[h];
            if (type.ways <= 0 || (t.street == 7 && seventh >= 0 && type.seventh != seventh))
                continue;
            auto cards = type.hole_ranks();
            cards.insert(cards.end(), solver->spec.boards[hero].begin(),
                         solver->spec.boards[hero].end());
            if (solver->spec.street == 5 && t.street >= 6)
                cards.push_back(solver->contexts[context].sixth[hero]);
            if (t.street == 7)
                cards.push_back(type.seventh);
            classes[h] = hand_class_id(cards, t.street);
            weights[h] = reach[hero][h] * masses[h];
            total += weights[h];
        }
        std::vector<std::vector<double>> values;
        if (include_evs && total > 0)
            for (size_t a = 0; a < actions; ++a)
                values.push_back(after_action(hero, context, id, a, reach[other], false));
        struct Group {
            size_t count = 0;
            double mass = 0, value = 0;
            std::vector<double> action_mass, action_value;
        };
        std::map<std::string, Group> groups;
        std::vector<double> node_actions(actions), node_evs(actions);
        double node_value = 0;
        size_t row_index = 0;
        for (size_t h = 0; h < types.size(); ++h) {
            if (classes[h].empty())
                continue;
            auto &g = groups[classes[h]];
            if (g.action_mass.empty()) {
                g.action_mass.resize(actions);
                g.action_value.resize(actions);
            }
            ++g.count;
            g.mass += weights[h];
            auto &row = rows.at(row_index++);
            row["hand_class"] = classes[h];
            row["range_probability"] = total > 0 ? weights[h] / total : 0.;
            json evs = json::array();
            double profile = 0;
            for (size_t a = 0; a < actions; ++a) {
                double action_mass = weights[h] * pi[h * actions + a];
                g.action_mass[a] += action_mass;
                node_actions[a] += action_mass;
                if (!values.empty() && weights[h] > 0) {
                    double ev = values[a][h] / masses[h];
                    evs.push_back(ev);
                    profile += pi[h * actions + a] * ev;
                    g.action_value[a] += weights[h] * ev;
                    node_evs[a] += weights[h] * ev;
                }
            }
            row["action_evs"] = evs.empty() ? json(nullptr) : evs;
            row["policy_ev"] = evs.empty() ? json(nullptr) : json(profile);
            g.value += weights[h] * profile;
            node_value += weights[h] * profile;
        }
        require(row_index == rows.size(), "Class rows differ from strategy rows");
        json summaries = json::array();
        for (auto &[key, label] : hand_class_labels()) {
            auto found = groups.find(key);
            if (found == groups.end())
                continue;
            auto &g = found->second;
            auto frequencies = g.action_mass, evs = g.action_value;
            if (g.mass > 0)
                for (size_t a = 0; a < actions; ++a) {
                    frequencies[a] /= g.mass;
                    evs[a] /= g.mass;
                }
            summaries.push_back(
                {{"id", key},
                 {"label", label},
                 {"holding_count", g.count},
                 {"frequency", total > 0 ? g.mass / total : 0.},
                 {"action_frequencies", g.mass > 0 ? json(frequencies) : json(nullptr)},
                 {"action_evs", g.mass > 0 && !values.empty() ? json(evs) : json(nullptr)},
                 {"policy_ev",
                  g.mass > 0 && !values.empty() ? json(g.value / g.mass) : json(nullptr)}});
        }
        if (total > 0)
            for (size_t a = 0; a < actions; ++a) {
                node_actions[a] /= total;
                node_evs[a] /= total;
            }
        return {
            {"reachable", total > 0},
            {"evs_computed", !values.empty()},
            {"private_seventh_filter",
             seventh < 0 ? json(nullptr) : json(native_rank_name(seventh))},
            {"classes", summaries},
            {"action_frequencies", total > 0 ? json(node_actions) : json(nullptr)},
            {"action_evs", !values.empty() ? json(node_evs) : json(nullptr)},
            {"policy_ev", !values.empty() ? json(node_value / total) : json(nullptr)},
            {"weighting", "Actual saved-policy reach of both players, exact physical card removal; "
                          "conditioned on this node and any acting-player seventh filter."},
            {"ev_note", "Net chips including committed contributions; choose the action, then "
                        "follow the saved policy. Class action EVs average over all hands in the "
                        "class, not only those choosing that action."}};
    }
    json browse(const json &r) {
        std::string history = r.value("history", std::string());
        int ctx = solver->root_context();
        if (r.contains("sixth") && !r["sixth"].is_null()) {
            require(r["sixth"].is_array() && r["sixth"].size() == 2,
                    "Select both sixth-street ranks");
            ctx = context_index[native_rank(r["sixth"][0]) * 13 + native_rank(r["sixth"][1])];
            require(ctx >= 0, "That public draw is incompatible with these ranges");
        }
        int shape = ctx < 0 ? 0 : solver->contexts[ctx].shape;
        auto it = nodes[shape].find(history);
        require(it != nodes[shape].end(), "Invalid betting history for this board");
        size_t id = it->second;
        const auto &t = solver->node(ctx, id);
        if (t.street == 5)
            ctx = -1;
        json draws = json::array();
        for (auto &c : solver->contexts)
            draws.push_back({native_rank_name(c.sixth[0]), native_rank_name(c.sixth[1])});
        if (t.street >= 6 && ctx < 0)
            return {{"needs_sixth", true}, {"history", history}, {"draws", draws}};
        json result = {{"history", history},     {"street", t.street}, {"actor", t.actor},
                       {"terminal", t.terminal}, {"draws", draws},     {"actions", t.actions},
                       {"rows", json::array()}};
        if (t.terminal)
            return result;
        const auto &b = solver->block(ctx, id);
        auto pi = mean(b);
        size_t actions = t.actions.size();
        int seventh =
            r.contains("seventh") && !r["seventh"].is_null() ? native_rank(r["seventh"]) : -1;
        if (t.street != 7)
            seventh = -1;
        const auto &types = solver->kernel(ctx, t.street).types[t.actor];
        for (size_t h = 0; h < types.size(); ++h) {
            const auto &type = types[h];
            if (type.ways <= 0 || (t.street == 7 && seventh >= 0 && type.seventh != seventh))
                continue;
            json ranks = json::array();
            auto pair = type.hole_ranks();
            for (int rank : pair)
                ranks.push_back(native_rank_name(rank));
            result["rows"].push_back(
                {{"holding", ranks},
                 {"seventh",
                  type.seventh < 0 ? json(nullptr) : json(native_rank_name(type.seventh))},
                 {"covered", covered(b, h)},
                 {"probabilities",
                  std::vector<double>(pi.begin() + h * actions, pi.begin() + (h + 1) * actions)}});
        }
        result["summary"] =
            class_summary(ctx, id, seventh, r.value("include_evs", false), result["rows"]);
        return result;
    }
    json rpc(const json &r) {
        std::string cmd = r.at("cmd");
        if (cmd == "browse")
            return browse(r);
        if (cmd == "metadata")
            return metadata();
        if (cmd == "probe-advice")
            return probe_advice(r.at("probe"));
        if (cmd == "evaluate" || cmd == "deviations")
            return {{"exact_best_response", true}, {"quality", quality()}, {"certified", false}};
        if (cmd == "reference-policy") {
            require(solver->information_sets <= 100000, "Reference policy requires a bounded pack");
            json rows = json::array();
            for (auto &b : solver->blocks) {
                auto &t = solver->node(b.context, b.node);
                json priv = json::array();
                for (auto &type : solver->kernel(b.context, t.street).types[t.actor])
                    priv.push_back({{"hole_index", type.hole_index}, {"seventh", type.seventh}});
                rows.push_back({{"street", t.street},
                                {"actor", t.actor},
                                {"history", t.history},
                                {"actions", t.actions},
                                {"sixth", b.context < 0 ? json(nullptr)
                                                        : json(solver->contexts[b.context].sixth)},
                                {"private", priv},
                                {"probabilities", mean(b)}});
            }
            return rows;
        }
        require(cmd == "new" || cmd == "step" || cmd == "view" || cmd == "advice" ||
                    cmd == "policy",
                "Unsupported practice-pack command");
        int hero = r.value("hero", 0);
        RNG random(r.value("seed", 123ULL));
        State st = [&]() {
            if (r.contains("internal")) {
                hero = r["internal"].at("hero");
                std::istringstream in(r["internal"].at("rng").get<std::string>());
                in >> random;
                require(bool(in), "Invalid practice RNG");
                return restore_state(r["internal"]);
            }
            return deal(random);
        }();
        require(hero == 0 || hero == 1, "Invalid practice hero");
        if (cmd == "advice")
            return advice(st, hero);
        if (cmd == "policy")
            return policy(st);
        if (cmd == "step") {
            require(!st.terminal && st.actor == hero, "Not hero's turn");
            st.apply(solver->rules, r.at("action"));
        }
        if (cmd == "new" || cmd == "step")
            while (!st.terminal && st.actor != hero)
                st.apply(solver->rules, act(st, random));
        auto internal = serialize(st, hero, random);
        internal["game"] = "rank-trainer-pack-v1";
        return {{"internal", internal},
                {"view", view(st, solver->rules, hero, st.terminal && st.active() == 2)},
                {"policy", policy(st)}};
    }
};

inline std::unique_ptr<RankPracticePack> load_rank_pack(
    const std::string &path, size_t memory = 2048, std::function<void()> check = []() {},
    std::function<void(const std::string &, uint64_t, uint64_t)> progress = {}) {
    auto report = [&](const std::string &stage, uint64_t done = 0, uint64_t total = 0) {
        if (progress)
            progress(stage, done, total);
    };
    report("building_card_data");
    require(is_compressed_checkpoint(path), "Practice pack requires compressed CP4");
    auto header = read_stream_checkpoint_header(path);
    require(header.at("native_format") == "rank-trainer-pack-v1" &&
                header.at("probability_denominator") == RankPracticePack::denominator &&
                header.at("chunk_elements") == rank_checkpoint_chunk &&
                header.at("probability_encoding") == "uint16-last-by-complement-v1",
            "Unsupported practice pack");
    auto p = std::make_unique<RankPracticePack>(header.at("spot"), header.at("method"),
                                                header.at("share_river_regrets"), memory, check);
    auto &s = *p->solver;
    s.set_player_updates(header.value("player_updates", std::string("simultaneous")));
    require(header.at("probability_elements") == s.cells - s.information_sets &&
                header.at("coverage_bytes") == (s.information_sets + 7) / 8 &&
                header.at("layout_checksum") == rank_layout_checksum(s),
            "Practice layout mismatch");
    p->weights.resize(s.cells - s.information_sets);
    p->coverage.resize((s.information_sets + 7) / 8);
    check();
    std::ifstream f(path, std::ios::binary);
    f.seekg(8);
    Checksum checksum;
    bool read_header = false;
    CheckpointBodyReader body{f, true, {}, 0, 0};
    auto bytes = [&](char *out, size_t n) {
        if (read_header)
            body.read(out, n);
        else {
            f.read(out, std::streamsize(n));
            require(size_t(f.gcount()) == n, "Truncated practice header");
        }
    };
    auto u64 = [&](bool hash = true) {
        std::array<char, 8> b{};
        bytes(b.data(), b.size());
        if (hash)
            checksum.update(b.data(), b.size());
        return decode_u64(b);
    };
    auto record = [&]() {
        check();
        uint64_t n = u64();
        require(n > 0 && n <= 1024 * 1024, "Invalid practice record");
        std::vector<uint8_t> b(n);
        bytes(reinterpret_cast<char *>(b.data()), b.size());
        checksum.update(reinterpret_cast<const char *>(b.data()), b.size());
        return json::from_cbor(b);
    };
    auto h = record();
    read_header = true;
    validate_checkpoint_container(h, true);
    require(h == header, "Practice header changed");
    uint64_t decoded = 0, published = 0;
    const uint64_t total_data = p->weights.size() * sizeof(uint16_t) + p->coverage.size();
    report("reading_strategy", 0, total_data);
    auto read = [&](const std::string &name, auto &v, uint64_t maximum) {
        for (size_t offset = 0; offset < v.size(); offset += rank_checkpoint_chunk) {
            auto row = record();
            size_t count = std::min(rank_checkpoint_chunk, v.size() - offset);
            require(row.is_array() && row.size() == 3 && row[0] == name && row[1] == offset &&
                        row[2].is_array() && row[2].size() == count,
                    "Practice array record mismatch");
            for (size_t k = 0; k < count; ++k) {
                require(row[2][k].is_number_unsigned() && row[2][k].get<uint64_t>() <= maximum,
                        "Invalid practice probability/coverage");
                v[offset + k] = row[2][k].get<uint64_t>();
            }
            decoded += count * sizeof(v[0]);
            if (decoded - published >= 1024 * 1024 || decoded == total_data) {
                report("reading_strategy", decoded, total_data);
                published = decoded;
            }
        }
    };
    read("policy", p->weights, 65535);
    read("coverage", p->coverage, 255);
    require(u64() == 0 && u64(false) == checksum.value, "Practice checksum failed");
    body.finish();
    report("validating_strategy");
    for (auto &b : s.blocks) {
        check();
        size_t actions = s.node(b.context, b.node).actions.size();
        for (size_t h = 0; h < b.n; ++h) {
            uint32_t sum = 0;
            for (size_t a = 0; a + 1 < actions; ++a)
                sum += p->weights[b.offset - b.weight_offset + h * (actions - 1) + a];
            require(sum <= 65535, "Practice row is not normalized");
        }
    }
    if (s.information_sets % 8)
        require(!(p->coverage.back() & ~((1u << (s.information_sets % 8)) - 1)),
                "Invalid coverage padding");
    require(header.at("iterations").is_number_unsigned() &&
                header.at("iterations").get<uint64_t>() > 0,
            "Practice source must be trained");
    s.iterations = header.at("iterations");
    p->target = header.at("target_pot_fraction");
    require(std::isfinite(p->target) && p->target > 0 && p->target <= .01,
            "Practice accuracy target must be at most1% of pot");
    p->grading_target = header.value("grading_pot_fraction", p->target);
    require(std::isfinite(p->grading_target) && p->grading_target > 0 && p->grading_target <= .01,
            "Invalid grading tolerance");
    p->title = header.at("title");
    p->range_note = header.at("range_note");
    report("preparing_table");
    p->prepare();
    s.set_threads(6);
    report("checking_quality");
    p->measured = s.quality();
    auto claimed = header.at("quality");
    for (auto key : {"value_seat0", "exploitability_chips"})
        require(std::abs(claimed.at(key).get<double>() - p->measured[key].get<double>()) <= 1e-8,
                "Practice quality certificate mismatch");
    for (int q = 0; q < 2; ++q)
        require(std::abs(claimed.at("best_response_values")[q].get<double>() -
                         p->measured["best_response_values"][q].get<double>()) <= 1e-8,
                "Practice best-response certificate mismatch");
    report("ready", 1, 1);
    return p;
}

inline json local_training_quality(RankFifthSolver &solver, const json &request,
                                   const json &quality,
                                   const std::vector<uint8_t> *coverage = nullptr) {
    const auto cases = request.value("local_cases", json::array());
    require(cases.is_array() && cases.size() <= 8,
            "Local training supports at most eight frozen decisions");
    if (cases.empty())
        return nullptr;
    RankPracticePack view(solver);
    view.target = request.value("target_pot_fraction", .01);
    view.grading_target = request.value("grading_pot_fraction", .01);
    view.measured = quality;
    view.external_coverage = coverage;
    view.prepare();
    const double tolerance = request.value("local_target_pot_fraction", .01) *
                             (solver.spec.paid[0] + solver.spec.paid[1]);
    json rows = json::array();
    size_t assessed = 0;
    double worst = 0;
    for (const auto &probe : cases) {
        solver.check();
        try {
            auto advice = view.probe_advice(probe);
            bool covered = advice["policy"]["covered"];
            double regret = advice["local_regret"];
            if (covered) {
                ++assessed;
                worst = std::max(worst, regret);
            }
            rows.push_back(
                {{"id", probe.at("id")}, {"covered", covered}, {"local_regret", regret}});
        } catch (const Budget &) {
            throw;
        } catch (const std::exception &e) {
            rows.push_back({{"id", probe.at("id")}, {"covered", false}, {"error", e.what()}});
        }
    }
    return {{"scope", "Frozen saved practice decisions only; not all information sets"},
            {"cases", rows},
            {"assessed", assessed},
            {"total", cases.size()},
            {"maximum_regret_chips", assessed ? json(worst) : json(nullptr)},
            {"tolerance_chips", tolerance},
            {"target_met", assessed == cases.size() && worst <= tolerance}};
}

// Consumes training arrays after optional resume checkpoint saving. The played
// uint16 policy is independently re-evaluated before publication.
inline json write_rank_policy(RankFifthSolver &source, const json &r, const json &original,
                              std::function<void()> check, std::function<double()> rss) {
    std::string output = r.at("policy");
    double target = r.value("target_pot_fraction", .01);
    auto began = RankFifthSolver::Clock::now();
    std::vector<uint16_t> weights(source.cells - source.information_sets);
    std::vector<uint8_t> coverage((source.information_sets + 7) / 8);
    double max_error = 0;
    for (auto &b : source.blocks) {
        check();
        size_t actions = source.node(b.context, b.node).actions.size();
        require(actions >= 2 && actions <= 3, "Unsupported practice action shape");
        auto pi = source.policy(b, true);
        for (size_t h = 0; h < b.n; ++h) {
            double total = 0;
            for (size_t a = 0; a < actions; ++a)
                total += source.average[b.offset + h * actions + a];
            if (total > 0)
                coverage[(b.weight_offset + h) / 8] |= 1u << ((b.weight_offset + h) % 8);
            uint32_t sum = 0;
            std::array<double, 3> remainders{};
            std::array<uint16_t, 3> q{};
            for (size_t a = 0; a < actions; ++a) {
                double scaled = pi[h * actions + a] * 65535;
                q[a] = uint16_t(std::floor(scaled));
                sum += q[a];
                remainders[a] = scaled - q[a];
            }
            require(sum <= 65535 && 65535 - sum < actions, "Invalid practice probability rounding");
            for (uint32_t left = 65535 - sum; left; --left) {
                size_t a = std::max_element(remainders.begin(), remainders.begin() + actions) -
                           remainders.begin();
                ++q[a];
                remainders[a] = -1;
            }
            for (size_t a = 0; a < actions; ++a) {
                max_error =
                    std::max(max_error, std::abs(pi[h * actions + a] - double(q[a]) / 65535));
                if (a + 1 < actions)
                    weights[b.offset - b.weight_offset + h * (actions - 1) + a] = q[a];
            }
        }
    }
    source.regret.clear();
    source.regret.shrink_to_fit();
    source.delta.clear();
    source.delta.shrink_to_fit();
    source.average.clear();
    source.average.shrink_to_fit();
    source.average_weight.clear();
    source.average_weight.shrink_to_fit();
    source.played_policy = [&](const auto &b) {
        return RankPracticePack::decode(source, b, weights);
    };
    auto played = source.quality();
    json h = {{"native_format", "rank-trainer-pack-v1"},
              {"game", source.spec.original.at("game")},
              {"spot", source.spec.original},
              {"method", source.method},
              {"player_updates", source.player_updates},
              {"share_river_regrets", source.share_river_regrets},
              {"iterations", source.iterations},
              {"probability_denominator", 65535},
              {"probability_encoding", "uint16-last-by-complement-v1"},
              {"probability_elements", weights.size()},
              {"coverage_bytes", coverage.size()},
              {"chunk_elements", rank_checkpoint_chunk},
              {"layout_checksum", rank_layout_checksum(source)},
              {"target_pot_fraction", target},
              {"grading_pot_fraction", r.value("grading_pot_fraction", .01)},
              {"quality", played},
              {"title", r.value("title", std::string("Solved conditional Razz practice"))},
              {"range_note",
               r.value("range_note",
                       std::string(
                           "Specified analysis ranges; not inferred from a full-hand session."))}};
    save_stream_checkpoint(
        h, output, r.value("disk_bytes", 4ULL * 1024 * 1024 * 1024),
        [&](auto record) {
            auto write = [&](const std::string &name, const auto &v) {
                for (size_t offset = 0; offset < v.size(); offset += rank_checkpoint_chunk) {
                    check();
                    size_t end = std::min(offset + rank_checkpoint_chunk, v.size());
                    record(
                        json::array({name, offset,
                                     std::vector<uint64_t>(v.begin() + offset, v.begin() + end)}));
                }
            };
            write("policy", weights);
            write("coverage", coverage);
        },
        true);
    auto local_quality = local_training_quality(source, r, played, &coverage);
    json result = {{"local_quality", local_quality},
                   {"source_quality", original},
                   {"played_quality", played},
                   {"maximum_action_probability_error", max_error},
                   {"policy_bytes", weights.size() * 2 + coverage.size()},
                   {"pack_bytes", std::filesystem::file_size(output)},
                   {"elapsed_wall_seconds", RankFifthSolver::since(began)},
                   {"peak_rss_mb", rss()},
                   {"output", output},
                   {"scope", "Conditional practice policy with exact post-quantization BR "
                             "measurement; no full-hand GTO claim."}};
    source.played_policy = nullptr;
    return result;
}
} // namespace razz
