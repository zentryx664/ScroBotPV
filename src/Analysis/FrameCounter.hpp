#pragma once
#include <Geode/Geode.hpp>
#include <string>
using namespace geode::prelude;

// Frame Counter: measures the frame window of every click of a macro, shows it as a counter, marks every
// click with a square and plays a pitched sound (fewer frames = lower pitch).
//
// A click's frame window is the number of physics frames it could have been pressed earlier or later
// (together with its release) and still survive: early + late + 1. "Analyze Macro" measures this for real by
// re-playing every click from a saved state; until a macro is analyzed, the counter falls back to an estimate
// from the spacing of the macro's inputs.
namespace scro::fc {
// ---- counter -------------------------------------------------------------------------------------------
bool enabled();
void frameBegin(float dt);   // kept so the callers stay simple; the counter does not need them
void frameEnd();
void step(bool halfTick);
void arrive();
// A macro press was applied. `window` in frames, `frame` is the macro frame, `exact` = measured by Analyze.
void pressed(int window, PlayerObject* player, int frame, bool exact);
void reset();

// ---- analyzer ------------------------------------------------------------------------------------------
bool analyzing();            // an analysis owns the game right now
bool stepping();             // the analyzer itself is stepping the physics
void onDeath();              // the analyzed run died (called from the destroyPlayer hook)
void startAnalysis();
void cancelAnalysis();
void analyzeFrame();         // call every frame, outside the level's own update
int analysisPercent();       // 0-100 while running, -1 when idle
std::string analysisStatus();
int analyzedWindow(size_t actionIndex);   // frames, or -1 if this input was not measured
}
