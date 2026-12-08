#include "rank_pack.h"
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>

using namespace razz;
namespace {
std::atomic<std::sig_atomic_t> interrupted{0};
static_assert(decltype(interrupted)::is_always_lock_free, "Signal flag must be lock-free");
void stop(int) {
    interrupted.store(1);
}
double rss_mb() {
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
#ifdef __APPLE__
    return double(usage.ru_maxrss) / 1024 / 1024;
#else
    return double(usage.ru_maxrss) / 1024;
#endif
}
json solve(const json &request, bool plan) {
    const std::string output = request.at("output");
    const std::string policy = request.value("policy", std::string());
    const std::string resume = request.value("resume_from", std::string());
    const std::string checkpoint = request.value("checkpoint", std::string());
    const size_t memory = request.value("memory_mb", 10240);
    const uint64_t limit = request.value("iterations", 1000ULL);
    const int every = request.value("check_every", 25), threads = request.value("threads", 8);
    const double seconds = request.value("seconds", 1800.),
                 target = request.value("target_pot_fraction", .01);
    const double grading = request.value("grading_pot_fraction", .01),
                 local_target = request.value("local_target_pot_fraction", .01);
    const std::string stop_when = request.value("stop_when", std::string("global"));
    require(std::isfinite(grading) && grading > 0 && grading <= .01 &&
                std::isfinite(local_target) && local_target > 0 && local_target <= .01 &&
                (stop_when == "global" || stop_when == "local" || stop_when == "both"),
            "Invalid training targets");
    require(stop_when == "global" ||
                (request.contains("local_cases") && !request["local_cases"].empty()),
            "Local training needs frozen practice decisions");
    require(memory >= 64 && memory <= 10240 && limit >= 1 && limit <= 1000000 && every >= 1 &&
                threads >= 1 && threads <= 128 && seconds > 0 && seconds <= 28800 && target > 0 &&
                target <= .01,
            "Invalid solve budget");
    std::vector<std::string> destinations{output, output + ".tmp", output + ".progress.json",
                                          output + ".progress.json.tmp"};
    for (auto &path : {policy, checkpoint})
        if (!path.empty()) {
            destinations.push_back(path);
            destinations.push_back(path + ".tmp");
        }
    for (size_t i = 0; i < destinations.size(); ++i) {
        if (!resume.empty())
            require(std::filesystem::weakly_canonical(resume) !=
                        std::filesystem::weakly_canonical(destinations[i]),
                    "Resume source must be immutable; use a new job directory");
        for (size_t j = 0; j < i; ++j)
            require(std::filesystem::weakly_canonical(destinations[i]) !=
                        std::filesystem::weakly_canonical(destinations[j]),
                    "Output paths overlap");
    }
    auto began = RankFifthSolver::Clock::now();
    auto elapsed = [&]() { return RankFifthSolver::since(began); };
    auto check = [&]() {
        if (interrupted || std::filesystem::exists(output + ".stop"))
            throw Budget("stopped");
        if (elapsed() > seconds)
            throw Budget("time_budget");
        if (rss_mb() > memory)
            throw Budget("memory_budget");
    };
    write_atomic(output + ".progress.json", {{"state", "building_tree"}, {"iterations", 0}});
    RankFifthSolver solver(request.at("spot"), "dcfr", memory, 200000000, check, plan, true);
    solver.set_threads(threads);
    solver.set_player_updates(request.value("player_updates", std::string("alternating")));
    solver.set_update_mode(request.value("update_mode", std::string("parallel_cached")), memory,
                           plan);
    if (plan) {
        auto result = solver.summary();
        result["policy_bytes_estimate"] =
            (solver.cells - solver.information_sets) * 2 + (solver.information_sets + 7) / 8;
        result["allocated_training_tables"] = false;
        write_atomic(output, result);
        return result;
    }
    if (!resume.empty())
        load_rank_checkpoint(solver, resume, check);
    if (request.contains("player_updates"))
        require(solver.player_updates == request["player_updates"],
                "Resume player update schedule mismatch");
    const uint64_t starting = solver.iterations;
    json quality = nullptr, local_quality = nullptr, curve = json::array();
    auto targets_met = [&](const json &q, const json &local) {
        bool global_met = q["exploitability_percent_starting_pot"].get<double>() <= target * 100;
        bool local_met = !local.is_null() && local.value("target_met", false);
        return stop_when == "global"  ? global_met
               : stop_when == "local" ? local_met
                                      : global_met && local_met;
    };
    uint64_t measured = UINT64_MAX;
    std::string reason = "iteration_budget";
    auto progress = [&](const std::string &state) {
        write_atomic(
            output + ".progress.json",
            {{"state", state},
             {"iterations", solver.iterations},
             {"elapsed_wall_seconds", elapsed()},
             {"peak_rss_mb", rss_mb()},
             {"latest_quality", quality},
             {"local_quality", local_quality},
             {"quality_iterations", measured == UINT64_MAX ? json(nullptr) : json(measured)}});
    };
    auto measure = [&]() {
        quality = solver.quality();
        local_quality = local_training_quality(solver, request, quality);
        measured = solver.iterations;
        curve.push_back({{"iterations", measured},
                         {"elapsed_wall_seconds", elapsed()},
                         {"quality", quality},
                         {"local_quality", local_quality}});
    };
    progress("solving");
    try {
        for (uint64_t i = 0; i < limit; ++i) {
            check();
            solver.iteration();
            if (solver.iterations % uint64_t(every) == 0 || i + 1 == limit) {
                measure();
                if (targets_met(quality, local_quality)) {
                    reason = "target_reached";
                    break;
                }
            }
            progress("solving");
        }
    } catch (const Budget &e) {
        reason = e.what();
    }
    // Once a stop is requested, finish the last committed policy under a
    // separate bounded finalization budget, without exposing staged updates.
    auto finishing = RankFifthSolver::Clock::now();
    auto finish_check = [&]() {
        if (RankFifthSolver::since(finishing) > 600)
            throw Budget("finalization_time_budget");
        if (rss_mb() > memory)
            throw Budget("memory_budget");
    };
    solver.check = finish_check;
    if (measured != solver.iterations) {
        progress("evaluating");
        measure();
    }
    auto result = solver.summary();
    result["reason"] = reason;
    result["starting_iterations"] = starting;
    result["source_quality"] = quality;
    result["quality_curve"] = curve;
    result["target_pot_fraction"] = target;
    if (!checkpoint.empty() && solver.iterations) {
        progress("saving_resume_checkpoint");
        save_rank_checkpoint(solver, checkpoint, 16ULL * 1024 * 1024 * 1024, finish_check);
        result["checkpoint"] = checkpoint;
    }
    if (!policy.empty() && solver.iterations) {
        progress("saving_and_checking_policy");
        auto exported = write_rank_policy(solver, request, quality, finish_check, rss_mb);
        result["quality"] = exported["played_quality"];
        result["policy"] = policy;
        result["policy_export"] = exported;
        local_quality = exported["local_quality"];
    } else
        result["quality"] = quality;
    result["target_met"] = targets_met(result["quality"], local_quality);
    result["global_target_met"] =
        result["quality"]["exploitability_percent_starting_pot"].get<double>() <= target * 100;
    result["local_quality"] = local_quality;
    result["stop_when"] = stop_when;
    result["grading_pot_fraction"] = grading;
    result["local_target_pot_fraction"] = local_target;
    result["elapsed_wall_seconds"] = elapsed();
    result["peak_rss_mb"] = rss_mb();
    result["dcfr_parameters"] = {{"alpha", 1.5}, {"beta", 0.}, {"gamma", 2.}};
    write_atomic(output, result);
    progress("finished");
    return result;
}
} // namespace
int main(int argc, char **argv) {
    try {
        require(argc >= 2, "Usage: razz-engine plan|solve request.json; inspect|rpc policy.razz");
        std::signal(SIGINT, stop);
        std::signal(SIGTERM, stop);
        std::string mode = argv[1];
        if (mode == "plan" || mode == "solve") {
            require(argc == 3, "Provide a request JSON file");
            auto request = read_json_file(argv[2]);
#ifdef RAZZ_RANK_FLOAT32
            // Preserve old float64 training state; never silently narrow a checkpoint.
            if (mode == "solve" && !request.value("resume_from", std::string()).empty()) {
                auto header = read_stream_checkpoint_header(request.at("resume_from"));
                if (header.value("precision", std::string("float64")) == "float64") {
                    auto companion =
                        std::filesystem::absolute(argv[0]).parent_path() / "razz-engine-float64";
                    require(std::filesystem::is_regular_file(companion),
                            "Float64 checkpoint needs the companion razz-engine-float64; rebuild "
                            "both CMake targets");
                    ::execl(companion.c_str(), companion.c_str(), "solve", argv[2],
                            static_cast<char *>(nullptr));
                    throw std::runtime_error("Cannot launch float64 checkpoint companion");
                }
            }
#endif
            std::cout << solve(request, mode == "plan").dump() << std::endl;
            return 0;
        }
        require((mode == "rpc" || mode == "rpc-progress" || mode == "inspect") && argc == 3,
                "Provide a policy file");
        auto pack = load_rank_pack(
            argv[2], 4096,
            []() {
                if (rss_mb() > 4096)
                    throw Budget("policy_memory_budget");
            },
            [&](const std::string &stage, uint64_t done, uint64_t total) {
                if (mode == "rpc-progress")
                    std::cout << json({{"event", "load_progress"},
                                       {"stage", stage},
                                       {"completed", done},
                                       {"total", total}})
                                     .dump()
                              << std::endl;
            });
        if (mode == "inspect") {
            std::cout << pack->metadata().dump() << std::endl;
            return 0;
        }
        std::string line;
        while (std::getline(std::cin, line)) {
            try {
                std::cout << json({{"ok", true}, {"result", pack->rpc(json::parse(line))}}).dump()
                          << std::endl;
            } catch (const std::exception &e) {
                std::cout << json({{"ok", false}, {"error", e.what()}}).dump() << std::endl;
            }
        }
    } catch (const std::exception &e) {
        std::cerr << json({{"error", e.what()}}).dump() << std::endl;
        return 1;
    }
}
