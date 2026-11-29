#include "Bot.hpp"
#include "Macro/Gdr.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>

namespace scro {
Bot& Bot::get() { static Bot b; return b; }

std::filesystem::path Bot::dir() {
    auto p = std::filesystem::path(Mod::get()->getSaveDir().string()) / "macros";
    std::error_code ec;
    std::filesystem::create_directories(p, ec);
    return p;
}

bool Bot::validName(std::string const& name) {
    if (name.empty() || name.size() > 48) return false;
    return std::all_of(name.begin(), name.end(), [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

namespace {
struct Cached {
    std::filesystem::file_time_type time;
    std::uintmax_t size = 0;
    uint32_t inputs = 0;
    bool ok = true;
};
std::map<std::string, Cached>& cache() { static std::map<std::string, Cached> c; return c; }

std::string currentLevelName() {
    if (auto pl = PlayLayer::get(); pl && pl->m_level) return pl->m_level->m_levelName.c_str();
    return {};
}
}

bool Bot::save(std::string const& wanted) {
    if (!validName(wanted) || actions.empty()) return false;
    gdr::Info info;
    if (auto live = currentLevelName(); !live.empty()) levelName = live;
    info.levelName = levelName;
    if (!gdr::write(dir() / (wanted + ".gdr"), actions, info)) return false;
    cache().erase((dir() / (wanted + ".gdr")).string());
    name = wanted;
    return true;
}

bool Bot::load(std::string const& wanted) {
    if (!validName(wanted)) return false;
    std::vector<Action> tmp;
    gdr::Info info;
    if (!gdr::read(dir() / (wanted + ".gdr"), tmp, info) || tmp.empty()) return false;
    actions = std::move(tmp);
    levelName = info.levelName;
    index = 0;
    name = wanted;
    return true;
}

bool Bot::remove(std::string const& wanted) {
    if (!validName(wanted)) return false;
    std::error_code ec;
    auto path = dir() / (wanted + ".gdr");
    bool ok = std::filesystem::remove(path, ec);
    cache().erase(path.string());
    if (ok && name == wanted) name.clear();
    return ok && !ec;
}

bool Bot::rename(std::string const& from, std::string const& to) {
    if (!validName(to)) return false;
    if (from == to) return true;
    if (from.empty() || !validName(from)) { name = to; return true; }     // not saved yet: only the name changes
    auto src = dir() / (from + ".gdr");
    auto dst = dir() / (to + ".gdr");
    std::error_code ec;
    if (!std::filesystem::exists(src, ec)) { name = to; return true; }
    if (std::filesystem::exists(dst, ec)) return false;                       // never overwrite another macro
    std::filesystem::rename(src, dst, ec);
    if (ec) return false;
    cache().erase(src.string());
    if (name == from) name = to;
    return true;
}

std::vector<MacroInfo> Bot::list() {
    std::vector<MacroInfo> out;
    std::error_code ec;
    for (auto& e : std::filesystem::directory_iterator(dir(), ec)) {
        if (e.path().extension() != ".gdr") continue;
        MacroInfo info;
        info.name = e.path().stem().string();
        if (!validName(info.name)) continue;                  // the menu can only rename and open simple names
        std::error_code e1, e2;
        auto time = std::filesystem::last_write_time(e.path(), e1);
        auto size = std::filesystem::file_size(e.path(), e2);
        auto key = e.path().string();
        auto it = cache().find(key);
        if (it == cache().end() || it->second.time != time || it->second.size != size) {
            Cached c;
            c.time = time;
            c.size = size;
            std::vector<Action> tmp;
            gdr::Info gi;
            c.ok = gdr::read(e.path(), tmp, gi);
            c.inputs = static_cast<uint32_t>(tmp.size());
            it = cache().insert_or_assign(key, c).first;
        }
        info.inputs = it->second.inputs;
        info.ok = it->second.ok;
        out.push_back(std::move(info));
    }
    std::sort(out.begin(), out.end(), [](MacroInfo const& a, MacroInfo const& b) { return a.name < b.name; });
    return out;
}

std::string Bot::suggestName() {
    std::string base = "macro";
    std::string clean;
    for (char c : currentLevelName()) {
        if (std::isalnum(static_cast<unsigned char>(c))) clean += c;
        if (clean.size() >= 24) break;
    }
    if (!clean.empty()) base = clean;
    for (int i = 1; i < 1000; ++i) {
        auto candidate = fmt::format("{}_{:02}", base, i);
        std::error_code ec;
        if (!std::filesystem::exists(dir() / (candidate + ".gdr"), ec)) return candidate;
    }
    return base;
}

int Bot::lastFrame() const { return actions.empty() ? 0 : actions.back().frame; }

void Bot::seek(int frame) {
    index = std::lower_bound(actions.begin(), actions.end(), frame,
        [](Action const& a, int fr) { return a.frame < fr; }) - actions.begin();
}

PState grab(PlayerObject* p) {
    if (!p) return {0, 0, 0, 0};
    return {p->getPositionX(), p->getPositionY(), p->getRotation(), static_cast<float>(p->m_yVelocity)};
}

void apply(PlayerObject* p, PState const& s) {
    if (!p) return;
    p->setPosition({s.x, s.y});
    p->setRotation(s.rot);
    p->m_yVelocity = s.yv;
}
}
