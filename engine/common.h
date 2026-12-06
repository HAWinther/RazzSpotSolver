#pragma once
#include "game.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <map>

namespace razz {
struct Budget : std::runtime_error {
    using std::runtime_error::runtime_error;
};
inline void write_atomic(const std::string &path, const json &value) {
    auto temporary = path + ".tmp";
    {
        std::ofstream file(temporary);
        require(bool(file), "Cannot write result");
        file << value.dump();
        file.flush();
        require(bool(file), "Result write failed");
    }
    std::filesystem::rename(temporary, path);
}
} // namespace razz
