#include "Macro/Bot.hpp"
#include "Macro/Editor.hpp"
#include "Notifications/Notify.hpp"
#include "UI/Pages.hpp"
#include <algorithm>

namespace scro::ui {
using namespace style;

namespace {
constexpr int kRowsPerPage = 20;
constexpr int kSteps[] = {1, 5, 10, 30};
int g_stepIndex = 0;                        // how far "Earlier" and "Later" move an input

char const* buttonName(int button) {
    switch (button) {
        case 1: return "Jump";
        case 2: return "Left";
        case 3: return "Right";
        default: return "Other";
    }
}

// Wraps an edit so it only runs while the bot is idle, then redraws the windows.
std::function<void()> guarded(Overlay* o, std::function<void()> edit) {
    return [o, edit = std::move(edit)] {
        if (Bot::get().state != BotState::Idle) return scro::notify("Stop the macro first", false);
        edit();
        o->refresh();
    };
}
}

// A short editor: pick inputs, move them earlier or later, delete them, undo, save.
void buildEditor(Page& p, Overlay& overlay) {
    Overlay* o = &overlay;
    auto const& t = theme();
    auto& bot = Bot::get();
    auto& ed = Editor::get();
    ed.sync();

    if (bot.actions.empty()) {
        p.rowLabel("No macro loaded", t.muted);
        p.rowLabel("Record one, or press Edit on a", t.muted);
        p.rowLabel("saved macro in the Auto window.", t.muted);
        return;
    }
    bool const busy = bot.state != BotState::Idle;
    size_t const picked = ed.selectedCount();
    bool const can = picked > 0 && !busy;
    int const step = kSteps[g_stepIndex];

    std::string title = bot.name.empty() ? "Unsaved macro" : bot.name;
    if (ed.dirty) title += " (edited)";
    p.rowLabel(title, t.text);
    p.rowLabel(fmt::format("{} inputs   {:.1f}s   {} selected", bot.actions.size(),
        static_cast<double>(bot.lastFrame()) / Editor::kStepsPerSecond, picked), t.muted);
    if (busy) p.rowLabel("Stop the macro to edit", ccColor4B{255, 190, 95, 255});
    else if (picked == 0) p.rowLabel("Tap inputs below to select them", t.muted);

    auto edit = [&](bool enabled, std::function<void()> fn) {
        return enabled ? guarded(o, std::move(fn)) : std::function<void()>();
    };

    p.rowHeading("Select");
    p.rowCells({
        {"All", Btn::Normal, [o] { Editor::get().selectAll(true); o->refresh(); }},
        {"None", Btn::Normal, [o] { Editor::get().selectAll(false); o->refresh(); }},
    });

    p.rowHeading("Change the selected inputs");
    p.rowCells({
        {"Earlier", Btn::Normal, edit(can, [step] { Editor::get().nudge(-step); })},
        {"Later", Btn::Normal, edit(can, [step] { Editor::get().nudge(step); })},
        {fmt::format("by {}", step), Btn::Quiet, [o] { g_stepIndex = (g_stepIndex + 1) % 4; o->refresh(); }},
    });
    p.rowCells({
        {"Delete", Btn::Danger, edit(can, [] { Editor::get().remove(); })},
        {"Undo", Btn::Normal, edit(ed.canUndo() && !busy, [] { Editor::get().undo(); })},
        {"Redo", Btn::Normal, edit(ed.canRedo() && !busy, [] { Editor::get().redo(); })},
    });

    p.rowHeading("Keep your changes");
    auto save = [o](bool asNew) {
        return [o, asNew] {
            auto& b = Bot::get();
            if (b.state != BotState::Idle) return scro::notify("Stop the macro first", false);
            std::string name = (asNew || b.name.empty()) ? b.suggestName() : b.name;
            bool ok = b.save(name);
            if (ok) Editor::get().markSaved();
            scro::notify(ok ? "Saved " + name + ".gdr" : "Could not save", ok);
            o->refresh();
        };
    };
    p.rowCells({
        {"Save", Btn::Accent, std::function<void()>(save(false))},
        {"Save New", Btn::Normal, std::function<void()>(save(true))},
    });

    // the inputs, a page at a time
    int const total = static_cast<int>(bot.actions.size());
    int const pages = std::max(1, (total + kRowsPerPage - 1) / kRowsPerPage);
    ed.page = std::clamp(ed.page, 0, pages - 1);
    p.rowHeading(fmt::format("Inputs   page {}/{}", ed.page + 1, pages));
    p.rowCells({
        {"<", Btn::Normal, ed.page > 0 ? std::function<void()>([o] { Editor::get().page--; o->refresh(); }) : std::function<void()>()},
        {">", Btn::Normal, ed.page + 1 < pages ? std::function<void()>([o] { Editor::get().page++; o->refresh(); }) : std::function<void()>()},
    });

    float const w = p.width();
    int const from = ed.page * kRowsPerPage;
    int const to = std::min(total, from + kRowsPerPage);
    for (int i = from; i < to; ++i) {
        auto const& a = bot.actions[static_cast<size_t>(i)];
        bool on = ed.sel[static_cast<size_t>(i)] != 0;
        float y = p.y();
        float h = kSize.row;
        p.box(0.f, y, w, h, t.card);
        if (on) p.box(0.f, y, w, h, withAlpha(t.accent, 70));
        float mark = h * 0.42f;
        p.box(kSize.pad, y + (h - mark) / 2.f, mark, mark, on ? t.accent : t.off);
        std::string what = fmt::format("{} {}{}", a.down ? "Press" : "Release", buttonName(a.button), a.p1 ? "" : "  P2");
        p.text(what, a.down ? t.accent : t.muted, kSize.pad * 2.f + mark + 2.f, y, h);
        p.text(fmt::format("step {}", a.frame), t.text, w - kSize.pad, y, h, 1.f);
        p.tap(0.f, y, w, h, [o, i] { Editor::get().toggle(static_cast<size_t>(i)); o->refresh(); });
        p.skip(h + kSize.gap);
    }
}
}
