// Independent accounting reference: enumerate the existing game.h action tree.
#include "common.h"
using namespace razz;
int main(int argc, char **argv) {
    try {
        require(argc == 2, "request required");
        std::ifstream file(argv[1]);
        json request; file >> request;
        Spec spec(request.at("rules"));
        std::vector<std::vector<int>> hands(2);
        for (int p = 0; p < 2; ++p) {
            hands[p] = {0, 1};
            for (auto &c : request.at("boards")[p])
                hands[p].push_back(card(c.get<std::string>()));
            hands[p].push_back(2);
            hands[p].push_back(3);
        }
        json rows = json::array();
        auto visit = [&](auto &&self, const State &state) -> void {
            auto actions = state.street < 5 ? state.legal(spec) : std::vector<std::string>{};
            rows.push_back({{"street", state.street}, {"actor", state.actor},
                            {"target", state.target}, {"bets", state.bets},
                            {"forced", state.forced}, {"terminal", state.terminal},
                            {"paid", state.paid}, {"round", state.round},
                            {"pending", state.pending}, {"history", state.history},
                            {"actions", actions}});
            for (auto &action : actions) {
                auto next = state;
                next.apply(spec, action);
                self(self, next);
            }
        };
        visit(visit, State(spec, hands));
        std::cout << rows.dump() << std::endl;
    } catch (const std::exception &e) {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
