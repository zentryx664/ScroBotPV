#include "UI/Overlay.hpp"
#include "Analysis/FrameCounter.hpp"
#include "Hacks/FpsBoost.hpp"
#include "Hacks/FrameStep.hpp"
#include "Macro/Bot.hpp"
#include "UI/Pages.hpp"
#include "Utils/Settings.hpp"
#include <Geode/modify/AppDelegate.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/OverlayManager.hpp>
#include <algorithm>
#include <cmath>

namespace scro::ui {
using namespace style;

namespace {
constexpr float kStarPi = 3.14159265f;
Overlay* g_overlay = nullptr;

scro::Option& menuSize = scro::step("Theme", "uiscale", "Menu Size", "Scales every window.", 100.f, 60.f, 250.f, 10.f, "%", 10);
scro::Option& ballSize = scro::step("Theme", "ballsize", "Ball Size", "Size of the floating ball.", 100.f, 70.f, 150.f, 10.f, "%", 20);
scro::Option& tabResize = scro::step("Theme", "tabresize", "Resize", "Resizes the tabs, rows and buttons.", 100.f, 60.f, 180.f, 10.f, "%", 12);
scro::Option& uiGradient = scro::step("Theme", "uigradient", "Gradient", "Gradient colours for the window title bars.", 0.f, 0.f, 6.f, 1.f, "", 15);
scro::Option& xmas = scro::toggle("Christmas", "christmas", "Christmas Theme",
    "Festive colours, falling snow and a Christmas tree in the menu.", false, 1);
scro::Option& ballReset = scro::action("Theme", "ballreset", "Reset Ball",
    "Moves the ball back to where it starts.", [] { if (g_overlay) g_overlay->resetBallPosition(); }, 30);
scro::Option& layoutReset = scro::action("Theme", "layoutreset", "Reset Layout",
    "Puts every window back in its starting place.", [] { if (g_overlay) g_overlay->resetLayout(); }, 40);
bool const wired = ([] {
    menuSize.onChange = [] { if (g_overlay) g_overlay->applyScale(); };
    ballSize.onChange = [] { if (g_overlay) g_overlay->applyBall(); };
    xmas.onChange = [] { if (g_overlay) { g_overlay->applyChristmas(); g_overlay->rebuildAll(); } };
    tabResize.onChange = [] { if (g_overlay) g_overlay->applyTabSize(); };
    uiGradient.names = {"Off", "Aurora", "Sunset", "Ocean", "Forest", "Candy", "Fire"};
    uiGradient.onChange = [] { if (g_overlay) g_overlay->rebuildAll(); };
    return true;
})();

constexpr float kDragSlop = 6.f;

// A Christmas tree in the game's style: bright flat colours with thick black outlines. About 60 x 100 units,
// origin at the bottom centre.
CCNode* makeTree() {
    auto root = CCNode::create();
    auto n = CCDrawNode::create();
    auto black = ccc4f(0.f, 0.f, 0.f, 1.f);
    auto poly = [&](std::vector<CCPoint> const& pts, ccColor4F fill) {
        n->drawPolygon(const_cast<CCPoint*>(pts.data()), static_cast<unsigned int>(pts.size()), fill, 2.2f, black);
    };
    poly({{-7.f, 0.f}, {7.f, 0.f}, {7.f, 13.f}, {-7.f, 13.f}}, ccc4f(0.55f, 0.32f, 0.14f, 1.f));          // trunk
    poly({{-31.f, 10.f}, {31.f, 10.f}, {0.f, 50.f}}, ccc4f(0.12f, 0.62f, 0.26f, 1.f));                     // bottom tier
    poly({{-25.f, 34.f}, {25.f, 34.f}, {0.f, 70.f}}, ccc4f(0.20f, 0.76f, 0.34f, 1.f));                     // middle tier
    poly({{-18.f, 56.f}, {18.f, 56.f}, {0.f, 90.f}}, ccc4f(0.34f, 0.88f, 0.44f, 1.f));                     // top tier
    // ornaments, each with an outline dot behind it
    struct Orn { float x, y, r; ccColor4F c; };
    Orn const orns[] = {
        {-12.f, 22.f, 4.6f, ccc4f(0.93f, 0.20f, 0.24f, 1.f)}, {13.f, 19.f, 4.6f, ccc4f(1.f, 0.85f, 0.24f, 1.f)},
        {0.f, 40.f, 4.6f, ccc4f(0.31f, 0.67f, 1.f, 1.f)},    {-9.f, 52.f, 4.f, ccc4f(1.f, 0.85f, 0.24f, 1.f)},
        {10.f, 48.f, 4.f, ccc4f(0.93f, 0.20f, 0.24f, 1.f)},   {0.f, 68.f, 3.6f, ccc4f(0.93f, 0.20f, 0.24f, 1.f)},
    };
    for (auto const& o : orns) { n->drawDot({o.x, o.y}, o.r + 1.8f, black); n->drawDot({o.x, o.y}, o.r, o.c); }
    // star: a black star slightly larger behind a yellow one
    auto star = [&](float cx, float cy, float outer, ccColor4F col) {
        float const inner = outer * 0.45f;
        for (int i = 0; i < 5; ++i) {
            float a0 = kStarPi * 0.5f + kStarPi * 2.f * static_cast<float>(i) / 5.f;
            float a1 = a0 + kStarPi / 5.f, aPrev = a0 - kStarPi / 5.f;
            CCPoint kite[4] = {{cx + inner * std::cos(aPrev), cy + inner * std::sin(aPrev)},
                               {cx + outer * std::cos(a0), cy + outer * std::sin(a0)},
                               {cx + inner * std::cos(a1), cy + inner * std::sin(a1)}, {cx, cy}};
            n->drawPolygon(kite, 4, col, 0.f, ccc4f(0, 0, 0, 0));
        }
    };
    star(0.f, 93.f, 12.5f, black);
    star(0.f, 93.f, 9.5f, ccc4f(1.f, 0.88f, 0.2f, 1.f));
    root->addChild(n);
    return root;
}
constexpr float kMargin = 4.f;
constexpr float kSavedMissing = -1000.f;
}

// ---- clipping ------------------------------------------------------------------------------

ClipNode* ClipNode::create(CCSize size) {
    auto n = new ClipNode();
    if (n->init()) {
        n->setContentSize(size);
        n->autorelease();
        return n;
    }
    delete n;
    return nullptr;
}

void ClipNode::visit() {
    auto a = this->convertToWorldSpace({0.f, 0.f});
    auto b = this->convertToWorldSpace({this->getContentSize().width, this->getContentSize().height});
    glEnable(GL_SCISSOR_TEST);
    CCDirector::get()->getOpenGLView()->setScissorInPoints(a.x, a.y, b.x - a.x, b.y - a.y);
    CCNode::visit();
    glDisable(GL_SCISSOR_TEST);
}

// ---- creation ------------------------------------------------------------------------------

Overlay* Overlay::get() { return g_overlay; }

void Overlay::install() {
    if (g_overlay) return;

    // Attach to Geode's persistent overlay scene graph. This gives CCLayer its
    // normal onEnter/onExit lifecycle so its touch delegate is registered. 
    auto manager = geode::OverlayManager::get();
    if (!manager) {
        log::error("ScroBot: OverlayManager is unavailable; floating menu was not installed");
        return;
    }

    auto o = new Overlay();
    if (o->init() && o->setup()) {
        manager->addChild(o, 1000);
        o->autorelease();
        g_overlay = o;
    } else {
        delete o;
    }
}

namespace {
// Phones: swipe from the left side of the screen to the right to open the menu. This listener never
// swallows touches, so buttons underneath keep working. It is off during a level, except while paused.
class SwipeOpen : public CCLayer {
public:
    static SwipeOpen* create() {
        auto r = new SwipeOpen();
        if (r->init()) { r->autorelease(); return r; }
        delete r;
        return nullptr;
    }
    bool init() override {
        if (!CCLayer::init()) return false;
        this->setTouchMode(kCCTouchesOneByOne);
        this->setTouchPriority(-999);
        this->setTouchEnabled(true);
        return true;
    }
    void registerWithTouchDispatcher() override {
        CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, this->getTouchPriority(), false);
    }
    bool allowed() const {
        auto o = scro::ui::Overlay::get();
        if (!o || o->isOpen()) return false;
        if (!PlayLayer::get()) return true;
        auto scene = CCDirector::get()->getRunningScene();
        return scene && scene->getChildByType<PauseLayer>(0) != nullptr;
    }
    bool ccTouchBegan(CCTouch* t, CCEvent*) override {
        m_active = false;
        if (!allowed()) return false;
        m_start = t->getLocation();
        m_active = m_start.x < CCDirector::get()->getWinSize().width * 0.4f;
        return m_active;
    }
    void ccTouchMoved(CCTouch* t, CCEvent*) override {
        if (!m_active) return;
        auto p = t->getLocation();
        if (p.x - m_start.x > 56.f && std::abs(p.y - m_start.y) < 0.7f * (p.x - m_start.x)) {
            m_active = false;
            if (auto o = scro::ui::Overlay::get()) o->show();
        }
    }
    void ccTouchEnded(CCTouch*, CCEvent*) override { m_active = false; }
    void ccTouchCancelled(CCTouch*, CCEvent*) override { m_active = false; }
private:
    CCPoint m_start;
    bool m_active = false;
};

}

bool Overlay::setup() {
    this->setTouchMode(kCCTouchesOneByOne);
    this->setTouchPriority(-1000);
    this->setTouchEnabled(true);
    this->setKeyboardEnabled(true);
#ifdef GEODE_IS_DESKTOP
    this->setMouseEnabled(true);
#endif
    this->scheduleUpdate();

    auto mod = Mod::get();
    m_ballFrac = ccp(mod->getSavedValue<float>("ui-ball-x", kMobile ? 0.05f : 0.04f), mod->getSavedValue<float>("ui-ball-y", 0.6f));
    m_win = CCDirector::get()->getWinSize();

    m_menuAnim = CCNode::create();
    m_menuAnim->setVisible(false);
    this->addChild(m_menuAnim, 5);
    m_menu = CCNode::create();
    m_menuAnim->addChild(m_menu);

    m_info = CCNode::create();
    this->addChild(m_info, 6);

    m_ball = ballButton(kSize.ball);
    m_ball->setAnchorPoint({0.5f, 0.5f});
    this->addChild(m_ball, 10);
    if (m_panel) this->addChild(SwipeOpen::create(), 1);     // swipe left-to-right opens the menu

    makeWindows();
    placeBall();
    return true;
}

// ---- geometry ------------------------------------------------------------------------------

float Overlay::menuScale() const { return std::max(0.3f, menuSize.f / 100.f); }
float Overlay::ballRadius() const { return kSize.ball * ballSize.f / 100.f; }
float Overlay::menuW() const { return m_win.width / menuScale(); }
float Overlay::menuH() const { return m_win.height / menuScale(); }
float Overlay::maxBodyH() const { return std::max(40.f, menuH() - titleH() - kMargin * 2.f - (kMobile ? 0.f : 14.f)); }

CCPoint Overlay::toMenu(CCPoint world) const { return m_menu->convertToNodeSpace(world); }

void Overlay::clampBall() {
    float r = ballRadius() + 2.f;
    m_ballPos.x = std::clamp(m_ballPos.x, r, std::max(r, m_win.width - r));
    m_ballPos.y = std::clamp(m_ballPos.y, r, std::max(r, m_win.height - r));
}

void Overlay::setBallVisualScale(float multiplier) {
    if (!m_ball) return;
    auto const size = m_ball->getContentSize();
    if (size.width <= 0.f || size.height <= 0.f) return;

    float const diameter = kSize.ball * 2.f * multiplier;
    m_ball->setScaleX(diameter / size.width);
    m_ball->setScaleY(diameter / size.height);
}

void Overlay::placeBall() {
    m_ballPos = ccp(m_ballFrac.x * m_win.width, m_ballFrac.y * m_win.height);
    clampBall();
    setBallVisualScale(ballSize.f / 100.f);
    m_ball->setPosition(m_ballPos);
}

void Overlay::clampWindow(Win& w) {
    float H = titleH() + (w.collapsed ? 0.f : w.bodyH);
    w.x = std::clamp(w.x, 0.f, std::max(0.f, menuW() - w.width));
    w.y = std::clamp(w.y, std::min(H, menuH()), std::max(H, menuH()));
}

void Overlay::applyScale() {
    m_menu->setScale(menuScale());
    for (auto& w : m_wins) clampWindow(w);
    if (m_open) drawAll();
    savePositions();
}

void Overlay::applyTabSize() {
    for (auto& w : m_wins) {
        w.width = kSize.width * w.widthFactor * tabScale();
        clampWindow(w);
    }
    if (m_open) drawAll();
    savePositions();
}

void Overlay::drawOne(Win& w) {
    if (w.hidden) return;
    drawWindow(w);
    if (m_panel) placePanel();
    for (size_t k = 0; k < m_order.size(); ++k)
        if (&m_wins[m_order[k]] == &w) w.node->setZOrder(static_cast<int>(k));
}

void Overlay::redrawFor(std::string const& id) {
    if (!m_open) return;
    // Macro / Editor windows depend on each other, everything else only on itself.
    if (id != "Macro" && id != "Editor" && id != "Theme") {
        for (auto& w : m_wins) if (w.id == id) { drawOne(w); return; }
    }
    drawAll();
}

void Overlay::pulseBall() {
    if (!m_ball) return;
    auto const size = m_ball->getContentSize();
    if (size.width <= 0.f) return;
    float base = kSize.ball * 2.f * (ballSize.f / 100.f) / size.width;
    m_ball->stopAllActions();
    m_ball->runAction(CCSequence::create(
        CCScaleTo::create(0.07f, base * 0.84f),
        CCEaseBackOut::create(CCScaleTo::create(0.24f, base)), nullptr));
}

void Overlay::applyBall() {
    placeBall();
    savePositions();
}

void Overlay::resetBallPosition() {
    m_ballFrac = ccp(kMobile ? 0.05f : 0.04f, 0.6f);
    placeBall();
    savePositions();
}

// ---- windows -------------------------------------------------------------------------------

void Overlay::makeWindows() {
    auto add = [this](std::string id, float factor, std::function<void(Page&)> build) {
        Win w;
        w.id = std::move(id);
        w.widthFactor = factor;
        w.build = std::move(build);
        m_wins.push_back(std::move(w));
    };
    for (int i = 0; i < scro::kNumCategories; ++i) {
        std::string cat = scro::kCategories[i];
        add(cat, 1.f, [this, cat](Page& p) { buildOptions(p, *this, cat); });
    }
    add("Macro", 1.35f, [this](Page& p) { buildMacro(p, *this); });
    add("Editor", kMobile ? 2.2f : 2.6f, [this](Page& p) { buildEditor(p, *this); });
    add("Theme", 1.2f, [this](Page& p) { buildTheme(p, *this); });
    add("Tabs", 0.72f, [this](Page& p) { buildRail(p); });          // the tab list of the panel layout

    auto mod = Mod::get();
    for (size_t i = 0; i < m_wins.size(); ++i) {
        auto& w = m_wins[i];
        w.width = kSize.width * w.widthFactor * tabScale();
        auto key = "w-" + w.id;
        float fx = mod->getSavedValue<float>(key + "-x", kSavedMissing);
        float fy = mod->getSavedValue<float>(key + "-y", kSavedMissing);
        w.collapsed = mod->getSavedValue<bool>(key + "-c", false);
        if (fx > kSavedMissing && fy > kSavedMissing) {
            w.fx = fx;
            w.fy = fy;
            w.x = fx * m_win.width / menuScale();
            w.y = fy * m_win.height / menuScale();
            w.placed = true;
        }
        m_order.push_back(i);
    }
    m_menu->setScale(menuScale());
    m_active = mod->getSavedValue<std::string>("ui-active", "Global");
    if (!findWin(m_active) || m_active == "Tabs") m_active = "Global";
    m_panelFx = mod->getSavedValue<float>("ui-panel-x", kSavedMissing);
    m_panelFy = mod->getSavedValue<float>("ui-panel-y", kSavedMissing);
    if (m_panelFx > kSavedMissing && m_panelFy > kSavedMissing) {
        m_panelX = m_panelFx * m_win.width / menuScale();
        m_panelY = m_panelFy * m_win.height / menuScale();
    }
    syncHidden();
}

Overlay::Win* Overlay::findWin(std::string const& id) {
    for (auto& w : m_wins) if (w.id == id) return &w;
    return nullptr;
}

void Overlay::syncHidden() {
    for (auto& w : m_wins) w.hidden = m_panel ? (w.id != m_active && w.id != "Tabs") : (w.id == "Tabs");
}

void Overlay::buildRail(Page& p) {
    auto const& t = theme();
    for (auto& w : m_wins) {
        if (w.id == "Tabs") continue;
        bool on = w.id == m_active;
        std::string id = w.id;
        p.rowAction(id, on ? Btn::Accent : Btn::Normal, [this, id] { selectTab(id); });
        if (on) p.box(0.f, p.y() - rowH() - kSize.gap, 2.5f, rowH(), t.accent);
    }
}

void Overlay::selectTab(std::string const& id) {
    if (id == m_active || !findWin(id)) return;
    m_active = id;
    if (auto w = findWin(id)) w->scroll = 0.f;
    Mod::get()->setSavedValue<std::string>("ui-active", m_active);
    drawAll();
}

// Rail on the left, options of the chosen tab on the right, tops aligned. Dragging the title of either moves both.
void Overlay::placePanel() {
    auto rail = findWin("Tabs");
    auto act = findWin(m_active);
    if (!rail || !act) return;
    float const gap = 3.f;
    auto heightOf = [this](Win const& v) { return titleH() + (v.collapsed ? 0.f : v.bodyH); };
    float const total = rail->width + gap + act->width;
    float const tall = std::max(heightOf(*rail), heightOf(*act));
    if (m_panelX <= kSavedMissing + 1.f) {                       // first start: centred
        m_panelX = (menuW() - total) / 2.f;
        m_panelY = (menuH() + tall) / 2.f;
    }
    m_panelX = std::clamp(m_panelX, 0.f, std::max(0.f, menuW() - total));
    m_panelY = std::clamp(m_panelY, std::min(tall, menuH()), std::max(tall, menuH()));
    rail->x = m_panelX;
    rail->y = m_panelY;
    act->x = m_panelX + rail->width + gap;
    act->y = m_panelY;
    for (Win* w : {rail, act})
        if (w->node) w->node->setPosition(w->x, w->y - heightOf(*w));
}

void Overlay::savePanel() {
    m_panelFx = m_panelX * menuScale() / m_win.width;
    m_panelFy = m_panelY * menuScale() / m_win.height;
    Mod::get()->setSavedValue<float>("ui-panel-x", m_panelFx);
    Mod::get()->setSavedValue<float>("ui-panel-y", m_panelFy);
}

void Overlay::measure(Win& w) {
    Page page(w.width);
    w.build(page);
    w.contentH = std::max(0.f, page.height() - kSize.gap);
    w.bodyH = std::min(w.contentH, maxBodyH());
}

// First start: windows fill the screen from the left, each in the shortest column.
// A window that would run off the bottom starts collapsed.
void Overlay::autoLayout() {
    if (m_panel) return;
    float const gap = 3.f;
    float const unit = kSize.width * tabScale() + gap;
    int const cols = std::max(1, static_cast<int>((menuW() - kMargin) / unit));
    std::vector<float> bottom(static_cast<size_t>(cols), kMargin);
    for (auto& w : m_wins) {
        if (w.placed) continue;
        measure(w);
        int span = std::min(cols, std::max(1, static_cast<int>(std::ceil((w.width + gap) / unit))));
        int best = 0;
        float bestY = 1e9f;
        for (int c = 0; c + span <= cols; ++c) {
            float y = 0.f;
            for (int k = 0; k < span; ++k) y = std::max(y, bottom[static_cast<size_t>(c + k)]);
            if (y < bestY) { bestY = y; best = c; }
        }
        float full = titleH() + w.bodyH;
        if (bestY + full > menuH() - kMargin) w.collapsed = true;
        float h = titleH() + (w.collapsed ? 0.f : w.bodyH);
        w.x = kMargin + static_cast<float>(best) * unit;
        w.y = menuH() - bestY;
        w.placed = true;
        w.fx = w.x * menuScale() / m_win.width;
        w.fy = w.y * menuScale() / m_win.height;
        for (int k = 0; k < span; ++k) bottom[static_cast<size_t>(best + k)] = bestY + h + gap;
    }
}

void Overlay::drawWindow(Win& w) {
    auto const& t = theme();
    if (w.node) w.node->removeFromParent();
    w.node = nullptr;
    w.inner = nullptr;
    w.bar = nullptr;
    w.hits.clear();

    Page page(w.width);
    w.build(page);
    w.contentH = std::max(0.f, page.height() - kSize.gap);
    w.bodyH = std::min(w.contentH, maxBodyH());
    w.scroll = std::clamp(w.scroll, 0.f, std::max(0.f, w.contentH - w.bodyH));
    clampWindow(w);

    float const W = w.width, T = titleH();
    float const body = w.collapsed ? 0.f : w.bodyH;
    float const H = T + body;

    auto node = CCNode::create();
    node->setPosition(w.x, w.y - H);
    node->addChild(shadow(W, H), -2);

    if (!w.collapsed) {
        auto bg = CCDrawNode::create();
        CCPoint q[4] = {{0.f, 0.f}, {W, 0.f}, {W, body}, {0.f, body}};
        bg->drawPolygon(q, 4, f4(t.bg), 0.6f, f4(withAlpha(t.line, 200)));
        node->addChild(bg);

        auto clip = ClipNode::create({W, body});
        node->addChild(clip);
        clip->addChild(page.node());
        w.inner = page.node();
        w.inner->setPosition(0.f, body + w.scroll);
        w.hits = std::move(page.hits());
        cullWindow(w);

        w.bar = CCDrawNode::create();
        node->addChild(w.bar, 3);
        updateBar(w);
    }

    // title bar
    bool const grad = gradientIndex() > 0;
    ccColor4B const ink = grad ? ccColor4B{255, 255, 255, 255} : t.onAccent;
    CCDrawNode* title;
    if (grad) {
        title = gradientBar(W, T);
        title->setPosition(0.f, body);
    } else {
        title = CCDrawNode::create();
        CCPoint tq[4] = {{0.f, body}, {W, body}, {W, H}, {0.f, H}};
        title->drawPolygon(tq, 4, f4(withAlpha(t.accent, 228)), 0.f, ccc4f(0, 0, 0, 0));
    }
    node->addChild(title, 4);
    node->addChild(label(w.id == "Tabs" ? std::string("ScroBot") : w.id, T * 0.62f, rgb(ink), {0.5f, 0.5f}, {W / 2.f, body + T / 2.f}), 5);
    // collapse glyph: a bar, plus a second bar when collapsed (desktop windows only)
    auto glyph = CCDrawNode::create();
    if (m_panel) glyph->setVisible(false);
    float gx = T * 0.5f, gy = body + T / 2.f, gl = T * 0.2f;
    glyph->drawSegment({gx - gl, gy}, {gx + gl, gy}, 0.7f, f4(ink));
    if (w.collapsed) glyph->drawSegment({gx, gy - gl}, {gx, gy + gl}, 0.7f, f4(ink));
    node->addChild(glyph, 5);

    w.node = node;
    m_menu->addChild(node);
}

void Overlay::cullWindow(Win& w) {
    if (!w.inner) return;
    auto children = w.inner->getChildren();
    if (!children) return;
    float const top = w.bodyH + w.scroll;          // y of the page origin inside the window
    float const margin = rowH() * 2.f;
    for (auto c : CCArrayExt<CCNode*>(children)) {
        if (c->getTag() == 7731) continue;         // the batched boxes
        float y = top + c->getPositionY();
        c->setVisible(y > -margin && y < w.bodyH + margin);
    }
}

void Overlay::updateBar(Win& w) {
    if (!w.bar) return;
    w.bar->clear();
    float maxScroll = w.contentH - w.bodyH;
    if (maxScroll <= 0.5f) return;
    float barH = std::max(10.f, w.bodyH * w.bodyH / w.contentH);
    float top = w.bodyH - 1.f - (w.bodyH - 2.f - barH) * (w.scroll / maxScroll);
    w.bar->drawSegment({w.width - 1.5f, top}, {w.width - 1.5f, top - barH}, 0.8f, f4(withAlpha(theme().accent, 200)));
}

void Overlay::drawAll() {
    syncHidden();
    for (size_t k = 0; k < m_order.size(); ++k) {
        auto& w = m_wins[m_order[k]];
        if (w.hidden) {                                    // not shown: free its nodes
            if (w.node) { w.node->removeFromParent(); w.node = nullptr; w.inner = nullptr; w.bar = nullptr; }
            continue;
        }
        drawWindow(w);
        w.node->setZOrder(static_cast<int>(k));
    }
    if (m_panel) placePanel();
}

void Overlay::applyPositions() {
    for (auto& w : m_wins) clampWindow(w);
}

void Overlay::saveWindow(Win& w) {
    auto mod = Mod::get();
    auto key = "w-" + w.id;
    w.fx = w.x * menuScale() / m_win.width;
    w.fy = w.y * menuScale() / m_win.height;
    mod->setSavedValue<float>(key + "-x", w.fx);
    mod->setSavedValue<float>(key + "-y", w.fy);
    mod->setSavedValue<bool>(key + "-c", w.collapsed);
}

void Overlay::flushSave() {
    // Positions normally reach the disk when the game closes; if the app is killed in the
    // background they would be lost and the layout would jump back, so write them right away.
    savePositions();
    auto r = Mod::get()->saveData();
    (void)r;
}

void Overlay::savePositions() {
    m_ballFrac = ccp(m_ballPos.x / m_win.width, m_ballPos.y / m_win.height);
    auto mod = Mod::get();
    mod->setSavedValue<float>("ui-ball-x", m_ballFrac.x);
    mod->setSavedValue<float>("ui-ball-y", m_ballFrac.y);
    for (auto& w : m_wins) if (w.placed) saveWindow(w);
    if (m_panel && m_panelX > kSavedMissing + 1.f) savePanel();
}

void Overlay::resetLayout() {
    for (auto& w : m_wins) { w.placed = false; w.collapsed = false; w.scroll = 0.f; }
    m_panelX = m_panelY = -1000.f;
    autoLayout();
    if (m_open) drawAll();
    savePositions();
}

void Overlay::layout() {
    // the window size changed: keep windows at the same share of the screen
    // Use the remembered share of the screen (kept in memory, never overwritten by clamping), so a
    // temporary size change (leaving and re-opening the app) cannot move the windows for good.
    if (m_panel) {
        if (m_panelFx > kSavedMissing && m_panelFy > kSavedMissing) {
            m_panelX = m_panelFx * m_win.width / menuScale();
            m_panelY = m_panelFy * m_win.height / menuScale();
        }
        placePanel();
    } else {
        for (auto& w : m_wins) {
            if (w.fx > kSavedMissing && w.fy > kSavedMissing) {
                w.x = w.fx * m_win.width / menuScale();
                w.y = w.fy * m_win.height / menuScale();
            }
            clampWindow(w);
        }
    }
    placeBall();
    applyChristmas();
}

void Overlay::bringToFront(size_t index) {
    auto it = std::find(m_order.begin(), m_order.end(), index);
    if (it == m_order.end()) return;
    m_order.erase(it);
    m_order.push_back(index);
    for (size_t k = 0; k < m_order.size(); ++k)
        if (auto n = m_wins[m_order[k]].node) n->setZOrder(static_cast<int>(k));
}

void Overlay::resolveOverlap(Win& w) {
    if (m_panel) return;
    constexpr float gap = 3.f, eps = 0.5f;
    auto heightOf = [this](Win const& v) { return titleH() + (v.collapsed ? 0.f : v.bodyH); };
    float const W = w.width, H = heightOf(w);
    auto clampPos = [&](float& x, float& y) {
        x = std::clamp(x, 0.f, std::max(0.f, menuW() - W));
        y = std::clamp(y, std::min(H, menuH()), std::max(H, menuH()));
    };
    auto hits = [&](float x, float y) {                      // y is the top edge
        for (auto const& o : m_wins) {
            if (&o == &w || !o.placed) continue;
            float oH = heightOf(o);
            if (x < o.x + o.width - eps && x + W > o.x + eps && y - H < o.y - eps && y > o.y - oH + eps) return true;
        }
        return false;
    };
    if (!hits(w.x, w.y)) return;

    float bestX = w.x, bestY = w.y, bestD = 1e18f;
    bool found = false;
    auto consider = [&](float x, float y) {
        clampPos(x, y);
        if (hits(x, y)) return;
        float d = (x - w.x) * (x - w.x) + (y - w.y) * (y - w.y);
        if (d < bestD) { bestD = d; bestX = x; bestY = y; found = true; }
    };
    for (auto const& o : m_wins) {                           // flush against a neighbour first
        if (&o == &w || !o.placed) continue;
        float oH = heightOf(o);
        consider(o.x - W - gap, w.y);
        consider(o.x + o.width + gap, w.y);
        consider(w.x, o.y + gap + H);
        consider(w.x, o.y - oH - gap);
    }
    if (!found) {                                            // otherwise the nearest free spot on a grid
        for (float y = menuH(); y >= H; y -= 8.f)
            for (float x = 0.f; x <= std::max(0.f, menuW() - W); x += 8.f) consider(x, y);
    }
    if (!found) return;                                      // the screen is full: leave it where it is

    w.x = bestX;
    w.y = bestY;
    if (w.node) {
        w.node->stopAllActions();
        w.node->runAction(CCEaseExponentialOut::create(CCMoveTo::create(0.2f, ccp(w.x, w.y - H))));
    }
}

void Overlay::openWindow(std::string const& id) {
    for (size_t i = 0; i < m_wins.size(); ++i) {
        if (m_wins[i].id != id) continue;
        m_wins[i].collapsed = false;
        bringToFront(i);
        drawAll();
        saveWindow(m_wins[i]);
        return;
    }
}

void Overlay::toggle() { m_open ? hide() : show(); }

void Overlay::show() {
    m_open = true;
    m_menuAnim->stopAllActions();
    m_menuAnim->setVisible(true);
    m_menu->setScale(menuScale());
    autoLayout();
    for (auto& w : m_wins) clampWindow(w);
    drawAll();
    applyChristmas();
    // unfold from the ball
    m_menuAnim->setPosition(m_ballPos);
    m_menu->setPosition(-m_ballPos.x, -m_ballPos.y);
    m_menuAnim->setScale(0.15f);
    m_menuAnim->runAction(CCEaseBackOut::create(CCScaleTo::create(0.22f, 1.f)));
    pulseBall();
}

void Overlay::hide() {
    m_open = false;
    m_menuAnim->stopAllActions();
    m_menuAnim->setPosition(m_ballPos);
    m_menu->setPosition(-m_ballPos.x, -m_ballPos.y);
    m_menuAnim->runAction(CCSequence::create(
        CCEaseIn::create(CCScaleTo::create(0.14f, 0.15f), 2.f), CCHide::create(), nullptr));
    m_info->removeAllChildren();
    m_infoText.clear();
    applyChristmas();
    pulseBall();
}

void Overlay::refresh() {
    if (!m_open) return;
    if (!m_tappedId.empty()) redrawFor(m_tappedId); else drawAll();   // only the tapped window is rebuilt
}

void Overlay::rebuildAll() {
    if (m_open) drawAll();
}

void Overlay::setInfo(std::string const& text) {
    if (text == m_infoText) return;
    m_infoText = text;
    m_info->removeAllChildren();
    if (text.empty()) return;
    auto const& t = theme();
    float line = kMobile ? 9.5f : 9.f;
    float maxW = std::min(m_win.width - 24.f, kMobile ? 320.f : 360.f);
    auto lines = wrap(text, line, maxW - 12.f, 3);
    float h = static_cast<float>(lines.size()) * (line + 2.f) + 8.f;
    float w = 12.f;
    for (auto const& l : lines) w = std::max(w, textWidth(l, line) + 12.f);
    float x = (m_win.width - w) / 2.f, y = 6.f;
    auto bg = rrect(w, h, 4.f, withAlpha(t.bg, 235));
    bg->setPosition(x, y);
    m_info->addChild(bg);
    for (size_t i = 0; i < lines.size(); ++i)
        m_info->addChild(label(lines[i], line, rgb(t.text), {0.f, 0.5f},
            {x + 6.f, y + h - 4.f - line / 2.f - static_cast<float>(i) * (line + 2.f)}));
    m_infoLeft = 5.f;
}

std::uint64_t Overlay::signature() const {
    auto& bot = Bot::get();
    auto pl = PlayLayer::get();
    bool paused = false;
    if (auto scene = CCDirector::get()->getRunningScene()) paused = scene->getChildByType<PauseLayer>(0) != nullptr;
    std::uint64_t s = 1469598103934665603ULL;
    auto mix = [&](std::uint64_t v) { s = (s ^ v) * 1099511628211ULL; };
    mix(static_cast<std::uint64_t>(bot.state));
    mix(bot.assistedRun);
    mix(bot.actions.size());
    mix(pl != nullptr);
    mix(pl && pl->m_isPracticeMode);
    mix(paused);
    mix(static_cast<std::uint64_t>(scro::fc::analysisPercent() + 2));
    mix(scro::stepper::frozen());
    return s;
}

void Overlay::update(float dt) {
    auto win = CCDirector::get()->getWinSize();
    if (win.width != m_win.width || win.height != m_win.height) {
        // wait until the size has been the same for two frames, and ignore bogus sizes while the app resumes
        if (win.width == m_pendingWin.width && win.height == m_pendingWin.height && win.width >= 100.f && win.height >= 100.f) {
            m_win = win;
            layout();
            if (m_open) drawAll();
        }
        m_pendingWin = win;
    } else {
        m_pendingWin = win;
    }
    if (m_infoLeft > 0.f) {
        m_infoLeft -= dt;
        if (m_infoLeft <= 0.f) setInfo("");
    }
    static float enforceT = 0.f;
    enforceT += dt;
    scro::fc::analyzeFrame();                                          // Frame Counter analysis runs in slices
    if (enforceT >= 1.f) { enforceT = 0.f; scro::fps::enforce(); }   // keeps the locked frame rate locked
    if (m_snow && m_snow->isVisible()) tickSnow(dt);
    if (!m_open) return;
    m_poll += dt;
    if (m_poll < 0.2f) return;
    m_poll = 0.f;
    auto sig = signature();
    if (sig != m_sig) {
        m_sig = sig;
        drawAll();
    }
}

// ---- touch ---------------------------------------------------------------------------------

void Overlay::registerWithTouchDispatcher() {
    // CCLayer's default registration is a standard multi-touch delegate. This
    // class implements the single-touch ccTouch* callbacks, so register it as
    // a targeted delegate or those callbacks will never be dispatched.
    CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(
        this, this->getTouchPriority(), true
    );
}

int Overlay::windowAt(CCPoint world, bool& onTitle) const {
    auto p = toMenu(world);
    for (size_t k = m_order.size(); k-- > 0;) {
        auto const& w = m_wins[m_order[k]];
        if (w.hidden) continue;
        float body = w.collapsed ? 0.f : w.bodyH;
        float H = titleH() + body;
        if (p.x >= w.x && p.x <= w.x + w.width && p.y >= w.y - H && p.y <= w.y) {
            onTitle = p.y >= w.y - titleH();
            return static_cast<int>(m_order[k]);
        }
    }
    return -1;
}

void Overlay::tapWindow(Win& w, CCPoint menuPoint) {
    float body = w.bodyH;
    CCPoint local = {menuPoint.x - w.x, menuPoint.y - (w.y - (titleH() + body))};
    CCPoint u = {local.x, local.y - (body + w.scroll)};
    for (size_t i = w.hits.size(); i-- > 0;) {
        if (w.hits[i].rect.containsPoint(u)) {
            auto fn = w.hits[i].fn;     // the callback redraws the window, so keep our own copy
            m_tappedId = w.id;
            if (fn) fn();
            m_tappedId.clear();
            return;
        }
    }
}

bool Overlay::ccTouchBegan(CCTouch* t, CCEvent*) {
    if (m_touching) return false;
    auto world = t->getLocation();
    m_start = m_last = world;
    m_moved = false;
    m_held = false;
    m_zone = Zone::None;
    m_cur = -1;

    // Test against the actual transformed sprite rectangle, with a small
    // touch margin. This remains accurate when the button is scaled.
    auto ballLocal = m_ball->convertToNodeSpace(world);
    auto ballContentSize = m_ball->getContentSize();
    float const marginX = 6.f / std::max(0.001f, std::abs(m_ball->getScaleX()));
    float const marginY = 6.f / std::max(0.001f, std::abs(m_ball->getScaleY()));
    if (CCRect(-marginX, -marginY, ballContentSize.width + marginX * 2.f,
               ballContentSize.height + marginY * 2.f).containsPoint(ballLocal)) {
        m_zone = Zone::Ball;
        m_touching = true;
        setBallVisualScale(ballSize.f / 100.f * 0.92f);
        return true;
    }
    if (!m_open) return false;
    bool onTitle = false;
    int idx = windowAt(world, onTitle);
    if (idx < 0) return false;
    m_touching = true;
    m_cur = idx;
    m_zone = onTitle ? Zone::Title : Zone::Body;
    bringToFront(static_cast<size_t>(idx));
    {
        auto& tw = m_wins[static_cast<size_t>(idx)];
        if (tw.node) {                                   // catch a window that is still sliding into place
            tw.node->stopAllActions();
            tw.node->setPosition(tw.x, tw.y - (titleH() + (tw.collapsed ? 0.f : tw.bodyH)));
        }
    }
    return true;
}

void Overlay::ccTouchMoved(CCTouch* t, CCEvent*) {
    if (!m_touching) return;
    auto world = t->getLocation();
    if (!m_moved && ccpDistance(world, m_start) > kDragSlop) {
        // the ball only moves after the hold; moving early just cancels the tap
        m_moved = true;
    }
    if (m_moved) {
        if (m_zone == Zone::Ball) {
            // A tap toggles the menu; moving past the drag threshold moves the button.
            // Do not require a long-press first, since that made normal drags impossible.
            m_held = true;
            m_ballPos = m_ballPos + (world - m_last);
            clampBall();
            m_ball->setPosition(m_ballPos);
        } else if (m_cur >= 0) {
            auto& w = m_wins[static_cast<size_t>(m_cur)];
            auto d = toMenu(world) - toMenu(m_last);
            if (m_zone == Zone::Title && m_panel) {
                m_panelX += d.x;                               // the whole panel follows the finger
                m_panelY += d.y;
                placePanel();
            } else if (m_zone == Zone::Title) {
                w.x += d.x;
                w.y += d.y;
                clampWindow(w);
                float H = titleH() + (w.collapsed ? 0.f : w.bodyH);
                w.node->setPosition(w.x, w.y - H);
            } else if (w.contentH > w.bodyH) {
                float maxScroll = w.contentH - w.bodyH;
                w.scroll = std::clamp(w.scroll + d.y, 0.f, maxScroll);
                if (w.inner) w.inner->setPositionY(w.bodyH + w.scroll);
                cullWindow(w);
                updateBar(w);
            }
        }
    }
    m_last = world;
}

void Overlay::ccTouchEnded(CCTouch*, CCEvent*) {
    if (!m_touching) return;
    auto zone = m_zone;
    int cur = m_cur;
    bool moved = m_moved;
    auto start = m_start;
    m_touching = false;
    m_zone = Zone::None;
    m_cur = -1;
    setBallVisualScale(ballSize.f / 100.f);

    if (zone == Zone::Ball) {
        if (m_held) { if (moved) savePositions(); }   // picked up: never toggles
        else if (!moved) toggle();                     // quick tap opens/closes the menu
        m_held = false;
        return;
    }
    if (cur < 0) return;
    auto& w = m_wins[static_cast<size_t>(cur)];
    if (zone == Zone::Title && m_panel) {
        if (moved) { savePanel(); flushSave(); }
        return;
    }
    if (zone == Zone::Title) {
        if (moved) {
            resolveOverlap(w);                       // never leave a window lying on top of another
            saveWindow(w);
            flushSave();
            return;
        }
        auto p = toMenu(start);
        if (p.x - w.x <= titleH() * 1.1f) {      // the collapse glyph
            w.collapsed = !w.collapsed;
            if (!w.collapsed) resolveOverlap(w);
            saveWindow(w);
            drawAll();
        }
        return;
    }
    if (!moved) tapWindow(w, toMenu(start));
}

void Overlay::ccTouchCancelled(CCTouch*, CCEvent*) {
    m_touching = false;
    m_held = false;
    m_zone = Zone::None;
    m_cur = -1;
    setBallVisualScale(ballSize.f / 100.f);
}

// ---- Christmas theme ---------------------------------------------------------------------------

void Overlay::applyChristmas() {
    bool const on = christmas() && m_open;
    if (on && !m_snow) {
        m_snow = CCDrawNode::create();
        this->addChild(m_snow, 4);
        m_tree = makeTree();
        this->addChild(m_tree, 4);
    }
    if (m_snow) {
        m_snow->setVisible(on);
        m_tree->setVisible(on);
        if (!on) m_snow->clear();
    }
    if (on && m_tree) {
        float s = std::clamp(m_win.height * 0.30f / 100.f, 0.5f, 2.2f);
        m_tree->setScale(s);
        m_tree->setPosition(m_win.width - 38.f * s - 4.f, 4.f);
    }
}

void Overlay::tickSnow(float dt) {
    constexpr size_t kFlakes = 44;                                 // few flakes, one draw node: cheap
    if (m_flakes.empty()) {
        unsigned seed = 12345u;
        auto rnd = [&seed] { seed = seed * 1664525u + 1013904223u; return static_cast<float>((seed >> 8) & 0xFFFF) / 65535.f; };
        for (size_t i = 0; i < kFlakes; ++i)
            m_flakes.push_back({rnd() * m_win.width, rnd() * m_win.height, 18.f + rnd() * 30.f, 1.1f + rnd() * 1.8f, rnd() * 6.28f});
    }
    m_snowTime += dt;
    m_snow->clear();
    for (auto& f : m_flakes) {
        f.y -= f.speed * dt;
        f.x += std::sin(m_snowTime * 0.9f + f.phase) * 10.f * dt;
        if (f.y < -4.f) { f.y = m_win.height + 4.f; f.x = std::fmod(f.x * 7.31f + 13.f, std::max(1.f, m_win.width)); }
        if (f.x < 0.f) f.x += m_win.width;
        if (f.x > m_win.width) f.x -= m_win.width;
        m_snow->drawDot({f.x, f.y}, f.size, ccc4f(1.f, 1.f, 1.f, 0.85f));
    }
}

// ---- keyboard and wheel (desktop) ------------------------------------------------------------

void Overlay::keyDown(enumKeyCodes key, double) {
    if (key == KEY_Tab && !m_tabHeld) {                  // Tab opens and closes the menu
        m_tabHeld = true;
        toggle();
    }
}

void Overlay::keyUp(enumKeyCodes key, double) {
    if (key == KEY_Tab) m_tabHeld = false;
}

bool Overlay::scrollWheel(float y, float x) {
    if (!m_open) return false;
    bool onTitle = false;
    int idx = windowAt(getMousePos(), onTitle);
    if (idx < 0) return false;
    auto& w = m_wins[static_cast<size_t>(idx)];
    if (w.collapsed || w.contentH <= w.bodyH) return false;
    float amount = y != 0.f ? y : x;
    w.scroll = std::clamp(w.scroll + amount * 0.4f, 0.f, w.contentH - w.bodyH);
    if (w.inner) w.inner->setPositionY(w.bodyH + w.scroll);
    cullWindow(w);
    updateBar(w);
    return true;
}
}

// The overlay is created once, when the main menu first appears.
class $modify(ScroOverlayMenu, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        // Do not build UI in the middle of MenuLayer::init (other mods hook it too).
        // Wait one frame so the menu is fully constructed first.
        static bool queued = false;
        if (!queued) {
            queued = true;
            Loader::get()->queueInMainThread([] { scro::ui::Overlay::install(); });
        }
        return true;
    }
};

// Leaving the app: write the window and button positions to disk first.
class $modify(ScroAppDelegate, AppDelegate) {
    void applicationDidEnterBackground() {
        if (auto o = scro::ui::Overlay::get()) o->flushSave();
        AppDelegate::applicationDidEnterBackground();
    }
};
