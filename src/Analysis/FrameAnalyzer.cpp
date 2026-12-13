#include "Analysis/FrameCounter.hpp"
#include "Macro/Bot.hpp"
#include "Utils/Settings.hpp"
#include <Geode/modify/PlayLayer.hpp>
#include <algorithm>
#include <chrono>
#include <fmt/format.h>
using namespace geode::prelude;
using namespace scro;

// The analyzer re-plays a recorded macro from saved states, the way macro-accuracy tools do:
//  1. play the macro from the start (hidden, as fast as the device allows),
//  2. shortly before every click save the full game state,
//  3. from that state, play the click a few frames EARLIER and LATER (its release moves with it, so the
//     hold stays the same) until the run no longer survives,
//  4. window = frames earlier + frames later + 1.
// Everything runs in small slices every frame so the game stays responsive.
namespace {
using Clock = std::chrono::steady_clock;
constexpr int kMaxEarly = 12;       // how far a click is moved earlier / later at most
constexpr int kMaxLate = 12;
constexpr int kTail = 24;           // frames the run has to survive after the moved click's release

struct ClickResult { int window = -1, early = 0, late = 0; };
enum class Phase { Boot, Sweep, TrialLoad, TrialRun };
enum class StepStatus { Reached, Died, OutOfTime };

struct Job {
    bool active = false;
    PlayLayer* pl = nullptr;
    std::vector<Action> orig;
    std::vector<size_t> presses;     // indices of the press actions
    size_t k = 0;                    // click being measured
    Phase phase = Phase::Boot;
    Ref<CheckpointObject> cp;
    int cpFrame = 0;
    int earlyMax = 0, lateMax = 0;
    int kind = 0, shift = 0;         // 0 = the click as recorded, 1 = earlier, 2 = later
    int early = 0, late = 0;
    int horizon = 0;
    size_t releaseIdx = SIZE_MAX;
    std::vector<ClickResult> res;
    std::string message;
} J;

bool g_died = false, g_stepping = false;
std::vector<ClickResult> g_results;       // result per action index of the analyzed macro
size_t g_sigSize = 0;
int g_sigLast = -1;
std::string g_status = "Not analyzed";
int g_percent = -1;

int progressOf(PlayLayer* pl) { return pl->m_gameState.m_currentProgress; }

StepStatus stepTo(int frame, Clock::time_point deadline) {
    auto* pl = J.pl;
    while (progressOf(pl) < frame) {
        if (g_died) return StepStatus::Died;
        if (Clock::now() > deadline) return StepStatus::OutOfTime;
        int const before = progressOf(pl);
        int guard = 0;
        do {                                           // one physics step per call; retry if the game kept the time
            g_stepping = true;
            pl->update(1.f / 240.f);
            g_stepping = false;
        } while (progressOf(pl) == before && !g_died && ++guard < 8);
        if (progressOf(pl) == before && !g_died) return StepStatus::Died;   // not advancing: give up
    }
    return g_died ? StepStatus::Died : StepStatus::Reached;
}

void endJob(bool keepResults) {
    auto& bot = Bot::get();
    if (J.active && J.pl && PlayLayer::get() == J.pl) {
        J.pl->setVisible(true);
        bot.actions = J.orig;
        bot.state = BotState::Idle;
        J.pl->resetLevelFromStart();
    }
    if (keepResults && !J.orig.empty()) {
        g_results = J.res;
        g_sigSize = J.orig.size();
        g_sigLast = J.orig.back().frame;
    }
    J.cp = nullptr;
    J.active = false;
    g_percent = -1;
}

void stopWith(std::string msg) {
    g_status = std::move(msg);
    endJob(true);       // clicks measured so far stay valid
}

void restoreSweep() {                                  // back to the saved state, playing the macro as recorded
    auto& bot = Bot::get();
    g_died = false;
    J.pl->loadFromCheckpoint(J.cp);
    bot.actions = J.orig;
    bot.state = BotState::Playing;
    bot.seek(progressOf(J.pl));
}

void finishClick(bool measured) {
    auto& r = J.res[J.presses[J.k]];
    if (measured) { r.window = J.early + J.late + 1; r.early = J.early; r.late = J.late; }
    ++J.k;
    g_percent = static_cast<int>(100.f * static_cast<float>(J.k) / static_cast<float>(std::max<size_t>(1, J.presses.size())));
    restoreSweep();
    J.phase = Phase::Sweep;
}

void nextTrial(bool ok) {
    auto goLate = [] {
        J.kind = 2; J.shift = 1;
        if (J.lateMax < 1) finishClick(true);
        else J.phase = Phase::TrialLoad;
    };
    if (J.kind == 0) {
        if (!ok) { finishClick(false); return; }       // could not even reproduce the recording: unknown
        J.kind = 1; J.shift = 1;
        if (J.earlyMax < 1) goLate(); else J.phase = Phase::TrialLoad;
    } else if (J.kind == 1) {
        if (ok) {
            J.early = J.shift;
            if (J.shift < J.earlyMax) { ++J.shift; J.phase = Phase::TrialLoad; }
            else goLate();
        } else goLate();
    } else {
        if (ok) {
            J.late = J.shift;
            if (J.shift < J.lateMax) { ++J.shift; J.phase = Phase::TrialLoad; }
            else finishClick(true);
        } else finishClick(true);
    }
}

void setupClick() {                                    // caps for the click J.k, once the state is saved
    auto const& a = J.orig[J.presses[J.k]];
    size_t const i = J.presses[J.k];
    int prevFrame = -1;
    for (size_t j = i; j-- > 0;) if (J.orig[j].frame < a.frame) { prevFrame = J.orig[j].frame; break; }
    J.releaseIdx = SIZE_MAX;
    for (size_t j = i + 1; j < J.orig.size(); ++j)
        if (J.orig[j].button == a.button && J.orig[j].p1 == a.p1 && !J.orig[j].down) { J.releaseIdx = j; break; }
    int const releaseFrame = J.releaseIdx != SIZE_MAX ? J.orig[J.releaseIdx].frame : a.frame;
    int after = -1;                                    // first input after the click's release
    for (size_t j = (J.releaseIdx != SIZE_MAX ? J.releaseIdx : i) + 1; j < J.orig.size(); ++j)
        if (J.orig[j].frame > releaseFrame) { after = J.orig[j].frame; break; }
    J.earlyMax = std::clamp(std::min(kMaxEarly, a.frame - J.cpFrame), 0, kMaxEarly);
    if (prevFrame >= 0) J.earlyMax = std::min(J.earlyMax, std::max(0, a.frame - prevFrame - 1));
    J.lateMax = after >= 0 ? std::clamp(after - releaseFrame - 1, 0, kMaxLate) : kMaxLate;
    J.kind = 0; J.shift = 0; J.early = J.late = 0;
    J.horizon = releaseFrame + kTail;
}

void loadTrial() {
    auto& bot = Bot::get();
    g_died = false;
    J.pl->loadFromCheckpoint(J.cp);
    int const delta = J.kind == 1 ? -J.shift : J.kind == 2 ? J.shift : 0;
    int const hz = J.horizon + std::max(0, delta);
    std::vector<Action> t;
    for (size_t j = 0; j < J.orig.size(); ++j) {
        auto a = J.orig[j];
        if (a.frame < J.cpFrame) continue;
        if (a.frame > hz + kMaxLate) break;
        a.hasState = 0;                                // no position correction: the run must stand on its own
        if (j == J.presses[J.k] || j == J.releaseIdx) a.frame += delta;
        t.push_back(a);
    }
    std::stable_sort(t.begin(), t.end(), [](Action const& x, Action const& y) { return x.frame < y.frame; });
    bot.actions = std::move(t);
    bot.state = BotState::Playing;
    bot.seek(progressOf(J.pl));
}
}

bool scro::fc::analyzing() { return J.active; }
bool scro::fc::stepping() { return g_stepping; }
void scro::fc::onDeath() { g_died = true; }
int scro::fc::analysisPercent() { return J.active ? g_percent : -1; }
std::string scro::fc::analysisStatus() {
    if (J.active) return fmt::format("Analyzing... {}% (click {} of {})", g_percent, std::min(J.k + 1, J.presses.size()), J.presses.size());
    return g_status;
}

int scro::fc::analyzedWindow(size_t i) {
    auto& bot = Bot::get();
    if (g_results.empty() || bot.actions.size() != g_sigSize || bot.actions.empty() || bot.actions.back().frame != g_sigLast) return -1;
    return i < g_results.size() ? g_results[i].window : -1;
}

void scro::fc::cancelAnalysis() {
    if (!J.active) return;
    g_status = "Analysis cancelled";
    endJob(false);
}

void scro::fc::startAnalysis() {
    auto fail = [](char const* why) { g_status = why; Notification::create(why, NotificationIcon::Warning)->show(); };
    auto& bot = Bot::get();
    auto* pl = PlayLayer::get();
    static auto* noclip = &scro::find("noclip");
    static auto* freeze = &scro::find("freeze");
    static auto* fstep = &scro::find("framestep");
    if (J.active) return;
    if (!pl) return fail("Open the level first");
    if (bot.actions.empty()) return fail("Record or load a macro first");
    if (bot.state == BotState::Recording) return fail("Stop recording first");
    if (noclip->b) return fail("Turn off No Clip first");
    if (freeze->b || fstep->b) return fail("Turn off Freeze / Frame Step first");

    J = Job();
    J.active = true;
    J.pl = pl;
    J.orig = bot.actions;
    J.res.assign(J.orig.size(), ClickResult());
    for (size_t i = 0; i < J.orig.size(); ++i) if (J.orig[i].down) J.presses.push_back(i);
    if (J.presses.empty()) { J.active = false; return fail("The macro has no clicks"); }
    g_died = false;
    g_percent = 0;
    g_status = "Analyzing...";
    pl->setVisible(false);                             // nothing is drawn while it runs
    bot.actions = J.orig;
    bot.state = BotState::Playing;
    pl->resetLevelFromStart();
    J.phase = Phase::Sweep;
}

void scro::fc::analyzeFrame() {
    if (!J.active) return;
    if (PlayLayer::get() != J.pl) { J.active = false; g_percent = -1; g_status = "Analysis stopped (left the level)"; return; }
    auto deadline = Clock::now() + std::chrono::milliseconds(10);
    while (J.active && Clock::now() < deadline) {
        switch (J.phase) {
        case Phase::Boot:
        case Phase::Sweep: {
            if (J.k >= J.presses.size()) {                 // all clicks measured
                int measured = 0, perfect = 0;
                for (auto& r : J.res) if (r.window >= 0) { ++measured; if (r.window <= 1) ++perfect; }
                g_status = fmt::format("Analyzed {} of {} clicks ({} frame perfect)", measured, J.presses.size(), perfect);
                endJob(true);
                return;
            }
            int const press = J.orig[J.presses[J.k]].frame;
            int const now = progressOf(J.pl);
            if (now > press) { ++J.k; break; }             // several clicks on one frame: measured once
            int const target = std::max(now, press - kMaxEarly);
            auto st = stepTo(target, deadline);
            if (st == StepStatus::OutOfTime) return;
            if (st == StepStatus::Died) { stopWith(fmt::format("Macro died at frame {} (click {}); analysis stopped", progressOf(J.pl), J.k + 1)); return; }
            J.cp = J.pl->createCheckpoint();
            J.cpFrame = progressOf(J.pl);
            setupClick();
            J.phase = Phase::TrialLoad;
            break;
        }
        case Phase::TrialLoad:
            loadTrial();
            if (progressOf(J.pl) != J.cpFrame) { stopWith("Could not restore the saved state; analysis stopped"); return; }
            J.phase = Phase::TrialRun;
            break;
        case Phase::TrialRun: {
            int const hz = J.horizon + (J.kind == 2 ? J.shift : 0);
            auto st = stepTo(hz, deadline);
            if (st == StepStatus::OutOfTime) return;
            nextTrial(st == StepStatus::Reached);
            break;
        }
        }
    }
}

// ---- keep the analyzed run from touching the real game ------------------------------------------------------
class $modify(ScroAnalyzerPlay, PlayLayer) {
    void update(float dt) {
        if (scro::fc::analyzing() && !scro::fc::stepping()) return;   // the real frame loop pauses while it runs
        PlayLayer::update(dt);
    }
    void destroyPlayer(PlayerObject* p, GameObject* o) {
        if (scro::fc::analyzing()) {
            if (o != m_anticheatSpike) scro::fc::onDeath();
            return;                                                    // no death effects, no reset
        }
        PlayLayer::destroyPlayer(p, o);
    }
    void levelComplete() {
        if (scro::fc::analyzing()) return;
        PlayLayer::levelComplete();
    }
};
