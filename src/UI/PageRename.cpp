#include "Macro/Bot.hpp"
#include "Notifications/Notify.hpp"
#include "UI/Pages.hpp"
#include <cctype>

namespace scro::ui {
using namespace style;

namespace {
constexpr size_t kMaxName = 40;

std::string g_text;
bool g_caps = false;
std::function<void(std::string const&)> g_done;

void commit(Overlay* o) {
    if (!Bot::validName(g_text)) return scro::notify("Use letters, numbers, _ or -", false);
    auto done = std::move(g_done);
    std::string text = g_text;
    g_done = nullptr;
    o->closeModal();
    if (done) done(text);
    o->refresh();
}

void cancel(Overlay* o) {
    g_done = nullptr;
    o->closeModal();
}

std::vector<Cell> keyRow(std::string const& keys, Overlay* o) {
    std::vector<Cell> row;
    for (char k : keys) {
        char c = std::isalpha(static_cast<unsigned char>(k)) ? (g_caps ? static_cast<char>(std::toupper(k)) : static_cast<char>(std::tolower(k))) : k;
        row.push_back({std::string(1, c), Btn::Normal, [o, c] {
            if (g_text.size() < kMaxName) g_text += c;
            o->refresh();
        }});
    }
    return row;
}
}

void startRename(Overlay& overlay, std::string const& current, std::function<void(std::string const&)> done) {
    g_text = current;
    g_done = std::move(done);
    overlay.showModal("Rename", false);
}

// Typing on a physical keyboard: letters, digits, Backspace, Enter, Escape.
bool renameKey(int code) {
    auto* o = Overlay::get();
    if (!o) return false;
    if (code >= 65 && code <= 90) {
        if (g_text.size() < kMaxName) g_text += static_cast<char>(g_caps ? code : code + 32);
        return true;
    }
    if (code >= 48 && code <= 57) {
        if (g_text.size() < kMaxName) g_text += static_cast<char>(code);
        return true;
    }
    if (code == 8) {
        if (!g_text.empty()) g_text.pop_back();
        return true;
    }
    if (code == 13) { commit(o); return false; }
    if (code == 27) { cancel(o); return false; }
    return false;
}

void buildRename(Page& p, Overlay& overlay) {
    Overlay* o = &overlay;
    auto const& t = theme();
    p.rowLabel("Rename macro", t.accent);
    p.rowLabel(g_text + "|", t.text);
    p.rowHeading("Letters, numbers, _ and -");
    p.rowCells(keyRow("1234567890", o));
    p.rowCells(keyRow("QWERTYUIOP", o));
    p.rowCells(keyRow("ASDFGHJKL_", o));
    p.rowCells(keyRow("ZXCVBNM-", o));
    p.rowCells({
        {g_caps ? "ABC" : "abc", Btn::Normal, [o] { g_caps = !g_caps; o->refresh(); }},
        {"Delete", Btn::Normal, [o] { if (!g_text.empty()) g_text.pop_back(); o->refresh(); }},
        {"Clear", Btn::Normal, [o] { g_text.clear(); o->refresh(); }},
    });
    p.rowCells({
        {"Cancel", Btn::Quiet, [o] { cancel(o); }},
        {"OK", Btn::Accent, [o] { commit(o); }},
    });
}
}
