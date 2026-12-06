#include "Utils/Settings.hpp"
#include <Geode/modify/PlayLayer.hpp>
using namespace geode::prelude;

static auto& musicSync = scro::toggle("Level", "musicsync", "Practice Music Sync", "Resync music on practice respawn.", false, 30);

class $modify(ScroMusicSync, PlayLayer) {
    void resetLevel() {
        // resetLevel() resets the game clock, so capture the pre-reset time.
        // Reading m_levelTime after the base call always sees the reset value.
        double const previousLevelTime = m_gameState.m_levelTime;
        bool const shouldResync = musicSync.b && m_isPracticeMode && previousLevelTime > 0.0;
        PlayLayer::resetLevel();
        if (shouldResync) {
            if (auto* audio = FMODAudioEngine::sharedEngine()) {
                audio->setMusicTimeMS(
                    static_cast<unsigned int>(previousLevelTime * 1000.0), true, 0);
            }
        }
    }
};
