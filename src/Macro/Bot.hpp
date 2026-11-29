#pragma once
#include <Geode/Geode.hpp>
#include <filesystem>
#include <string>
#include <vector>
using namespace geode::prelude;

namespace scro {
struct PState { float x, y, rot, yv; };

// One recorded input. `frame` is the upcoming physics step on the shared
// level-time clock (240 TPS), not level percentage or a render-frame count.
struct Action {
    int32_t frame, button;
    uint8_t down, p1, hasState, pad;
    PState a, b;   // optional player positions at the input (not stored in .gdr files)
};
static_assert(sizeof(Action) == 44, "layout must match on 32 and 64 bit");

enum class BotState { Idle, Recording, Playing };

struct MacroInfo {
    std::string name;
    uint32_t inputs = 0;
    bool ok = true;
};

class Bot {
public:
    BotState state = BotState::Idle;
    std::vector<Action> actions;
    size_t index = 0;
    // Shared physics-frame counter used by Macro and Frame Counter.
    int32_t frame = 0;
    bool injecting = false;
    std::string name;
    std::string levelName;

    // Stays true for the rest of the run once playback has touched it.
    bool assistedRun = false;

    static Bot& get();
    static std::filesystem::path dir();

    bool save(std::string const& name);
    bool load(std::string const& name);
    bool remove(std::string const& name);
    bool rename(std::string const& from, std::string const& to);
    static bool validName(std::string const& name);
    std::vector<MacroInfo> list();
    std::string suggestName();
    int lastFrame() const;
    void seek(int frame);
};

PState grab(PlayerObject* p);
void apply(PlayerObject* p, PState const& s);
}
