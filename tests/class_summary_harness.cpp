#include "rank_pack.h"
using namespace razz;
int main(int argc, char **argv) {
    try {
        require(argc == 2, "request required");
        auto request = read_json_file(argv[1]);
        if (request.contains("classify")) {
            json labels = json::array();
            for (auto &entry : request["classify"]) {
                std::vector<int> cards;
                for (char rank : entry.at("cards").get<std::string>())
                    cards.push_back(int(std::string("A23456789TJQK").find(rank)));
                labels.push_back(hand_class_id(cards, int(cards.size())));
            }
            std::cout << labels.dump() << std::endl;
            return 0;
        }
        RankFifthSolver source(request.at("spot"), "dcfr", 1024);
        for (int i = 0; i < 8; ++i)
            source.iteration();
        if (request.value("passive", false))
            for (auto &b : source.blocks) {
                auto &t = source.node(b.context, b.node);
                auto chosen = std::find(t.actions.begin(), t.actions.end(),
                                        t.actions[0] == "check" ? "check" : "call") -
                              t.actions.begin();
                for (size_t h = 0; h < b.n; ++h)
                    for (size_t a = 0; a < t.actions.size(); ++a)
                        source.average[b.offset + h * t.actions.size() + a] =
                            a == size_t(chosen) ? 1 : 0;
            }
        auto rows = source.strategy();
        auto q = source.quality();
        write_rank_policy(
            source, request, q, []() {}, []() { return 0.; });
        auto pack = load_rank_pack(request.at("policy"), 1024, []() {});
        for (size_t i = 0; i < pack->solver->blocks.size(); ++i)
            rows[i]["probabilities"] = pack->mean(pack->solver->blocks[i]);
        json views = json::array();
        for (auto &view : request.at("views"))
            views.push_back(pack->browse(view));
        std::cout << json({{"strategy", rows},
                           {"views", views},
                           {"quality", pack->solver->quality()}})
                         .dump()
                  << std::endl;
    } catch (const std::exception &e) {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
