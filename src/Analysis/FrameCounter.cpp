#include "Analysis/FrameCounter.hpp"
#include "Core/Tick.hpp"
#include "Labels/Labels.hpp"
#include "Macro/Bot.hpp"
#include "Macro/MsgPack.hpp"
#include "UI/Style.hpp"
#include <Geode/modify/PlayLayer.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fmt/format.h>
#include <fstream>
#include <type_traits>
using namespace scro;
using Clock = std::chrono::steady_clock;

namespace {
constexpr int kBins = scro::fc::kBins;
char const* const kNames[kBins] = {"0-1", "2", "3", "4", "5-6", "7-8", "9-12"};
// Match the reference palette: red, orange, yellow, white, green, cyan, purple.
ccColor3B const kColors[kBins] = {
    {244, 68, 95}, {255, 180, 92}, {255, 242, 122}, {255, 255, 255},
    {131, 242, 141}, {139, 216, 255}, {146, 125, 255},
};
constexpr int kSampleEvery = 120;           // steps between two samples of the player
constexpr float kMaxTailSeconds = 30.f;     // how long (in real time) the level may keep going after the macro has ended

int binOf(int w) {
    if (w <= 1) return 0;
    if (w == 2) return 1;
    if (w == 3) return 2;
    if (w == 4) return 3;
    if (w <= 6) return 4;
    if (w <= 8) return 5;
    return 6;
}

struct Sample { int frame; PState a, b; };

struct State {
    fc::Phase phase = fc::Phase::Off;
    int bins[kBins] = {};
    int clicks = 0;
    bool dirty = true;

    Clock::time_point start;
    float limit = 0.f;
    float percent = 0.f;
    int frame = 0;
    std::string error;

    std::vector<Sample> samples;
    size_t sampleIndex = 0;
    int lastSample = -1;
    bool tailing = false;                   // the macro has run out of inputs
    Clock::time_point tailStart;

    bool muted = false;
    float savedSfx = 1.f;

    std::string file, level;
    int objects = 0, frames = 0;
    float seconds = 0.f;
} g;

struct Hud {
    Ref<CCNode> root;
    CCLabelBMFont* name[kBins] = {};
    CCLabelBMFont* value[kBins] = {};
    CCLabelBMFont* total = nullptr;
} g_hud;

template <class C> size_t countOf(C const& c) {
    if constexpr (std::is_pointer_v<std::remove_cvref_t<C>>) return c ? static_cast<size_t>(c->count()) : 0;
    else return c.size();
}

std::string levelNameOf(PlayLayer* pl) {
    return pl && pl->m_level ? std::string(pl->m_level->m_levelName.c_str()) : std::string();
}

PauseLayer* pauseLayer() {
    auto scene = CCDirector::get()->getRunningScene();
    return scene ? scene->getChildByType<PauseLayer>(0) : nullptr;
}

float secondsSince(Clock::time_point t) {
    return std::chrono::duration<float>(Clock::now() - t).count();
}

void mute(bool on) {
    auto* fm = FMODAudioEngine::sharedEngine();
    if (!fm) return;
    if (on && !g.muted) {
        g.savedSfx = fm->getEffectsVolume();
        fm->setEffectsVolume(0.f);
        g.muted = true;
    } else if (!on && g.muted) {
        fm->setEffectsVolume(g.savedSfx);
        g.muted = false;
    }
}

void zeroCounters() {
    for (int& b : g.bins) b = 0;
    g.clicks = 0;
    g.dirty = true;
}

void correct(PlayerObject* p, PState const& s) {
    if (!p) return;
    auto now = grab(p);
    if (std::fabs(now.x - s.x) > 0.5f || std::fabs(now.y - s.y) > 0.5f) apply(p, s);
}

// ---- cues -------------------------------------------------------------------------------------

void spawnRing(PlayerObject* p, ccColor3B c) {
    auto* parent = p ? p->getParent() : nullptr;
    if (!parent) return;

    auto ring = CCDrawNode::create();
    constexpr int segments = 48;
    constexpr float radius = 16.f;
    constexpr float thickness = 3.5f;
    constexpr float tau = 6.28318530718f;
    auto color = ccc4f(c.r / 255.f, c.g / 255.f, c.b / 255.f, 1.f);

    // Hollow outline built from short segments; the player stays visible inside.
    for (int i = 0; i < segments; ++i) {
        float const a0 = tau * static_cast<float>(i) / segments;
        float const a1 = tau * static_cast<float>(i + 1) / segments;
        CCPoint const from = {radius * std::cos(a0), radius * std::sin(a0)};
        CCPoint const to = {radius * std::cos(a1), radius * std::sin(a1)};
        ring->drawSegment(from, to, thickness, color);
    }

    ring->setPosition(p->getPosition());
    ring->setScale(1.6f);
    parent->addChild(ring, p->getZOrder() + 5);
    ring->runAction(CCEaseExponentialOut::create(CCScaleTo::create(0.14f, 1.f)));
    ring->runAction(CCSequence::create(CCDelayTime::create(1.8f), CCRemoveSelf::create(), nullptr));
}

void playClick(int window) {
    float t = static_cast<float>(std::clamp(window, 1, 12) - 1) / 11.f;      // 0 = tightest, 1 = most room
    float speed = 0.55f + 1.2f * t;                                          // low pitch .. high pitch
    if (auto* fmod = FMODAudioEngine::sharedEngine()) fmod->playEffect("playSound_01.ogg", speed, 0.f, 0.5f);
}

void buildHud(CCNode* hud) {
    auto win = CCDirector::get()->getWinSize();
    float const scale = style::kMobile ? 0.34f : 0.30f;
    float const row = style::kMobile ? 14.f : 13.f;
    g_hud.root = CCNode::create();
    g_hud.root->setPosition(6.f, win.height - 48.f);
    for (int i = 0; i < kBins; ++i) {
        float y = -static_cast<float>(i) * row;
        auto name = CCLabelBMFont::create(fmt::format("{}:", kNames[i]).c_str(), "bigFont.fnt");
        name->setScale(scale);
        name->setColor(kColors[i]);
        name->setAnchorPoint({0.f, 0.5f});
        name->setPosition(0.f, y);
        g_hud.root->addChild(name);
        g_hud.name[i] = name;
        auto value = CCLabelBMFont::create("0", "bigFont.fnt");
        value->setScale(scale);
        value->setColor(kColors[i]);
        value->setAnchorPoint({1.f, 0.5f});
        value->setPosition(54.f, y);
        g_hud.root->addChild(value);
        g_hud.value[i] = value;
    }
    g_hud.total = CCLabelBMFont::create("Clicks: 0", "bigFont.fnt");
    g_hud.total->setScale(scale * 0.8f);
    g_hud.total->setColor({170, 170, 170});
    g_hud.total->setAnchorPoint({0.f, 0.5f});
    g_hud.total->setPosition(0.f, -static_cast<float>(kBins) * row - 2.f);
    g_hud.root->addChild(g_hud.total);
    hud->addChild(g_hud.root);
    g.dirty = true;
}

void counterTick(PlayLayer* pl, float, bool) {
    if (g.phase != fc::Phase::Playing) {
        if (g_hud.root) { g_hud.root->removeFromParent(); g_hud.root = nullptr; }
        return;
    }
    auto hud = labels::hud(pl);
    if (!g_hud.root || g_hud.root->getParent() != hud) buildHud(hud);
    if (!g.dirty) return;
    g.dirty = false;
    for (int i = 0; i < kBins; ++i) g_hud.value[i]->setString(fmt::format("{}", g.bins[i]).c_str());
    g_hud.total->setString(fmt::format("Clicks: {}", g.clicks).c_str());
}
tick::Reg regCounter(counterTick);

// ---- .fcm files -------------------------------------------------------------------------------

std::filesystem::path fcmPath(std::string const& name) { return Bot::dir() / (name + ".fcm"); }

bool writeFile(std::string const& name) {
    auto& bot = Bot::get();
    mp::Value root = mp::Value::map();
    root.set("fcm", mp::Value::integer(1));
    root.set("macro", mp::Value::str(bot.name));
    mp::Value level = mp::Value::map();
    level.set("name", mp::Value::str(g.level));
    level.set("objects", mp::Value::integer(g.objects));
    root.set("level", std::move(level));
    root.set("frames", mp::Value::integer(g.frames));
    root.set("seconds", mp::Value::real(g.seconds));
    root.set("clicks", mp::Value::integer(g.clicks));
    mp::Value bins = mp::Value::array();
    for (int b : g.bins) bins.push(mp::Value::integer(b));
    root.set("bins", std::move(bins));
    mp::Value inputs = mp::Value::array();
    for (auto const& a : bot.actions) {
        mp::Value row = mp::Value::array();
        row.push(mp::Value::integer(a.frame));
        row.push(mp::Value::integer(a.button));
        row.push(mp::Value::integer(a.down));
        row.push(mp::Value::integer(a.p1));
        inputs.push(std::move(row));
    }
    root.set("inputs", std::move(inputs));
    mp::Value samples = mp::Value::array();
    for (auto const& s : g.samples) {
        mp::Value row = mp::Value::array();
        row.push(mp::Value::integer(s.frame));
        for (PState const* p : {&s.a, &s.b}) {
            row.push(mp::Value::real(p->x));
            row.push(mp::Value::real(p->y));
            row.push(mp::Value::real(p->rot));
            row.push(mp::Value::real(p->yv));
        }
        samples.push(std::move(row));
    }
    root.set("samples", std::move(samples));

    auto bytes = mp::encode(root);
    std::ofstream f(fcmPath(name), std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<char const*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return f.good();
}

bool finite(PState const& s) {
    return std::isfinite(s.x) && std::isfinite(s.y) && std::isfinite(s.rot) && std::isfinite(s.yv);
}

// ---- reading ----------------------------------------------------------------------------------

void fail(std::string message) {
    g.phase = fc::Phase::Failed;
    g.error = std::move(message);
    Bot::get().state = BotState::Idle;
    mute(false);
}

void finishRead(PlayLayer* pl) {
    auto& bot = Bot::get();
    mute(false);
    bot.state = BotState::Idle;
    g.seconds = secondsSince(g.start);
    g.frames = Bot::get().frame;
    g.level = levelNameOf(pl);
    g.objects = static_cast<int>(countOf(pl->m_objects));
    g.phase = fc::Phase::Ready;
    g.file.clear();
    std::string name = bot.name.empty() ? bot.suggestName() : bot.name;
    if (writeFile(name)) g.file = name;
    else g.error = "The .fcm file could not be saved.";
}

bool sameLevel(PlayLayer* pl) {
    return g.level == levelNameOf(pl) && g.objects == static_cast<int>(countOf(pl->m_objects));
}
}

// ---- public -----------------------------------------------------------------------------------

char const* scro::fc::binName(int bin) { return kNames[std::clamp(bin, 0, kBins - 1)]; }
ccColor3B scro::fc::binColor(int bin) { return kColors[std::clamp(bin, 0, kBins - 1)]; }

scro::fc::Phase scro::fc::phase() { return g.phase; }
bool scro::fc::enabled() { return g.phase == Phase::Reading || g.phase == Phase::Playing; }
bool scro::fc::reading() { return g.phase == Phase::Reading; }
bool scro::fc::holding() { return g.phase == Phase::Ready || g.phase == Phase::Failed; }

scro::fc::Status scro::fc::status() {
    Status s;
    s.phase = g.phase;
    s.percent = g.percent;
    s.frame = g.frame;
    s.elapsed = g.phase == Phase::Reading ? secondsSince(g.start) : g.seconds;
    s.limit = g.limit;
    s.error = g.error;
    s.file = g.file;
    s.level = g.level;
    s.frames = g.frames;
    s.seconds = g.seconds;
    for (int i = 0; i < kBins; ++i) s.bins[i] = g.bins[i];
    s.clicks = g.clicks;
    return s;
}

void scro::fc::reset() { zeroCounters(); }

bool scro::fc::beginRead(std::string& error) {
    auto pl = PlayLayer::get();
    if (!pl) { error = "Open a level first."; return false; }
    auto pause = pauseLayer();
    if (!pause) { error = "Pause the level first. The Frame Counter only works from the pause menu."; return false; }
    auto& bot = Bot::get();
    if (bot.actions.empty()) { error = "Load a macro in the Auto tab first."; return false; }
    if (pl->m_isPracticeMode) { error = "Turn practice mode off first. The read starts at the beginning of the level."; return false; }

    int const length = pl->m_level ? static_cast<int>(pl->m_level->m_levelLength) : 0;
    g.limit = length >= 4 ? 15.f * 60.f : length == 3 ? 7.f * 60.f : 3.f * 60.f;
    g.error.clear();
    g.file.clear();
    g.samples.clear();
    g.sampleIndex = 0;
    g.lastSample = -1;
    g.tailing = false;
    g.frame = 0;
    g.percent = 0.f;
    g.seconds = 0.f;
    g.level = levelNameOf(pl);
    zeroCounters();

    mute(true);
    bot.state = BotState::Playing;
    bot.index = 0;
    bot.assistedRun = true;
    g.phase = Phase::Reading;
    g.start = Clock::now();
    pause->onRestart(nullptr);
    return true;
}

void scro::fc::beforeStep(GJBaseGameLayer* layer) {
    if (g.phase != Phase::Reading && g.phase != Phase::Playing) return;
    int const frame = Bot::get().frame;
    if (g.phase == Phase::Reading) {
        if (frame % kSampleEvery == 0 && frame > g.lastSample) {
            g.lastSample = frame;
            g.samples.push_back({frame, grab(layer->m_player1), grab(layer->m_player2)});
        }
        return;
    }
    while (g.sampleIndex < g.samples.size() && g.samples[g.sampleIndex].frame <= frame) {
        auto const& s = g.samples[g.sampleIndex++];
        correct(layer->m_player1, s.a);
        if (layer->m_gameState.m_isDualMode) correct(layer->m_player2, s.b);
    }
}

void scro::fc::afterStep(PlayLayer* pl) {
    if (g.phase != Phase::Reading || !pl) return;
    g.frame = Bot::get().frame;
    g.percent = pl->getCurrentPercent();
    if (pl->m_player1 && pl->m_player1->m_isDead) {
        fail(fmt::format("The macro dies at step {} ({:.0f}%). Fix it in the Editor, then read again.", g.frame, g.percent));
        return;
    }
    if (secondsSince(g.start) > g.limit) {
        fail(fmt::format("Reading took longer than {} minutes, so it was stopped.", static_cast<int>(g.limit / 60.f)));
        return;
    }
    // After the last input the level may still need a while (and the end animation runs in real time),
    // so this is measured in real time, not in steps.
    if (Bot::get().state != BotState::Playing) {
        if (!g.tailing) { g.tailing = true; g.tailStart = Clock::now(); }
        else if (secondsSince(g.tailStart) > kMaxTailSeconds) {
            fail("The macro ends before the level does.");
            return;
        }
    }
}

bool scro::fc::onLevelComplete() {
    if (g.phase != Phase::Reading) return false;
    if (auto pl = PlayLayer::get()) finishRead(pl);
    else fail("The level was closed.");
    return true;
}

void scro::fc::levelReset(int frame) {
    if (g.phase == Phase::Reading) return;
    if (frame == 0) zeroCounters();
    g.sampleIndex = 0;
    while (g.sampleIndex < g.samples.size() && g.samples[g.sampleIndex].frame < frame) ++g.sampleIndex;
    // the macro finished and the player restarted by hand: the Frame Counter run is over
    if (g.phase == Phase::Playing && Bot::get().state != BotState::Playing) g.phase = Phase::Off;
}

void scro::fc::cancel() {
    auto const before = g.phase;
    mute(false);
    g.phase = Phase::Off;
    g.error.clear();
    Bot::get().state = BotState::Idle;
    g.dirty = true;
    if (before != Phase::Off && before != Phase::Playing) {
        if (auto pl = PlayLayer::get()) pl->resetLevel();
    }
}

void scro::fc::forget() {
    mute(false);
    g.phase = Phase::Off;
    g.error.clear();
    g.samples.clear();
    g.sampleIndex = 0;
}

std::vector<std::string> scro::fc::files() {
    std::vector<std::string> out;
    std::error_code ec;
    for (auto& e : std::filesystem::directory_iterator(Bot::dir(), ec)) {
        if (e.path().extension() != ".fcm") continue;
        auto name = e.path().stem().string();
        if (Bot::validName(name)) out.push_back(std::move(name));
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool scro::fc::removeFile(std::string const& name) {
    if (!Bot::validName(name)) return false;
    std::error_code ec;
    bool ok = std::filesystem::remove(fcmPath(name), ec);
    if (ok && g.file == name) g.file.clear();
    return ok && !ec;
}

bool scro::fc::loadFile(std::string const& name, std::string& error) {
    if (!Bot::validName(name)) { error = "That name is not valid."; return false; }
    std::error_code ec;
    auto size = std::filesystem::file_size(fcmPath(name), ec);
    if (ec || size < 8 || size > 64ull * 1024 * 1024) { error = "That file could not be opened."; return false; }
    std::ifstream f(fcmPath(name), std::ios::binary);
    std::vector<std::uint8_t> bytes(static_cast<size_t>(size));
    if (!f || !f.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size))) {
        error = "That file could not be read.";
        return false;
    }
    mp::Value root;
    if (!mp::decode(bytes, root) || root.type != mp::Value::Type::Map || !root.get("fcm") ||
        !root.get("inputs") || root.get("inputs")->type != mp::Value::Type::Array) {
        error = "That is not a Frame Counter file.";
        return false;
    }

    std::vector<Action> actions;
    for (auto const& row : root.get("inputs")->a) {
        if (row.type != mp::Value::Type::Array || row.a.size() < 4) { error = "The file is damaged."; return false; }
        Action a{};
        auto frame = row.a[0].integerOr(-1);
        if (frame < 0 || frame > 400'000'000) { error = "The file is damaged."; return false; }
        a.frame = static_cast<int32_t>(frame);
        a.button = static_cast<int32_t>(row.a[1].integerOr(1));
        a.down = row.a[2].integerOr(0) ? 1 : 0;
        a.p1 = row.a[3].integerOr(1) ? 1 : 0;
        if (!actions.empty() && a.frame < actions.back().frame) { error = "The file is damaged."; return false; }
        actions.push_back(a);
    }
    std::vector<Sample> samples;
    if (auto list = root.get("samples"); list && list->type == mp::Value::Type::Array) {
        for (auto const& row : list->a) {
            if (row.type != mp::Value::Type::Array || row.a.size() < 9) { error = "The file is damaged."; return false; }
            Sample s{};
            s.frame = static_cast<int>(row.a[0].integerOr(-1));
            auto read = [&](size_t at, PState& p) {
                p = {static_cast<float>(row.a[at].number()), static_cast<float>(row.a[at + 1].number()),
                     static_cast<float>(row.a[at + 2].number()), static_cast<float>(row.a[at + 3].number())};
            };
            read(1, s.a);
            read(5, s.b);
            if (s.frame < 0 || !finite(s.a) || !finite(s.b)) { error = "The file is damaged."; return false; }
            if (!samples.empty() && s.frame < samples.back().frame) { error = "The file is damaged."; return false; }
            samples.push_back(s);
        }
    }
    if (actions.empty()) { error = "The file has no inputs."; return false; }

    auto& bot = Bot::get();
    bot.actions = std::move(actions);
    bot.index = 0;
    bot.name = root.get("macro") && root.get("macro")->type == mp::Value::Type::Str && Bot::validName(root.get("macro")->s)
        ? root.get("macro")->s : std::string();
    g.samples = std::move(samples);
    g.sampleIndex = 0;
    g.error.clear();
    g.file = name;
    g.frames = root.get("frames") ? static_cast<int>(root.get("frames")->integerOr(0)) : 0;
    g.seconds = root.get("seconds") ? static_cast<float>(root.get("seconds")->number()) : 0.f;
    g.level.clear();
    g.objects = 0;
    if (auto lv = root.get("level"); lv && lv->type == mp::Value::Type::Map) {
        if (auto nm = lv->get("name"); nm && nm->type == mp::Value::Type::Str) g.level = nm->s;
        if (auto ob = lv->get("objects")) g.objects = static_cast<int>(ob->integerOr(0));
    }
    for (int& b : g.bins) b = 0;
    if (auto list = root.get("bins"); list && list->type == mp::Value::Type::Array)
        for (size_t i = 0; i < list->a.size() && i < static_cast<size_t>(kBins); ++i) g.bins[i] = static_cast<int>(list->a[i].integerOr(0));
    g.clicks = 0;
    for (int b : g.bins) g.clicks += b;
    // Newer .fcm files preserve isolated clicks that have no measurable
    // neighbouring press. Older files remain compatible via the bin sum.
    if (auto total = root.get("clicks"))
        g.clicks = static_cast<int>(total->integerOr(g.clicks));
    g.phase = Phase::Ready;
    return true;
}

bool scro::fc::startPlay(std::string& error) {
    auto pl = PlayLayer::get();
    if (!pl) { error = "Open a level first."; return false; }
    if (g.phase != Phase::Ready) { error = "Read a level or open a .fcm file first."; return false; }
    if (!sameLevel(pl)) { error = "This file was read on a different level."; return false; }
    auto& bot = Bot::get();
    if (bot.actions.empty()) { error = "The file has no inputs."; return false; }

    g.phase = Phase::Playing;
    g.sampleIndex = 0;
    zeroCounters();
    bot.state = BotState::Playing;
    bot.index = 0;
    bot.assistedRun = true;
    if (auto pause = pauseLayer()) pause->onRestart(nullptr);
    else pl->resetLevel();
    return true;
}

bool scro::fc::squares() { return Mod::get()->getSavedValue<bool>("fc-squares", true); }
bool scro::fc::sound() { return Mod::get()->getSavedValue<bool>("fc-sound", true); }
void scro::fc::setSquares(bool on) { Mod::get()->setSavedValue<bool>("fc-squares", on); }
void scro::fc::setSound(bool on) { Mod::get()->setSavedValue<bool>("fc-sound", on); }

void scro::fc::pressed(int window, PlayerObject* player) {
    if (g.phase != Phase::Reading && g.phase != Phase::Playing) return;
    ++g.clicks;
    g.dirty = true;
    // Only classify measured press spacings represented by the current bins.
    // Zero/negative values and values above 12 remain unclassified; do not
    // squeeze them into the 0-1 or 9-12 groups and distort the distribution.
    if (window <= 0 || window > 12) return;
    int w = window;
    int b = binOf(w);
    g.bins[b]++;
    if (g.phase != Phase::Playing) return;
    if (squares()) spawnRing(player, kColors[b]);
    if (sound()) playClick(w);
}

class $modify(ScroFcLevel, PlayLayer) {
    void resetLevel() {
        PlayLayer::resetLevel();
        scro::fc::levelReset(scro::Bot::get().frame);
    }
    void levelComplete() {
        if (scro::fc::onLevelComplete()) return;     // while reading, the end of the level is not shown
        PlayLayer::levelComplete();
    }
    void onQuit() {
        scro::fc::forget();
        PlayLayer::onQuit();
    }
};
