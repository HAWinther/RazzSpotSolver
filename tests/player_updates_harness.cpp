// Independent literal half-step reference for the transactional alternating schedule.
#include "rank_checkpoint.h"
using namespace razz;
void literal_half(RankFifthSolver &s, int player) {
    s.train(player, s.root_context(), s.root_node, s.spec.prior[player], s.spec.prior[1 - player],
            1 / s.normalization);
    double t = double(s.iterations + 1), power = std::pow(t, 1.5);
    double positive = s.method == "dcfr" ? power / (power + 1) : 1,
           negative = s.method == "dcfr" ? .5 : 1;
    double averaging = s.method == "dcfr" ? std::pow(t / (t + 1), 2) : 1;
    for (auto &b : s.blocks)
        if (s.node(b.context, b.node).actor == player) {
            size_t n = s.node(b.context, b.node).actions.size();
            auto pi = s.policy(b, false);
            for (size_t h = 0; h < b.n; ++h)
                for (size_t a = 0; a < n; ++a) {
                    size_t k = b.offset + h * n + a;
                    s.average[k] =
                        averaging *
                        (s.average[k] + s.average_weight[b.weight_offset + h] * pi[h * n + a]);
                }
            for (size_t k = b.regret_offset; k < b.regret_offset + b.regret_n * n; ++k) {
                double r = double(s.regret[k]) + double(s.delta[k]);
                s.regret[k] = r * (r >= 0 ? positive : negative);
            }
        }
}
int main(int argc, char **argv) {
    try {
        if (argc == 2) {
            std::ifstream f(argv[1]);
            json r;
            f >> r;
            auto began = RankFifthSolver::Clock::now();
            RankFifthSolver s(r.at("spot"), "dcfr", 4096);
            s.set_threads(r.value("threads", 8));
            s.set_update_mode("parallel_cached", 4096);
            s.set_player_updates(r.at("player_updates"));
            json curve = json::array();
            double train_seconds = 0;
            for (int i = 1; i <= r.value("iterations", 400); ++i) {
                auto start = RankFifthSolver::Clock::now();
                s.iteration();
                train_seconds += RankFifthSolver::since(start);
                if (i % 25 == 0) {
                    auto q = s.quality();
                    curve.push_back({{"iterations", i},
                                     {"training_seconds", train_seconds},
                                     {"wall_seconds", RankFifthSolver::since(began)},
                                     {"quality", q}});
                }
            }
            std::cout << json({{"summary", s.summary()}, {"curve", curve}}).dump() << std::endl;
            return 0;
        }
        json spot = {
            {"game", "rank-hu-fifth-v1"},
            {"boards", {{"K", "7", "8"}, {"2", "6", "9"}}},
            {"ranges",
             {{{{"ranks", {"A", "3"}}, {"weight", 2}}, {{"ranks", {"A", "4"}}, {"weight", 1}}},
              {{{"ranks", {"A", "4"}}, {"weight", 3}}, {{"ranks", {"3", "5"}}, {"weight", 1}}}}},
            {"paid", {9, 9}},
            {"bet", 8},
            {"bet_cap", 2}};
        for (auto method : {"cfr", "dcfr"})
            for (auto mode : {"serial", "parallel", "parallel_cached"}) {
                RankFifthSolver ref(spot, method, 1024), trial(spot, method, 1024);
                trial.set_player_updates("alternating");
                trial.set_threads(3);
                trial.set_update_mode(mode, 1024);
                for (int i = 0; i < 6; ++i) {
                    ref.clear_staged();
                    literal_half(ref, 0);
                    literal_half(ref, 1);
                    ++ref.iterations;
                    trial.iteration();
                    require(ref.regret == trial.regret && ref.average == trial.average,
                            "literal alternating mismatch");
                }
                auto regrets = trial.regret, averages = trial.average;
                auto iterations = trial.iterations;
                trial.check = [&]() {
                    if (trial.staged_player == 0 && RankTraversalLease::local().depth > 0)
                        throw Budget("cancel second player");
                };
                bool cancelled = false;
                try {
                    trial.iteration();
                } catch (const Budget &) {
                    cancelled = true;
                }
                require(cancelled && trial.staged_player == -1 && trial.iterations == iterations &&
                            trial.regret == regrets && trial.average == averages,
                        "half-step cancellation leaked");
                trial.check = []() {};
                trial.iteration();
                ref.clear_staged();
                literal_half(ref, 0);
                literal_half(ref, 1);
                ++ref.iterations;
                require(ref.regret == trial.regret && ref.average == trial.average,
                        "recovery mismatch");
            }
        std::cout << "{\"ok\":true}" << std::endl;
    } catch (const std::exception &e) {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
