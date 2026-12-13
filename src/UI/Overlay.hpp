#pragma once
#include "UI/Page.hpp"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace scro::ui {

// A node that only draws inside its own rectangle (used for scrolling window bodies).
class ClipNode : public CCNode {
public:
    static ClipNode* create(CCSize size);
    void visit() override;
};

// The floating ball and the set of windows it shows. It lives above every screen.
class Overlay : public CCLayer {
public:
    static Overlay* get();
    static void install();

    void toggle();
    void show();
    void hide();
    bool isOpen() const { return m_open; }
    void refresh();                         // redraw every window, keeping positions and scroll
    void rebuildAll();                      // after a theme change
    void applyScale();
    void applyTabSize();                    // "Resize": tab width / row height changed
    void redrawFor(std::string const& id);  // redraw one window (all if the id is unknown)
    void applyBall();
    void resetBallPosition();
    void resetLayout();
    void openWindow(std::string const& id); // expand a window and bring it to the front
    void setInfo(std::string const& text);  // line shown at the bottom of the screen

    void registerWithTouchDispatcher() override;
    bool ccTouchBegan(CCTouch* t, CCEvent* e) override;
    void ccTouchMoved(CCTouch* t, CCEvent* e) override;
    void ccTouchEnded(CCTouch* t, CCEvent* e) override;
    void ccTouchCancelled(CCTouch* t, CCEvent* e) override;
    void keyDown(enumKeyCodes key, double timestamp) override;
    void keyUp(enumKeyCodes key, double timestamp) override;
    bool scrollWheel(float y, float x) override;
    void update(float dt) override;

private:
    struct Win {
        std::string id;
        float widthFactor = 1.f;
        float fx = -1000.f, fy = -1000.f; // remembered position as a share of the screen (-1000 = none yet)
        std::function<void(Page&)> build;
        float width = 0.f;
        float x = 0.f, y = 0.f;             // top-left corner, in menu coordinates
        bool collapsed = false;
        bool hidden = false;                // not shown (panel mode: only the active tab is)
        bool placed = false;                // has a position (saved or computed)
        float scroll = 0.f;
        float contentH = 0.f, bodyH = 0.f;
        CCNode* node = nullptr;
        CCNode* inner = nullptr;
        CCDrawNode* bar = nullptr;
        std::vector<Hit> hits;
    };
    enum class Zone { None, Ball, Title, Body };
    struct Flake { float x, y, speed, size, phase; };

    bool setup();
    void makeWindows();
    void measure(Win& w);
    void autoLayout();
    void drawWindow(Win& w);
    void updateBar(Win& w);
    void cullWindow(Win& w);                 // hide rows outside the scroll window (fewer draw calls)
    void drawOne(Win& w);
    void pulseBall();
    // mobile / iOS: one panel with the tab list on the left and the options of the chosen tab on the right
    void buildRail(Page& p);
    void selectTab(std::string const& id);
    void syncHidden();
    void placePanel();
    void savePanel();
    Win* findWin(std::string const& id);
    void tickSnow(float dt);
    void drawAll();
    void applyPositions();
    void layout();
    void saveWindow(Win& w);
    void savePositions();
    void placeBall();
    void setBallVisualScale(float multiplier);
    void clampBall();
    void clampWindow(Win& w);
    void bringToFront(size_t index);
    void resolveOverlap(Win& w);             // move a dropped window to the nearest free spot
public:
    void applyChristmas();                   // snow and tree on / off
    void flushSave();                        // write the saved positions to disk now
private:
    float menuScale() const;
    float ballRadius() const;
    float titleH() const { return style::titleHeight(); }
    float maxBodyH() const;
    float menuW() const;
    float menuH() const;
    int windowAt(CCPoint world, bool& onTitle) const;
    CCPoint toMenu(CCPoint world) const;
    void tapWindow(Win& w, CCPoint menuPoint);
    std::uint64_t signature() const;

    bool m_panel = style::kMobile;          // panel layout (phones and tablets); windows on desktop
    std::string m_active = "Global";        // tab shown in the panel
    float m_panelX = -1000.f, m_panelY = -1000.f;   // panel top-left, menu coordinates
    float m_panelFx = -1000.f, m_panelFy = -1000.f; // remembered share of the screen
    CCDrawNode* m_snow = nullptr;
    CCNode* m_tree = nullptr;
    std::vector<Flake> m_flakes;
    float m_snowTime = 0.f;

    std::vector<Win> m_wins;
    std::vector<size_t> m_order;            // back to front
    CCNode* m_menuAnim = nullptr;           // open/close animation, scales around the ball
    CCNode* m_menu = nullptr;               // scaled container for the windows
    std::string m_tappedId;                 // window whose button is being handled
    CCNode* m_ball = nullptr;
    CCNode* m_info = nullptr;
    std::string m_infoText;
    float m_infoLeft = 0.f;

    bool m_open = false;
    CCSize m_win;
    CCSize m_pendingWin;                    // last seen screen size, applied once it is stable
    CCPoint m_ballPos, m_ballFrac{0.05f, 0.6f};

    bool m_touching = false, m_moved = false, m_held = false;
    Zone m_zone = Zone::None;
    int m_cur = -1;
    CCPoint m_start, m_last;
    bool m_tabHeld = false;
    float m_poll = 0.f;
    std::uint64_t m_sig = 0;
};
}
