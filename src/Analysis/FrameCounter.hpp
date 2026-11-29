#pragma once
#include <Geode/Geode.hpp>
#include <string>
#include <vector>
using namespace geode::prelude;

// Frame Counter: reads a whole level with a macro, then plays it back on its own.
//
// Read:  from the pause menu the level is restarted and run as fast as the device allows, with the screen
//        covered. Every click of the macro is measured (its frame window, low to high) and the player is
//        sampled along the way. If the macro reaches the end of the level, the result is saved as a .fcm file.
// Play:  the level restarts and the macro plays. Each click can be marked with a square and/or a sound
//        (fewer frames = lower pitch), and the saved samples keep the run on track.
//
// A run that uses the Frame Counter is always a test run.
namespace scro::fc {

enum class Phase { Off, Reading, Failed, Ready, Playing };

constexpr int kBins = 7;
char const* binName(int bin);                 // "0-1", "2", "3", "4", "5-6", "7-8", "9-12"  (low to high)
ccColor3B binColor(int bin);

Phase phase();
bool enabled();           // clicks are being counted (reading or playing)
bool reading();
bool holding();           // the level stands still while the player decides

struct Status {
    Phase phase = Phase::Off;
    float percent = 0.f;          // progress through the level while reading
    int frame = 0;                // physics step reached
    float elapsed = 0.f;          // seconds spent reading
    float limit = 0.f;            // longest allowed read, in seconds
    std::string error;            // why a read stopped
    std::string file;             // the .fcm file for this read ("" if it could not be saved)
    std::string level;            // level the data belongs to
    int frames = 0;               // steps in the whole level
    float seconds = 0.f;          // how long the read took
    int bins[kBins] = {};
    int clicks = 0;
};
Status status();

// read
bool beginRead(std::string& error);           // must be called from the pause menu
void afterStep(PlayLayer* pl);                // after every physics step of a read
void beforeStep(GJBaseGameLayer* layer);      // before every physics step (samples / keeps the run on track)
bool onLevelComplete();                       // true while reading: the level end is swallowed
void levelReset(int frame);                   // the level restarted
void cancel();                                // stop, put the level back and forget the read
void forget();                                // the level is gone

// files and play
std::vector<std::string> files();
bool loadFile(std::string const& name, std::string& error);
bool removeFile(std::string const& name);
bool startPlay(std::string& error);

// cues
bool squares();
bool sound();
void setSquares(bool on);
void setSound(bool on);

void pressed(int window, PlayerObject* player);
void reset();                                  // zero the counters
}
