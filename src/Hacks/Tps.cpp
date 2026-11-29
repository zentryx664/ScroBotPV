#include "Hacks/FpsBoost.hpp"
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <algorithm>
using namespace geode::prelude;

// TPS: how many physics steps the game runs each second (60 to 240, 240 is normal).
// The game asks this function how much time to simulate for a frame, in whole steps.
// With a TPS below 240 each step simply covers more time.
class $modify(ScroTps, GJBaseGameLayer) {
    float getModifiedDelta(float dt) {
        float const tps = scro::fps::tps();
        if (tps >= 240.f || !PlayLayer::get()) return GJBaseGameLayer::getModifiedDelta(dt);

        static float leftover = 0.f;                       // time that did not make a whole step yet
        float const step = std::min(1.f, m_gameState.m_timeWarp) / tps;
        float const total = dt + leftover;
        int const steps = std::max(1, static_cast<int>(total / step));
        float const used = static_cast<float>(steps) * step;
        leftover = std::clamp(total - used, 0.f, step);
        return used;
    }
};
