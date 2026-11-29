#include "Macro/Bot.hpp"
#include "Analysis/FrameCounter.hpp"
#include "Labels/Labels.hpp"
#include "Utils/Settings.hpp"
#include <algorithm>
#include <cmath>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace scro;

static scro::Option& fixClick = scro::toggle("Global", "fixclick", "Fix Click",
    "Blocks double clicks: the same press or release can only happen once per tick (physics step).", false, 40);
static bool const fixClickSection = (fixClick.section = "Misc", true);

namespace {
// Geometry Dash advances gameplay at 240 physics steps per second.
// Match xdBot's clock: levelTime * TPS, rounded down, plus the upcoming step.
constexpr double kMacroTPS = 240.0;

int32_t currentMacroFrame(GJBaseGameLayer* layer) {
    if (!layer) return 0;
    double const elapsed = static_cast<double>(layer->m_gameState.m_levelTime);
    if (!std::isfinite(elapsed) || elapsed <= 0.0) return 1;
    return std::max<int32_t>(1, static_cast<int32_t>(elapsed * kMacroTPS) + 1);
}

int g_lastProgress = -1, g_lastKey = -1;
int g_curFrame = -1, g_prevFrame = -1;
int g_lastPlaybackFrame = -1;

// Frame window of an input: how many physics frames of room it has before
// the neighbouring inputs. During playback both neighbours are known.
int estimateWindow(Bot& bot, int frame) {
    constexpr int kMax = 12;
    if (bot.state == BotState::Playing && bot.injecting && bot.index > 0) {
        auto const& acts = bot.actions;
        long i = static_cast<long>(bot.index) - 1;
        int f = acts[static_cast<size_t>(i)].frame;
        long j = i - 1;
        while (j >= 0 && acts[static_cast<size_t>(j)].frame == f) --j;
        long k = i + 1;
        while (k < static_cast<long>(acts.size()) && acts[static_cast<size_t>(k)].frame == f) ++k;
        int prevGap = j >= 0 ? f - acts[static_cast<size_t>(j)].frame : kMax;
        int nextGap = k < static_cast<long>(acts.size()) ? acts[static_cast<size_t>(k)].frame - f : kMax;
        return std::clamp(std::min(prevGap, nextGap), 1, kMax);
    }
    if (frame != g_curFrame) {
        g_prevFrame = g_curFrame;
        g_curFrame = frame;
    }
    return g_prevFrame < 0 ? kMax : std::clamp(frame - g_prevFrame, 1, kMax);
}
}

class $modify(ScroMacroLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        auto& bot = Bot::get();
        if (PlayLayer::get()) {
            if (bot.state == BotState::Playing && !bot.injecting) return;

            int const frame = currentMacroFrame(this);
            bot.frame = frame;

            if (fixClick.b && !bot.injecting) {
                int const key = (down ? 1 : 0) | (button << 1) | (isPlayer1 ? 64 : 0);
                if (frame == g_lastProgress && key == g_lastKey) return;
                g_lastProgress = frame;
                g_lastKey = key;
            }

            if (down) labels::click();
            if (down && scro::fc::enabled())
                scro::fc::pressed(estimateWindow(bot, frame), m_player1);

            // Record the same upcoming physics-step index that playback uses.
            if (bot.state == BotState::Recording && m_player1 && !m_player1->m_isDead) {
                Action a{};
                a.frame = frame;
                a.button = button;
                a.down = down;
                a.p1 = isPlayer1;
                bot.actions.push_back(a);
            }
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        // xdBot dispatches recorded inputs after the game's original command
        // processing. This keeps playback aligned with the level-time clock
        // used when handleButton recorded the input.
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);

        auto& bot = Bot::get();
        if (!PlayLayer::get()) return;

        int const frame = currentMacroFrame(this);
        bot.frame = frame;
        if (bot.state != BotState::Playing) return;

        // processCommands may run more than once for the same physics frame
        // (half ticks / interpolation). Dispatch each recorded frame once.
        if (frame == g_lastPlaybackFrame) return;
        g_lastPlaybackFrame = frame;

        while (bot.index < bot.actions.size() && bot.actions[bot.index].frame <= frame) {
            auto const& a = bot.actions[bot.index++];
            if (a.hasState) {
                apply(m_player1, a.a);
                if (m_gameState.m_isDualMode) apply(m_player2, a.b);
            }

            bot.injecting = true;
            GJBaseGameLayer::handleButton(a.down, a.button, a.p1);
            bot.injecting = false;
        }

        // Keep the recorded input state, but stop injecting after the final event.
        if (bot.index >= bot.actions.size())
            bot.state = BotState::Idle;
    }
};

class $modify(ScroMacroPlay, PlayLayer) {
    void resetLevel() {
        PlayLayer::resetLevel();

        g_lastProgress = g_lastKey = -1;
        g_curFrame = g_prevFrame = -1;
        g_lastPlaybackFrame = -1;

        auto& bot = Bot::get();
        int const frame = currentMacroFrame(this);
        bot.frame = frame;

        if (bot.state == BotState::Recording) {
            while (!bot.actions.empty() && bot.actions.back().frame >= frame)
                bot.actions.pop_back();
        } else if (bot.state == BotState::Playing) {
            bot.assistedRun = true;
            this->m_isTestMode = true;
            // Preserve frame-zero legacy inputs when starting from the beginning.
            bot.seek(frame <= 1 ? 0 : frame);
        } else if (frame <= 1) {
            bot.assistedRun = false;
        }
    }

    void onQuit() {
        Bot::get().state = BotState::Idle;
        Bot::get().assistedRun = false;
        PlayLayer::onQuit();
    }
};
