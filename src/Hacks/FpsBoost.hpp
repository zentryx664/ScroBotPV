#pragma once
namespace scro::fps {
void initOptions();      // register the FPS options once Geode has loaded
void apply();            // push the FPS settings to the game
void enforce();          // re-apply if the game changed the frame rate behind our back
float tps();             // physics steps per second (240 = the game's own rate)
}
