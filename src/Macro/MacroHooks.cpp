#include "Macro/Bot.hpp"
#include "Analysis/FrameCounter.hpp"
#include "Labels/Labels.hpp"
#include "Utils/Settings.hpp"
#include "Hacks/FpsBoost.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace scro;

static scro::Option& fixClick = scro::toggle("Global", "fixclick", "Fix Click",
    "Blocks double clicks: the same press or release can only happen once per tick (physics step).", false, 40);
static bool const fixClickSection = (fixClick.section = "Misc", true);

namespace {
// Use the same configured physics rate as the macro clock. This is TPS,
// not the device's rendered FPS.
constexpr double kFallbackTPS = 240.0;

double macroTPS() {
    double const value = static_cast<double>(scro::fps::tps());
    return std::isfinite(value) && value > 0.0 ? value : kFallbackTPS;
}

int32_t currentMacroFrame(GJBaseGameLayer* layer) {
    if (!layer) return 0;
    double const elapsed = static_cast<double>(layer->m_gameState.m_levelTime);
    if (!std::isfinite(elapsed) || elapsed <= 0.0) return 1;
    double const raw = elapsed * macroTPS();
    if (!std::isfinite(raw)) return 1;
    return std::max<int32_t>(1, static_cast<int32_t>(raw) + 1);
}

int g_lastProgress = -1, g_lastKey = -1;
int g_curFrame = -1, g_prevFrame = -1;
int g_lastPlaybackFrame = -1;

// Measure the nearest interval between distinct press events for the same
// player. Releases are deliberately ignored: hold duration is not a click
// window. A lone click has no measurable neighbouring interval and returns 0.
int estimateWindow(Bot const& bot, size_t actionIndex) {
    constexpr int kMax = 12;
    if (actionIndex >= bot.actions.size()) return 0;
    auto const& current = bot.actions[actionIndex];
    if (!current.down) return 0;

    int previousGap = std::numeric_limits<int>::max();
    int nextGap = std::numeric_limits<int>::max();

    for (size_t i = actionIndex; i > 0; --i) {
        auto const& candidate = bot.actions[i - 1];
        if (candidate.down && candidate.p1 == current.p1 && candidate.frame < current.frame) {
            previousGap = current.frame - candidate.frame;
            break;
        }
    }
    for (size_t i = actionIndex + 1; i < bot.actions.size(); ++i) {
        auto const& candidate = bot.actions[i];
        if (candidate.down && candidate.p1 == current.p1 && candidate.frame > current.frame) {
            nextGap = candidate.frame - current.frame;
            break;
        }
    }

    if (previousGap == std::numeric_limits<int>::max() &&
        nextGap == std::numeric_limits<int>::max()) return 0;
    int const gap = std::min(previousGap, nextGap);

    // Only a neighbouring press within the supported 1-12 step range is
    // measurable here. Saturating larger gaps to 12 falsely classified
    // ordinary, widely-spaced clicks as the loosest frame window.
    return gap >= 1 && gap <= kMax ? gap : 0;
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
        auto& bot = Bot::get();

        // Called once per physics command step, before the game advances. This
        // is where Frame Counter captures/applies its saved position samples.
        if (PlayLayer::get()) {
            bot.frame = currentMacroFrame(this);
            scro::fc::beforeStep(this);
        }

        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);

        if (!PlayLayer::get()) return;

        int const frame = currentMacroFrame(this);
        bot.frame = frame;
        if (bot.state != BotState::Playing) return;

        // Only dispatch once per physics frame, even if the engine invokes
        // command processing more than once for interpolation/half ticks.
        if (frame == g_lastPlaybackFrame) return;
        g_lastPlaybackFrame = frame;

        while (bot.index < bot.actions.size() && bot.actions[bot.index].frame <= frame) {
            size_t const actionIndex = bot.index++;
            auto const& a = bot.actions[actionIndex];

            if (a.hasState) {
                apply(m_player1, a.a);
                if (m_gameState.m_isDualMode) apply(m_player2, a.b);
            }

            // Injected calls use the original base implementation, so count
            // the click here rather than relying on the input hook re-entering.
            if (a.down && scro::fc::enabled()) {
                PlayerObject* player = a.p1 ? m_player1 : m_player2;
                scro::fc::pressed(estimateWindow(bot, actionIndex), player);
            }

            bot.injecting = true;
            GJBaseGameLayer::handleButton(a.down, a.button, a.p1);
            bot.injecting = false;
        }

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
