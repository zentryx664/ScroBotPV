#pragma once
#include "UI/Overlay.hpp"
#include <functional>
#include <string>

namespace scro::ui {
void buildOptions(Page& page, Overlay& overlay, std::string const& category, bool footer = true);
void buildAuto(Page& page, Overlay& overlay);
void buildEditor(Page& page, Overlay& overlay);
void buildTheme(Page& page, Overlay& overlay);
void buildKeybinds(Page& page, Overlay& overlay);
bool keybindKeyDown(int keyCode);
void buildFcModal(Page& page, Overlay& overlay);
void buildRename(Page& page, Overlay& overlay);

// The on-screen keyboard used to rename a macro.
void startRename(Overlay& overlay, std::string const& current, std::function<void(std::string const&)> done);
bool renameKey(int keyCode);        // a key from a physical keyboard; true if the text changed
}
