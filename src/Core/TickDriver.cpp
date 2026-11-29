#include "Analysis/FrameCounter.hpp"
#include "Core/Tick.hpp"
#include "Hacks/FpsBoost.hpp"
#include "Hacks/FrameStep.hpp"
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <chrono>
using namespace geode::prelude;

// The single update hook: Freeze / Frame Step, the Frame Counter's level read, and every registered tick.
class $modify(ScroTickLayer, GJBaseGameLayer) {
    void update(float dt) {
        auto pl = PlayLayer::get();
        if (!pl) return GJBaseGameLayer::update(dt);

        // Frame Counter: the level stands still while it waits for a choice.
        if (scro::fc::holding()) return;

        // Frame Counter: reading runs as many physics steps as fit in a short slice of every frame.
        if (scro::fc::reading()) {
            auto const start = std::chrono::steady_clock::now();
            float const step = 1.f / scro::fps::tps();
            do {
                GJBaseGameLayer::update(step);
                scro::fc::afterStep(pl);
            } while (scro::fc::reading() &&
                     std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() < 20.f);
            return;
        }

        if (scro::stepper::frozen()) {
            if (scro::stepper::consume()) GJBaseGameLayer::update(1.f / 60.f);
            scro::tick::run(pl, dt, true);
            return;
        }
        GJBaseGameLayer::update(dt);
        scro::tick::run(pl, dt, false);
    }
};
