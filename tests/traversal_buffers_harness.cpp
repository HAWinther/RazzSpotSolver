#include "rank_fifth.h"
using namespace razz;
int main() {
    try {
        json spot = {
            {"game", "rank-hu-fifth-v1"},
            {"boards", {{"K", "7", "8"}, {"2", "6", "9"}}},
            {"ranges",
             {{{{"ranks", {"A", "3"}}, {"weight", 1}}}, {{{"ranks", {"A", "4"}}, {"weight", 1}}}}},
            {"paid", {9, 9}},
            {"bet", 8},
            {"bet_cap", 2}};
        for (int threads : {1, 3}) {
            RankFifthSolver control(spot, "dcfr", 1024), interrupted(spot, "dcfr", 1024);
            for (auto *s : {&control, &interrupted}) {
                s->set_threads(threads);
                s->set_update_mode("parallel_cached", 1024);
                s->iteration();
            }
            auto regrets = interrupted.regret, averages = interrupted.average;
            interrupted.check = []() {
                if (RankTraversalLease::local().depth > 0)
                    throw Budget("during recursion");
            };
            bool training_aborted = false;
            try {
                interrupted.iteration();
            } catch (const Budget &) {
                training_aborted = true;
            }
            require(training_aborted, "training must abort inside recursion");
            require(interrupted.regret == regrets && interrupted.average == averages,
                    "cancel changed committed tables");
            require(RankTraversalLease::local().depth == 0, "training leaked frames");
            interrupted.check = []() {};
            interrupted.response_observer = [](const auto &, const auto &) {
                throw Budget("observer");
            };
            bool evaluation_aborted = false;
            try {
                interrupted.quality();
            } catch (const Budget &) {
                evaluation_aborted = true;
            }
            require(evaluation_aborted, "evaluation must abort");
            require(RankTraversalLease::local().depth == 0, "evaluation leaked frames");
            interrupted.response_observer = {};
            control.iteration();
            interrupted.iteration();
            require(control.regret == interrupted.regret &&
                        control.average == interrupted.average &&
                        control.delta == interrupted.delta &&
                        control.average_weight == interrupted.average_weight,
                    "reuse after cancellation changed tables");
            auto expected = control.quality();
            require(interrupted.quality() == expected, "quality mismatch");
            // A differently sized game on the same thread must not pollute retained storage.
            auto river = spot;
            river["game"] = "rank-hu-seventh-v1";
            river["boards"] = {{"K", "7", "8", "J"}, {"2", "6", "9", "Q"}};
            river["ranges"] = {nullptr, nullptr};
            RankFifthSolver different(river, "dcfr", 1024);
            different.iteration();
            different.quality();
            require(interrupted.quality() == expected, "different game polluted scratch");
        }
        std::cout << "{\"ok\":true}" << std::endl;
    } catch (const std::exception &e) {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
