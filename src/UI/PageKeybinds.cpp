#include "UI/Pages.hpp"
#include "Utils/Settings.hpp"
#include "Notifications/Notify.hpp"
#include <algorithm>

namespace scro::ui {
using namespace style;
namespace {
scro::Option* g_capture = nullptr;
std::string keyName(int key) {
    if (!key) return "Unassigned";
    if (key >= 65 && key <= 90) return std::string(1, static_cast<char>(key));
    if (key >= 48 && key <= 57) return std::string(1, static_cast<char>(key));
    if (key == 32) return "Space";
    if (key == 27) return "Esc";
    if (key == 13) return "Enter";
    if (key == 8) return "Backspace";
    return "Key " + std::to_string(key);
}
}

void buildKeybinds(Page& p, Overlay& overlay) {
    Overlay* o = &overlay;
    p.rowHeading(g_capture ? "Press a key to assign. Esc cancels." : "Toggle mods with a keyboard key");
    p.rowLabel("Only toggle settings can be bound. Each key is saved automatically.", theme().muted);
    for (auto* opt : scro::allOptions()) {
        if (opt->kind != scro::Kind::Toggle) continue;
        std::string label = opt->name;
        std::string value = (g_capture == opt) ? "Press key..." : keyName(opt->keybind);
        p.rowWithCells(label, nullptr, {
            {value, g_capture == opt ? Btn::Accent : Btn::Normal, [opt, o] {
                g_capture = opt;
                o->setInfo("Press a key. Escape cancels, Backspace clears.");
                o->refresh();
            }},
            {"Clear", Btn::Quiet, [opt, o] {
                opt->keybind = 0;
                scro::changed();
                o->refresh();
            }}
        }, rowH() * 4.0f);
    }
}

bool keybindKeyDown(int code) {
    if (g_capture) {
        auto* target = g_capture;
        g_capture = nullptr;
        if (code == 27) return true;
        if (code == 8) target->keybind = 0;
        else {
            for (auto* opt : scro::allOptions())
                if (opt != target && opt->keybind == code) opt->keybind = 0;
            target->keybind = code;
        }
        scro::changed();
        return true;
    }
    if (auto* overlay = Overlay::get(); overlay && overlay->isOpen()) return false;
    for (auto* opt : scro::allOptions()) {
        if (opt->kind != scro::Kind::Toggle || !opt->keybind || opt->keybind != code) continue;
        opt->b = !opt->b;
        if (opt->onChange) opt->onChange();
        scro::changed();
        return true;
    }
    return false;
}
}
