#include "Analysis/FrameCounter.hpp"
#include "Hacks/FrameStep.hpp"
#include "Macro/Bot.hpp"
#include "Macro/Editor.hpp"
#include "Notifications/Notify.hpp"
#include "UI/Pages.hpp"
#include <algorithm>

namespace scro::ui {
using namespace style;

namespace {
int g_sub = 0;                      // 0 = Macro, 1 = Frame Counter
std::string g_confirmMacro;         // macro whose Del was tapped once
std::string g_confirmFcm;           // same for a .fcm file

PauseLayer* pauseLayer() {
    auto scene = CCDirector::get()->getRunningScene();
    return scene ? scene->getChildByType<PauseLayer>(0) : nullptr;
}

void restartLevel() {
    auto pl = PlayLayer::get();
    if (!pl) return;
    if (auto pause = pauseLayer()) pause->onRestart(nullptr);
    else pl->resetLevel();
}

// Starts or stops recording / playback. Both begin from a fresh start of the level.
void toggleMode(Overlay* o, BotState wanted) {
    auto& bot = Bot::get();
    if (bot.state == wanted) {
        bot.state = BotState::Idle;
        o->refresh();
        return;
    }
    if (fc::phase() != fc::Phase::Off) return scro::notify("Finish the Frame Counter first", false);
    if (!PlayLayer::get()) return scro::notify("Open a level first", false);
    if (wanted == BotState::Playing && bot.actions.empty()) return scro::notify("Load a macro first", false);

    if (wanted == BotState::Recording) {
        bot.actions.clear();
        bot.name.clear();
        bot.levelName.clear();
        bot.assistedRun = false;
        Editor::get().reset();
    } else {
        bot.assistedRun = true;
    }
    bot.state = wanted;
    bot.index = 0;
    o->hide();
    restartLevel();
}

void saveMacro(Overlay* o, bool asNew) {
    auto& bot = Bot::get();
    if (bot.state != BotState::Idle) return scro::notify("Stop the macro first", false);
    if (bot.actions.empty()) return scro::notify("Nothing to save", false);
    std::string name = (asNew || bot.name.empty()) ? bot.suggestName() : bot.name;
    bool ok = bot.save(name);
    if (ok) Editor::get().markSaved();
    scro::notify(ok ? "Saved " + name + ".gdr" : "Could not save", ok);
    o->refresh();
}

// ---- Macro --------------------------------------------------------------------------------

void macroSection(Page& p, Overlay* o) {
    auto const& t = theme();
    auto& bot = Bot::get();
    auto pl = PlayLayer::get();
    bool const rec = bot.state == BotState::Recording;
    bool const play = bot.state == BotState::Playing;
    bool const idle = bot.state == BotState::Idle;

    ccColor4B statusColor = rec ? ccColor4B{255, 110, 110, 255} : play ? ccColor4B{110, 220, 160, 255} : t.text;
    p.rowLabel(rec ? "Recording" : play ? "Playing" : "Idle", statusColor);
    double seconds = static_cast<double>(bot.lastFrame()) / Editor::kStepsPerSecond;
    p.rowLabel(fmt::format("{} inputs  {:.1f}s", bot.actions.size(), seconds), t.muted);

    std::string shown = bot.name.empty() ? std::string("not saved") : bot.name + ".gdr";
    p.rowWithCells(shown, nullptr, {
        {"Rename", Btn::Normal, idle ? std::function<void()>([o] {
            auto& b = Bot::get();
            startRename(*o, b.name.empty() ? b.suggestName() : b.name, [](std::string const& n) {
                auto& bb = Bot::get();
                bool ok = bb.rename(bb.name, n);
                scro::notify(ok ? "Named " + n : "That name is taken", ok);
            });
        }) : std::function<void()>()},
    }, kSize.row * 3.2f);

    p.rowHeading("Record");
    p.rowCells({
        {rec ? "Stop" : "Record", rec ? Btn::Danger : Btn::Accent, [o] { toggleMode(o, BotState::Recording); }},
        {play ? "Stop" : "Play", play ? Btn::Danger : Btn::Normal, [o] { toggleMode(o, BotState::Playing); }},
    });
    bool have = !bot.actions.empty() && idle;
    p.rowCells({
        {"Save", Btn::Normal, have ? std::function<void()>([o] { saveMacro(o, false); }) : std::function<void()>()},
        {"Save New", Btn::Normal, have ? std::function<void()>([o] { saveMacro(o, true); }) : std::function<void()>()},
        {"Clear", Btn::Normal, have ? std::function<void()>([o] {
            auto& b = Bot::get();
            b.actions.clear();
            b.name.clear();
            Editor::get().reset();
            o->refresh();
        }) : std::function<void()>()},
    });

    // controls that only make sense inside a level
    if (pl) {
        p.rowHeading("Level");
        bool paused = pauseLayer() != nullptr;
        p.rowCells({
            {paused ? "Resume" : "Pause", Btn::Normal, [o] {
                auto level = PlayLayer::get();
                if (!level) return;
                if (auto pause = pauseLayer()) pause->onResume(nullptr);
                else level->pauseGame(false);
                o->refresh();
            }},
            {"Restart", Btn::Normal, [] { restartLevel(); }},
        });
        if (scro::stepper::frozen()) p.rowAction("Step", Btn::Accent, [] { scro::stepper::request(); });
        if (pl->m_isPracticeMode) {
            p.rowCells({
                {"Check +", Btn::Normal, [] {
                    if (auto level = PlayLayer::get(); level && level->m_uiLayer) level->m_uiLayer->onCheck(nullptr);
                }},
                {"Check -", Btn::Normal, [] {
                    if (auto level = PlayLayer::get(); level && level->m_uiLayer) level->m_uiLayer->onDeleteCheck(nullptr);
                }},
            });
        }
    }

    p.rowHeading("Saved .gdr macros");
    auto saved = bot.list();
    if (saved.empty()) p.rowLabel("None yet. Record one, or copy .gdr files into the macro folder.", t.muted);
    float const cellW = kSize.row * 1.9f;
    for (auto const& info : saved) {
        std::string name = info.name;
        bool confirm = g_confirmMacro == name;
        p.rowWithCells(fmt::format("{}{}  {}", name == bot.name ? "> " : "", name, info.ok ? std::to_string(info.inputs) : "?"),
            [o, name, idle] {
                if (!idle) return scro::notify("Stop the macro first", false);
                bool ok = Bot::get().load(name);
                if (ok) Editor::get().reset();
                scro::notify(ok ? "Loaded " + name : "Not a valid .gdr file", ok);
                o->refresh();
            },
            {
                {"Edit", Btn::Normal, [o, name, idle] {
                    if (!idle) return scro::notify("Stop the macro first", false);
                    if (!Bot::get().load(name)) return scro::notify("Not a valid .gdr file", false);
                    Editor::get().reset();
                    o->openWindow("Editor");
                }},
                {confirm ? "Sure?" : "Del", confirm ? Btn::Danger : Btn::Quiet, [o, name, confirm] {
                    if (!confirm) { g_confirmMacro = name; o->refresh(); return; }
                    g_confirmMacro.clear();
                    bool ok = Bot::get().remove(name);
                    scro::notify(ok ? "Deleted " + name : "Could not delete", ok);
                    o->refresh();
                }},
            },
            cellW);
    }
}

// ---- Frame Counter --------------------------------------------------------------------------

void frameCounterSection(Page& p, Overlay* o) {
    auto const& t = theme();
    auto& bot = Bot::get();
    bool const paused = PlayLayer::get() && pauseLayer();
    bool const idle = bot.state == BotState::Idle && fc::phase() == fc::Phase::Off;

    if (!paused) {
        p.rowLabel("Pause a level to use this", ccColor4B{255, 190, 95, 255});
        p.rowLabel("It only works from the pause menu.", t.muted);
    }

    p.rowHeading("Read a level");
    p.rowLabel(bot.actions.empty() ? std::string("No macro loaded") : (bot.name.empty() ? std::string("Unsaved macro") : bot.name + ".gdr"), t.muted);
    bool canRead = paused && idle && !bot.actions.empty();
    p.rowAction("Read level", Btn::Accent, canRead ? std::function<void()>([o] {
        std::string error;
        if (!fc::beginRead(error)) return scro::notify(error, false);
        o->showModal("Frame Counter", true);
    }) : std::function<void()>());
    p.rowLabel("Reading takes up to 3 min (short),", t.muted);
    p.rowLabel("7 min (long) or 15 min (XL).", t.muted);

    p.rowHeading("Saved .fcm files");
    auto files = fc::files();
    if (files.empty()) p.rowLabel("None yet. A read saves one.", t.muted);
    float const cellW = kSize.row * 1.9f;
    for (auto const& name : files) {
        bool confirm = g_confirmFcm == name;
        std::function<void()> play;
        if (paused && idle) play = [o, name] {
            std::string error;
            if (!fc::loadFile(name, error)) return scro::notify(error, false);
            o->showModal("Frame Counter", true);
        };
        p.rowWithCells(name, nullptr, {
            {"Play", Btn::Accent, play},
            {confirm ? "Sure?" : "Del", confirm ? Btn::Danger : Btn::Quiet, [o, name, confirm] {
                if (!confirm) { g_confirmFcm = name; o->refresh(); return; }
                g_confirmFcm.clear();
                bool ok = fc::removeFile(name);
                scro::notify(ok ? "Deleted " + name : "Could not delete", ok);
                o->refresh();
            }},
        }, cellW);
    }

    p.rowHeading("Cues while it plays");
    p.rowToggle("Square", fc::squares(), [o] { fc::setSquares(!fc::squares()); o->setInfo("A square marks every click, coloured by its frame window."); o->refresh(); });
    p.rowToggle("Sound", fc::sound(), [o] { fc::setSound(!fc::sound()); o->setInfo("A sound plays on every click. Fewer frames means a lower pitch."); o->refresh(); });
}
}

void buildAuto(Page& p, Overlay& overlay) {
    Overlay* o = &overlay;
    p.rowCells({
        {"Macro", g_sub == 0 ? Btn::Accent : Btn::Quiet, [o] { g_sub = 0; o->refresh(); }},
        {"Frame Counter", g_sub == 1 ? Btn::Accent : Btn::Quiet, [o] { g_sub = 1; o->refresh(); }},
    });
    if (g_sub == 0) macroSection(p, o);
    else frameCounterSection(p, o);
}
}
