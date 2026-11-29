#pragma once
#include "Macro/Bot.hpp"
#include <filesystem>
#include <string>
#include <vector>

// Reads and writes .gdr replay files (inputs stored as MessagePack).
namespace scro::gdr {

struct Info {
    std::string levelName;
    int levelId = 0;
    double framerate = 240.0;
};

bool write(std::filesystem::path const& path, std::vector<Action> const& actions, Info const& info);
bool read(std::filesystem::path const& path, std::vector<Action>& actions, Info& info);
}
