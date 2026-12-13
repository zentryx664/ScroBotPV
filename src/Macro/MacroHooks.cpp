#include "Macro/Bot.hpp"
#include "Analysis/FrameCounter.hpp"
#include "Labels/Labels.hpp"
#include "Utils/Settings.hpp"
#include <algorithm>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
using namespace scro;

static scro::Option& fixClick = scro::toggle("Global", "fixclick", "Fix Click",
    "Blocks double clicks: the same press or release can only happen once per tick (physics step).", false, 40);
static bool const fixClickSection = (fixClick.section = "Misc", true);
namespace {
int g_lastProgress = -1, g_lastKey = -1;      // the last input that was let through

// Frame window of the input at actions[i]: how many physics frames of room it has before the nearest
// neighbouring input of the macro (1 = the tightest). Inputs on the same frame count as one.
int windowAt(std::vector<Action> const& acts, size_t i) {
    constexpr int kMax = 12;
    int const f = acts[i].frame;
    long j = static_cast<long>(i) - 1;
    while (j >= 0 && acts[static_cast<size_t>(j)].frame == f) --j;
    size_t k = i + 1;
    while (k < acts.size() && acts[k].frame == f) ++k;
    int prevGap = j >= 0 ? f - acts[static_cast<size_t>(j)].frame : kMax;
    int nextGap = k < acts.size() ? acts[k].frame - f : kMax;
    return std::clamp(std::min(prevGap, nextGap), 1, kMax);
}
}

class $modify(ScroMacroLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        auto& bot = Bot::get();
        if (PlayLayer::get()) {
            if (bot.state == BotState::Playing && !bot.injecting) return;          // lock manual input
            if (fixClick.b && !bot.injecting) {
                int const key = (down ? 1 : 0) | (button << 1) | (isPlayer1 ? 64 : 0);
                int const progress = m_gameState.m_currentProgress;
                if (progress == g_lastProgress && key == g_lastKey) return;       // same input twice in one tick
                g_lastProgress = progress;
                g_lastKey = key;
            }
            if (down) labels::click();
            if (bot.state == BotState::Recording && m_player1 && !m_player1->m_isDead) {
                Action a{};
                a.frame = m_gameState.m_currentProgress;
                a.button = button; a.down = down; a.p1 = isPlayer1; a.hasState = 1;
                a.a = grab(m_player1); a.b = grab(m_player2);
                bot.actions.push_back(a);
            }
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        auto& bot = Bot::get();
        if (PlayLayer::get()) scro::fc::step(isHalfTick);
        if (bot.state == BotState::Playing && PlayLayer::get()) {
            int const frame = m_gameState.m_currentProgress;
            while (bot.index < bot.actions.size() && bot.actions[bot.index].frame <= frame) {
                auto const& a = bot.actions[bot.index++];
                if (a.hasState) {
                    apply(m_player1, a.a);
                    if (m_gameState.m_isDualMode) apply(m_player2, a.b);
                }
                // The Frame Counter reads the macro itself, at the exact frame it presses: no delay, and
                // manual clicks are never counted.
                if (a.down && scro::fc::enabled() && !scro::fc::analyzing()) {
                    int const measured = scro::fc::analyzedWindow(bot.index - 1);       // from Analyze Macro
                    scro::fc::pressed(measured >= 0 ? measured : windowAt(bot.actions, bot.index - 1),
                                      a.p1 ? m_player1 : m_player2, a.frame, measured >= 0);
                }
                bot.injecting = true;
                GJBaseGameLayer::handleButton(a.down, a.button, a.p1);
                bot.injecting = false;
            }
            // End playback cleanly, but retain assistedRun until a fresh run/quit so
            // manual continuation cannot be mistaken for a clean completion.
            if (bot.index >= bot.actions.size()) bot.state = BotState::Idle;
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }
};

class $modify(ScroMacroPlay, PlayLayer) {
    void resetLevel() {
        PlayLayer::resetLevel();
        g_lastProgress = g_lastKey = -1;
        auto& bot = Bot::get();
        int const frame = m_gameState.m_currentProgress;   // 0 on full restart, checkpoint frame otherwise
        if (frame == 0) scro::fc::reset();                 // a fresh run starts a fresh count
        if (bot.state == BotState::Recording) {
            while (!bot.actions.empty() && bot.actions.back().frame >= frame) bot.actions.pop_back();
        } else if (bot.state == BotState::Playing) {
            bot.assistedRun = true;
            this->m_isTestMode = true;
            bot.seek(frame);
        } else if (frame == 0) {
            bot.assistedRun = false;
        }
    }
    void onQuit() {
        Bot::get().state = BotState::Idle;
        Bot::get().assistedRun = false;
        PlayLayer::onQuit();
    }
};
