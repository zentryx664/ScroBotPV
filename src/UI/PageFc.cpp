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

// the frame windows of every click, low to high
void bins(Page& p, fc::Status const& st) {
    p.rowHeading("Marked frames, low to high");
    for (int i = 0; i < fc::kBins; ++i) {
        auto c = fc::binColor(i);
        p.rowLabel(fmt::format("{} frames   {}", fc::binName(i), st.bins[i]), ccColor4B{c.r, c.g, c.b, 255});
    }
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
            p.rowToggle("Square", fc::squares(), [o] { fc::setSquares(!fc::squares()); o->refresh(); });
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
