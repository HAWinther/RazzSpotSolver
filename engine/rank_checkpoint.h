#pragma once
#include "checkpoint_io.h"
#include "rank_fifth.h"

namespace razz {
// Reuse the existing bounded CP4 framing, compression and atomic replacement.
// Only persistent arrays are stored; staged deltas/reaches are recomputed.
inline constexpr size_t rank_checkpoint_chunk = 16384;
inline uint64_t rank_layout_checksum(const RankFifthSolver &s) {
    Checksum h;
    auto add = [&](uint64_t x) {
        auto b = little_endian(x);
        h.update(b.data(), b.size());
    };
    for (auto &b : s.blocks) {
        add(b.offset);
        add(b.weight_offset);
        add(b.n);
        add(uint64_t(b.context + 1));
        add(b.node);
        add(b.regret_offset);
        add(b.regret_n);
    }
    for (auto &c : s.contexts)
        for (int p = 0; p < 2; ++p) {
            for (auto &t : c.seventh->types[p]) {
                for (int n : t.count)
                    add(n);
                add(t.hole_index);
                add(t.seventh + 1);
                add(t.divisor);
            }
            for (size_t g : c.regret_class[p])
                add(g);
        }
    return h.value;
}
inline uint64_t rank_array_records(const RankFifthSolver &s) {
    return (s.regret.size() + rank_checkpoint_chunk - 1) / rank_checkpoint_chunk +
           (s.average.size() + rank_checkpoint_chunk - 1) / rank_checkpoint_chunk;
}
inline void save_rank_checkpoint(
    const RankFifthSolver &s, const std::string &path, uint64_t disk_bytes,
    std::function<void()> check = []() {}, const json &resolver_state = nullptr) {
    check();
    auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty())
        std::filesystem::create_directories(parent);
    json header = {{"native_format", "rank-vectors-v1"},
                   {"game", s.spec.original.at("game")},
                   {"spot", s.spec.original},
                   {"precision", rank_table_precision},
                   {"method", s.method},
                   {"player_updates", s.player_updates},
                   {"share_river_regrets", s.share_river_regrets},
                   {"iterations", s.iterations},
                   {"information_sets", s.information_sets},
                   {"regret_elements", s.regret.size()},
                   {"average_elements", s.average.size()},
                   {"chunk_elements", rank_checkpoint_chunk},
                   {"array_records", rank_array_records(s)},
                   {"layout_checksum", rank_layout_checksum(s)}};
    if (!resolver_state.is_null()) {
        require(resolver_state.is_object(), "Invalid resolver checkpoint extension");
        header["native_format"] = "rank-resolve-v1";
        header["resolver"] = resolver_state;
    }
    save_stream_checkpoint(
        header, path, disk_bytes,
        [&](auto record) {
            for (auto entry :
                 {std::make_pair("regret", &s.regret), std::make_pair("average", &s.average)}) {
                auto &v = *entry.second;
                for (size_t offset = 0; offset < v.size(); offset += rank_checkpoint_chunk) {
                    check();
                    size_t end = std::min(v.size(), offset + rank_checkpoint_chunk);
                    record(json::array({entry.first, offset,
                                        std::vector<double>(v.begin() + offset, v.begin() + end)}));
                }
            }
        },
        true);
}
inline uint64_t load_rank_checkpoint(
    RankFifthSolver &s, const std::string &path, std::function<void()> check = []() {},
    json *resolver_state = nullptr, bool allow_precision_widening = false) {
    require(is_compressed_checkpoint(path), "Native resume requires a compressed CP4 checkpoint");
    std::ifstream f(path, std::ios::binary);
    f.seekg(8);
    Checksum checksum;
    bool header_read = false;
    CheckpointBodyReader body{f, true, {}, 0, 0};
    auto read_bytes = [&](char *out, size_t count) {
        if (header_read)
            body.read(out, count);
        else {
            f.read(out, std::streamsize(count));
            require(size_t(f.gcount()) == count, "Truncated native checkpoint header");
        }
    };
    auto read_u64 = [&](bool hashed = true) {
        std::array<char, 8> b{};
        read_bytes(b.data(), b.size());
        if (hashed)
            checksum.update(b.data(), b.size());
        return decode_u64(b);
    };
    auto record = [&]() {
        check();
        uint64_t n = read_u64();
        require(n > 0 && n <= 1024 * 1024, "Invalid native checkpoint record length");
        std::vector<uint8_t> b(n);
        read_bytes(reinterpret_cast<char *>(b.data()), b.size());
        checksum.update(reinterpret_cast<const char *>(b.data()), b.size());
        return json::from_cbor(b);
    };
    auto h = record();
    header_read = true;
    validate_checkpoint_container(h, true);
    require(h.at("native_format") == (resolver_state ? "rank-resolve-v1" : "rank-vectors-v1") &&
                h.at("game") == s.spec.original.at("game"),
            "Unsupported native checkpoint kind");
    if (resolver_state)
        require(h.contains("resolver") && h["resolver"].is_object(),
                "Missing resolver checkpoint extension");
    std::string precision = h.value("precision", std::string("float64"));
    require(precision == rank_table_precision ||
                (allow_precision_widening && precision == "float32" && sizeof(RankTableReal) == 8),
            "Native checkpoint precision mismatch; only explicit float32-to-float64 widening is "
            "supported");
    const std::string schedule = h.value("player_updates", std::string("simultaneous"));
    require(schedule == "simultaneous" || schedule == "alternating",
            "Invalid checkpoint player schedule");
    require(h.at("spot") == s.spec.original && h.at("method") == s.method &&
                h.at("share_river_regrets") == s.share_river_regrets,
            "Native resume spot/method/regret layout mismatch");
    require(h.at("information_sets") == s.information_sets &&
                h.at("regret_elements") == s.regret.size() &&
                h.at("average_elements") == s.average.size() &&
                h.at("chunk_elements") == rank_checkpoint_chunk &&
                h.at("array_records") == rank_array_records(s) &&
                h.at("layout_checksum") == rank_layout_checksum(s),
            "Native checkpoint layout mismatch");
    require(h.at("iterations").is_number_unsigned() &&
                h.at("iterations").get<uint64_t>() <= 1000000000ULL,
            "Invalid native checkpoint iteration count");
    for (auto entry :
         {std::make_pair("regret", &s.regret), std::make_pair("average", &s.average)}) {
        auto &v = *entry.second;
        for (size_t offset = 0; offset < v.size(); offset += rank_checkpoint_chunk) {
            auto row = record();
            size_t count = std::min(rank_checkpoint_chunk, v.size() - offset);
            require(row.is_array() && row.size() == 3 && row[0] == entry.first &&
                        row[1] == offset && row[2].is_array() && row[2].size() == count,
                    "Native checkpoint array record mismatch");
            for (size_t i = 0; i < count; ++i) {
                require(row[2][i].is_number(), "Invalid native checkpoint numeric entry");
                double x = row[2][i];
                require(rank_table_finite(x) && (entry.second != &s.average || x >= 0),
                        "Invalid native checkpoint regret/average value");
                v[offset + i] = x;
            }
        }
    }
    require(read_u64() == 0, "Native checkpoint has extra/missing records");
    auto expected = read_u64(false);
    require(expected == checksum.value, "Native checkpoint checksum failed");
    body.finish();
    // Finite entries alone do not guarantee a finite normalization sum.
    for (auto &b : s.blocks) {
        check();
        size_t actions = s.node(b.context, b.node).actions.size();
        for (size_t h = 0; h < b.regret_n; ++h) {
            double total = 0;
            for (size_t a = 0; a < actions; ++a)
                total += std::max(0., double(s.regret[b.regret_offset + h * actions + a]));
            require(std::isfinite(total), "Native checkpoint regret normalization overflow");
        }
        for (size_t h = 0; h < b.n; ++h) {
            double total = 0;
            for (size_t a = 0; a < actions; ++a)
                total += s.average[b.offset + h * actions + a];
            require(std::isfinite(total), "Native checkpoint average normalization overflow");
        }
    }
    // No caller may use partially loaded state: iterations is committed only
    // after complete framing, semantic and checksum validation.
    if (resolver_state)
        *resolver_state = h.at("resolver");
    s.set_player_updates(schedule);
    s.iterations = h.at("iterations");
    return expected;
}
} // namespace razz
