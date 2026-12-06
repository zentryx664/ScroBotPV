#include "Utils/Settings.hpp"
#include <Geode/modify/GJBaseGameLayer.hpp>
using namespace geode::prelude;

static auto& noShake = scro::toggle(
    "Visuals", "noshakes", "No Screen Shake",
    "Disable camera shake effects during gameplay.", false, 50
);

class $modify(ScroNoScreenShake, GJBaseGameLayer) {
    void shakeCamera(float duration, float strength, float interval) {
        if (noShake.b) return;
        GJBaseGameLayer::shakeCamera(duration, strength, interval);
    }
};
