#include "Hacks/FpsBoost.hpp"
#include "Utils/Settings.hpp"
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <algorithm>
#include <cmath>
#include <vector>
#include "Core/Tick.hpp"

using namespace geode::prelude;

namespace {
struct FpsOptions {
    scro::Option& boost;
    scro::Option& target;
    scro::Option& tps;
#ifdef GEODE_IS_MOBILE
    scro::Option& zeroDelay;
#endif
    scro::Option& diagnostics;

    FpsOptions()
      : boost(scro::toggle("FPS", "fpsboost", "FPS Boost",
          "Locks the game at the Target FPS you choose (60 up to 1000): it will not run faster or slower than the target. Turn VSync off in the game's video settings for best results.", false, 10)),
        target(scro::step("FPS", "fpstarget", "Target FPS",
          "Frame rate to lock the game at. Once chosen it is held exactly: no drops below it, no going above it.", 1.f, 0.f, 8.f, 1.f, "", 20)),
        tps(scro::step("FPS", "tps", "TPS",
          "Physics steps per second, from 60 to 240 (240 is the game's own rate). A lower TPS changes how the level plays, and a macro only matches the TPS it was made at. Anything other than 240 is sent as a test run.", 240.f, 60.f, 240.f, 10.f, "", 30)),
#ifdef GEODE_IS_MOBILE
        zeroDelay(scro::toggle("FPS", "zdcbf", "Zero-Delay CBF",
          "Mobile only. Uses the game's native click-between-steps behavior.", false, 40)),
#endif
        diagnostics(scro::toggle("FPS", "fpsdiag", "Frame-Time Diagnostics",
          "Show smoothed frame time and recent frame-time peak in the in-level HUD.", false, 50)) {
        target.names = {"60", "120", "144", "165", "240", "360", "480", "720", "1000"};
        for (auto* option : {&boost, &target}) option->section = "Frame Rate";
        tps.section = "Physics";
#ifdef GEODE_IS_MOBILE
        zeroDelay.section = "Input";
#endif
        diagnostics.section = "Diagnostics";
        boost.onChange = target.onChange = [] { scro::fps::apply(); };
    }
};

FpsOptions& options() {
    // Do not register settings from an ELF global constructor. On Android, Geode's
    // Mod/settings services are not ready until the Loaded callback.
    static FpsOptions value;
    return value;
}

constexpr float kPresets[] = {60.f, 120.f, 144.f, 165.f, 240.f, 360.f, 480.f, 720.f, 1000.f};

} // namespace

void scro::fps::initOptions() {
    // Called from $on_mod(Loaded), before scro::load().
    (void)options();

    // Register tick callbacks only after the runtime and callback registry are ready.
    static bool registered = [] {
        static scro::tick::Reg regCbs(+[](PlayLayer* layer, float, bool) {
#ifdef GEODE_IS_MOBILE
            if (!layer) return;
            auto& o = options();
            static bool saved = false;
            static bool originalBetweenSteps = false;
            static bool originalOnSteps = false;
            if (o.zeroDelay.b) {
                if (!saved) {
                    saved = true;
                    originalBetweenSteps = layer->m_clickBetweenSteps;
                    originalOnSteps = layer->m_clickOnSteps;
                }
                layer->m_clickBetweenSteps = true;
                layer->m_clickOnSteps = false;
            } else if (saved) {
                saved = false;
                layer->m_clickBetweenSteps = originalBetweenSteps;
                layer->m_clickOnSteps = originalOnSteps;
            }
#else
            (void)layer;
#endif
        });

        static scro::tick::Reg regFps(+[](PlayLayer*, float dt, bool) {
            static float elapsed = 0.f;
            elapsed += std::max(0.f, dt);
            if (elapsed < 1.f) return;
            elapsed = 0.f;

            auto& o = options();
            if (!o.boost.b) return;
            auto* gm = GameManager::sharedState();
            if (gm && std::fabs(gm->m_customFPSTarget -
                    kPresets[std::clamp(static_cast<int>(std::lround(o.target.f)), 0, 8)]) > 0.5f) {
                scro::fps::apply();
            }
        });

        (void)regCbs;
        (void)regFps;
        return true;
    }();
    (void)registered;
}

float scro::fps::tps() {
    return std::clamp(options().tps.f, 60.f, 240.f);
}

// ---- FPS control -------------------------------------------------------------------------
static bool g_savedOriginal = false;
static bool g_originalUnlock = false;
static float g_originalFps = 60.f;

void scro::fps::apply() {
    auto& o = options();
    auto* gm = GameManager::sharedState();
    if (!gm) return;

    if (!g_savedOriginal) {
        g_originalFps = std::max(1.f, gm->m_customFPSTarget);
        g_originalUnlock = gm->getGameVariable("0116");
        g_savedOriginal = true;
    }

    const int preset = std::clamp(static_cast<int>(std::lround(o.target.f)), 0, 8);
    const float requestedFps = o.boost.b ? kPresets[preset] : g_originalFps;
    const bool unlock = o.boost.b ? true : g_originalUnlock;

    gm->setGameVariable("0116", unlock);
    gm->m_customFPSTarget = requestedFps;

    if (auto* app = CCApplication::sharedApplication()) {
        app->setAnimationInterval(1.0 / static_cast<double>(requestedFps));
    }
}

// Called about once a second from anywhere (menus included): if the game changed the frame rate
// (level start, pause, settings), put it back so the lock holds.
void scro::fps::enforce() {
    auto& o = options();
    if (!o.boost.b) return;
    auto* gm = GameManager::sharedState();
    if (!gm) return;
    float const want = kPresets[std::clamp(static_cast<int>(std::lround(o.target.f)), 0, 8)];
    bool wrongTarget = std::fabs(gm->m_customFPSTarget - want) > 0.5f;
    bool wrongInterval = false;
    if (auto* dir = CCDirector::get()) wrongInterval = std::fabs(dir->getAnimationInterval() - 1.0 / want) > 0.0002;
    if (wrongTarget || wrongInterval) scro::fps::apply();
}

class $modify(ScroFpsMenu, MenuLayer) {
    bool init() override {
        if (!MenuLayer::init()) return false;
        auto& o = options();
        if (o.boost.b) scro::fps::apply();
        return true;
    }
};

class $modify(ScroFpsLevel, PlayLayer) {
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted();
        auto& o = options();
        if (o.boost.b) scro::fps::apply();
    }
};
