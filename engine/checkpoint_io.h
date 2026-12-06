#pragma once
#include "common.h"
#include <cstring>
#include <zlib.h>
namespace razz {
inline constexpr char checkpoint_magic[] = "RAZZCP3\n";
inline constexpr char compressed_checkpoint_magic[] = "RAZZCP4\n";
inline constexpr size_t checkpoint_block_size = 1024 * 1024;
inline constexpr uint64_t checkpoint_expanded_limit = 8ULL * 1024 * 1024 * 1024;
struct Checksum {
    uint64_t value = 14695981039346656037ULL;
    void update(const char *bytes, size_t size) {
        for (size_t i = 0; i < size; ++i) {
            value ^= static_cast<unsigned char>(bytes[i]);
            value *= 1099511628211ULL;
        }
    }
};
inline std::array<char, 8> little_endian(uint64_t n) {
    std::array<char, 8> b{};
    for (int i = 0; i < 8; ++i)
        b[i] = char((n >> (i * 8)) & 255);
    return b;
}
inline uint64_t decode_u64(const std::array<char, 8> &b) {
    uint64_t n = 0;
    for (int i = 0; i < 8; ++i)
        n |= uint64_t(static_cast<unsigned char>(b[i])) << (i * 8);
    return n;
}
inline bool is_stream_checkpoint(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    std::array<char, 8> b{};
    f.read(b.data(), 8);
    return f.gcount() == 8 && (std::memcmp(b.data(), checkpoint_magic, 8) == 0 ||
                               std::memcmp(b.data(), compressed_checkpoint_magic, 8) == 0);
}
inline bool is_compressed_checkpoint(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    std::array<char, 8> b{};
    f.read(b.data(), 8);
    return f.gcount() == 8 && std::memcmp(b.data(), compressed_checkpoint_magic, 8) == 0;
}
inline void validate_checkpoint_container(const json &header, bool compressed) {
    require(header.value("checkpoint_container", std::string()) ==
                (compressed ? "cbor-stream-zlib-v1" : "cbor-stream-v1"),
            "Unsupported checkpoint container");
}
inline json read_json_file(const std::string &path) {
    std::ifstream f(path);
    require(bool(f), "Cannot read " + path);
    json j;
    f >> j;
    return j;
}
inline json read_stream_checkpoint_header(const std::string &path) {
    require(is_stream_checkpoint(path), "Expected a streamed checkpoint");
    std::ifstream f(path, std::ios::binary);
    f.seekg(8);
    std::array<char, 8> bytes{};
    f.read(bytes.data(), 8);
    require(f.gcount() == 8, "Truncated checkpoint header frame");
    auto count = decode_u64(bytes);
    require(count > 0 && count <= 1024 * 1024, "Invalid checkpoint header length");
    std::vector<uint8_t> data(count);
    f.read(reinterpret_cast<char *>(data.data()), std::streamsize(count));
    require(uint64_t(f.gcount()) == count, "Truncated checkpoint header");
    auto header = json::from_cbor(data);
    validate_checkpoint_container(header, is_compressed_checkpoint(path));
    // Dispatch only: the complete loader below must still verify every frame
    // and checksum before the checkpoint can be used.
    return header;
}
// Compression is independently bounded per block. Records may cross blocks;
// the original record lengths and complete logical checksum still apply.
struct CheckpointBodyReader {
    std::ifstream &file;
    bool compressed;
    std::vector<char> block;
    size_t cursor = 0;
    uint64_t expanded = 0;
    void read(char *out, size_t size) {
        if (!compressed) {
            file.read(out, std::streamsize(size));
            require(size_t(file.gcount()) == size, "Truncated checkpoint record");
            return;
        }
        while (size) {
            if (cursor == block.size()) {
                std::array<char, 8> raw{}, packed{};
                file.read(raw.data(), 8);
                require(file.gcount() == 8, "Truncated compressed checkpoint block");
                file.read(packed.data(), 8);
                require(file.gcount() == 8, "Truncated compressed checkpoint block");
                uint64_t count = decode_u64(raw), bytes = decode_u64(packed);
                require(count > 0 && count <= checkpoint_block_size && bytes > 0 &&
                            bytes <= compressBound(uLong(count)),
                        "Invalid compressed checkpoint block length");
                expanded += count;
                require(expanded <= checkpoint_expanded_limit,
                        "Checkpoint exceeds expanded byte budget");
                std::vector<unsigned char> input(bytes);
                file.read(reinterpret_cast<char *>(input.data()), std::streamsize(bytes));
                require(uint64_t(file.gcount()) == bytes, "Truncated compressed checkpoint block");
                block.resize(count);
                z_stream stream{};
                require(inflateInit(&stream) == Z_OK, "Cannot initialize checkpoint decompression");
                stream.next_in = input.data();
                stream.avail_in = uInt(bytes);
                stream.next_out = reinterpret_cast<Bytef *>(block.data());
                stream.avail_out = uInt(count);
                int code = inflate(&stream, Z_FINISH);
                bool valid =
                    code == Z_STREAM_END && stream.avail_in == 0 && stream.total_out == count;
                inflateEnd(&stream);
                require(valid, "Corrupt compressed checkpoint block");
                cursor = 0;
            }
            size_t count = std::min(size, block.size() - cursor);
            std::memcpy(out, block.data() + cursor, count);
            cursor += count;
            out += count;
            size -= count;
        }
    }
    void finish() {
        require((!compressed || cursor == block.size()) &&
                    file.peek() == std::char_traits<char>::eof(),
                "Trailing checkpoint data");
    }
};
template <class Records>
void save_stream_checkpoint(json header, const std::string &path, uint64_t disk_bytes,
                            Records records, bool compressed = false) {
    std::string tmp = path + ".tmp";
    try {
        uint64_t existing = std::filesystem::exists(path) ? std::filesystem::file_size(path) : 0;
        std::ofstream f(tmp, std::ios::binary);
        require(bool(f), "Cannot write checkpoint");
        Checksum checksum;
        auto check_disk = [&]() {
            require(bool(f), "Checkpoint write failed");
            if (uint64_t(f.tellp()) + existing > disk_bytes)
                throw Budget("disk_budget");
        };
        bool header_written = false;
        uint64_t expanded = 0;
        std::vector<char> pending;
        pending.reserve(checkpoint_block_size);
        auto flush = [&]() {
            if (pending.empty())
                return;
            std::vector<unsigned char> packed(compressBound(uLong(pending.size())));
            uLongf count = packed.size();
            require(compress2(packed.data(), &count,
                              reinterpret_cast<const Bytef *>(pending.data()),
                              uLong(pending.size()), 3) == Z_OK,
                    "Checkpoint compression failed");
            auto raw_size = little_endian(pending.size()), packed_size = little_endian(count);
            f.write(raw_size.data(), 8);
            f.write(packed_size.data(), 8);
            f.write(reinterpret_cast<const char *>(packed.data()), std::streamsize(count));
            pending.clear();
            check_disk();
        };
        auto write_bytes = [&](const char *bytes, size_t count) {
            if (!compressed || !header_written) {
                f.write(bytes, std::streamsize(count));
                return;
            }
            expanded += count;
            if (expanded > checkpoint_expanded_limit)
                throw Budget("expanded_checkpoint_budget");
            while (count) {
                size_t size = std::min(count, checkpoint_block_size - pending.size());
                pending.insert(pending.end(), bytes, bytes + size);
                bytes += size;
                count -= size;
                if (pending.size() == checkpoint_block_size)
                    flush();
            }
        };
        auto write_u64 = [&](uint64_t n, bool hashed = true) {
            auto bytes = little_endian(n);
            write_bytes(bytes.data(), 8);
            if (hashed)
                checksum.update(bytes.data(), 8);
        };
        auto record = [&](const json &j) {
            auto bytes = json::to_cbor(j);
            require(bytes.size() <= 1024 * 1024, "Checkpoint record too large");
            write_u64(bytes.size());
            write_bytes(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            checksum.update(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            check_disk();
        };
        f.write(compressed ? compressed_checkpoint_magic : checkpoint_magic, 8);
        header["checkpoint_container"] = compressed ? "cbor-stream-zlib-v1" : "cbor-stream-v1";
        record(header);
        header_written = true;
        records(record);
        write_u64(0);
        write_u64(checksum.value, false);
        if (compressed)
            flush();
        check_disk();
        f.flush();
        require(bool(f), "Checkpoint flush failed");
        f.close();
        std::filesystem::rename(tmp, path);
    } catch (...) {
        std::error_code error;
        std::filesystem::remove(tmp, error);
        throw;
    }
}
} // namespace razz
