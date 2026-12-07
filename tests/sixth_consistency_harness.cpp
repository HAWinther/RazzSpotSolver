#include "rank_fifth.h"
using namespace razz;
int main(int argc, char **argv) {
    try {
        require(argc == 2, "request required");
        std::ifstream file(argv[1]);
        json request;
        file >> request;
        RankFifthSolver parent(request.at("spot"), "dcfr", 1024);
        for (int i = 0; i < 400; ++i)
            parent.iteration();
        size_t context = 0;
        for (; context < parent.contexts.size(); ++context)
            if (parent.contexts[context].sixth == std::array<int, 2>{6, 12})
                break;
        require(context < parent.contexts.size(), "Missing 7/K context");
        auto posterior = parent.spec.prior;
        size_t node = 0;
        for (int step = 0; step < 2; ++step) {
            auto &t = parent.node(-1, node);
            auto action =
                std::find(t.actions.begin(), t.actions.end(), "check") - t.actions.begin();
            auto pi = parent.policy(parent.block(-1, node), true);
            for (size_t h = 0; h < posterior[t.actor].size(); ++h)
                posterior[t.actor][h] *= pi[h * t.actions.size() + action];
            node = t.children[action];
        }
        RankFifthSolver view(parent, context, node, posterior, 1024);
        for (auto &b : view.blocks) {
            auto pi = parent.policy(parent.block(int(context), b.node), true);
            std::copy(pi.begin(), pi.end(), view.average.begin() + b.offset);
        }
        json spot = parent.spec.original;
        spot["game"] = "rank-hu-sixth-v1";
        spot["boards"][0].push_back("7");
        spot["boards"][1].push_back("K");
        spot["paid"] = parent.node(int(context), node).paid;
        spot["ranges"] = json::array();
        auto &kernel = *parent.contexts[context].holes;
        for (int p = 0; p < 2; ++p) {
            json rows = json::array();
            for (size_t h = 0; h < parent.spec.holes[p].size(); ++h) {
                if (kernel.types[p][h].ways == 0 || posterior[p][h] == 0)
                    continue;
                auto pair = parent.spec.holes[p][h].hole_ranks();
                rows.push_back({{"ranks", {native_rank_name(pair[0]), native_rank_name(pair[1])}},
                                {"weight", posterior[p][h]}});
            }
            spot["ranges"].push_back(rows);
        }
        RankFifthSolver standalone(spot, "dcfr", 1024);
        // Map original private observations and relative public betting histories.
        std::map<std::string, double> saved;
        auto key = [](const RankFifthSolver &s, const RankFifthSolver::Block &b, size_t h, size_t a,
                      const std::string &prefix) {
            auto &t = s.node(b.context, b.node);
            auto &type = s.kernel(b.context, t.street).types[t.actor][h];
            auto pair = type.hole_ranks();
            return std::to_string(t.actor) + ":" + t.history.substr(prefix.size()) + ":" +
                   std::to_string(pair[0]) + ":" + std::to_string(pair[1]) + ":" +
                   std::to_string(type.seventh) + ":" + t.actions[a];
        };
        const auto prefix = parent.node(int(context), node).history;
        for (auto &b : view.blocks) {
            auto pi = view.policy(b, true);
            auto &t = view.node(b.context, b.node);
            for (size_t h = 0; h < b.n; ++h)
                for (size_t a = 0; a < t.actions.size(); ++a)
                    saved[key(view, b, h, a, prefix)] = pi[h * t.actions.size() + a];
        }
        for (auto &b : standalone.blocks) {
            auto &t = standalone.node(b.context, b.node);
            for (size_t h = 0; h < b.n; ++h)
                for (size_t a = 0; a < t.actions.size(); ++a)
                    standalone.average[b.offset + h * t.actions.size() + a] =
                        saved.at(key(standalone, b, h, a, ""));
        }
        auto parent_conditional = view.quality(), copied = standalone.quality();
        RankFifthSolver fresh(spot, "dcfr", 1024);
        for (int i = 0; i < 2000; ++i)
            fresh.iteration();
        std::cout << json({{"parent_subtree", parent_conditional},
                           {"copied_standalone", copied},
                           {"fresh_standalone", fresh.quality()},
                           {"spot", spot}})
                         .dump()
                  << std::endl;
    } catch (const std::exception &e) {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
