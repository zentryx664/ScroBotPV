#include "Analysis/FrameCounter.hpp"
#include "Notifications/Notify.hpp"
#include "UI/Pages.hpp"
#include <algorithm>
#include <fmt/format.h>

namespace scro::ui {
using namespace style;

namespace {
std::string mmss(float seconds) {
    int s = std::max(0, static_cast<int>(seconds));
    return fmt::format("{}:{:02}", s / 60, s % 60);
}

// long text, one row per line
void paragraph(Page& p, std::string const& text, ccColor4B color) {
    for (auto const& line : wrap(text, kSize.line, p.width() - kSize.pad * 2.f - 6.f, 5)) p.rowLabel(line, color);
}

// Reference-style frame windows, from slowest to fastest.
void bins(Page& p, fc::Status const& st) {
    static char const* const details[fc::kBins] = {
        "~240Hz FP  (0.0-8.3ms)",
        "~120Hz FP  (4.2-12.5ms)",
        "~80Hz FP   (8.3-16.7ms)",
        "~60Hz FP   (12.5-20.8ms)",
        "~40Hz FP   (16.7-29.2ms)",
        "~30Hz FP   (25.0-37.5ms)",
        "~20Hz FP   (33.3-54.2ms)"
    };

    p.rowHeading("Click frame windows");
    p.rowLabel("Estimated macro press spacing, not measured acceptance windows or display FPS", theme().muted);
    int measured = 0;
    for (int i = fc::kBins - 1; i >= 0; --i) {
        auto c = fc::binColor(i);
        measured += st.bins[i];
        p.rowLabel(fmt::format("{} frames  {}  |  {}", fc::binName(i), details[i], st.bins[i]),
            ccColor4B{c.r, c.g, c.b, 255});
    }
    p.rowLabel(fmt::format("Unclassified clicks (no nearby press within 12 steps): {}", std::max(0, st.clicks - measured)), theme().muted);
}
}

// The Frame Counter screen. The level behind it is covered in black.
void buildFcModal(Page& p, Overlay& overlay) {
    Overlay* o = &overlay;
    auto const& t = theme();
    auto st = fc::status();

    switch (st.phase) {
        case fc::Phase::Reading: {
            p.rowLabel("Reading level", t.accent);
            p.rowLabel(st.level.empty() ? std::string("...") : st.level, t.muted);
            p.rowProgress(st.percent / 100.f, t.accent);
            p.rowLabel(fmt::format("{:.0f}%   step {}", st.percent, st.frame), t.text);
            p.rowLabel(fmt::format("Time {}   max {}", mmss(st.elapsed), mmss(st.limit)), t.muted);
            bins(p, st);
            p.rowAction("Cancel", Btn::Danger, [o] {
                fc::cancel();
                o->closeModal();
            });
            break;
        }
        case fc::Phase::Failed: {
            p.rowLabel("Reading stopped", ccColor4B{255, 110, 110, 255});
            paragraph(p, st.error, t.text);
            p.rowAction("Close", Btn::Normal, [o] {
                fc::cancel();
                o->closeModal();
            });
            break;
        }
        case fc::Phase::Ready: {
            p.rowLabel(st.seconds > 0.f ? "Level read" : "Ready", t.accent);
            if (!st.level.empty()) p.rowLabel(st.level, t.muted);
            if (st.frames > 0) p.rowLabel(fmt::format("{} steps   read in {}", st.frames, mmss(st.seconds)), t.muted);
            if (!st.file.empty()) p.rowLabel("Saved as " + st.file + ".fcm", t.text);
            if (!st.error.empty()) paragraph(p, st.error, ccColor4B{255, 190, 95, 255});
            bins(p, st);
            p.rowHeading("Show while it plays");
            p.rowToggle("Ring", fc::squares(), [o] { fc::setSquares(!fc::squares()); o->refresh(); });
            p.rowToggle("Sound", fc::sound(), [o] { fc::setSound(!fc::sound()); o->refresh(); });
            p.rowCells({
                {"Start Auto Play", Btn::Accent, [o] {
                    std::string error;
                    if (!fc::startPlay(error)) return scro::notify(error, false);
                    o->closeModal();
                    o->hide();
                }},
                {"Close", Btn::Normal, [o] {
                    fc::cancel();
                    o->closeModal();
                }},
            });
            break;
        }
        default:
            p.rowLabel("Nothing to show", t.muted);
            break;
    }
}
}
