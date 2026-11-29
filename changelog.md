## v1.0.0

First public release of ScroBot: a floating menu button that opens a panel of tools for Geometry Dash on Android and iOS (and desktop).

### Menu and interface
- **Floating button** with the ScroBot lightning-bolt logo. Tap it to open or close the menu, drag it anywhere, and its position is remembered. It pulses when tapped and the menu unfolds out of it with a smooth animation. It stays out of the way while you play a level and comes back with the pause menu.
- **Draggable tabs** (Global, Player, Level, Visuals, Labels, FPS, Auto, Editor, Theme). Tap a tab's title to collapse it. A tab you drop on top of another slides to the nearest free spot, so tabs never end up stacked.
- **Remembered layout:** tab positions are saved the moment you let go and again when the app goes to the background, so the layout does not jump when you leave Geode and come back.
- **Themes:** Violet, Midnight, Mono, Paper, Ocean, Forest and Rose. A theme is tried out as soon as you tap it, and **Save Theme** keeps it (with the gradient, sizes and layout) for every time you open the game.
- **Gradient:** choose a gradient for the tab title bars (Aurora, Sunset, Ocean, Forest, Candy, Fire, or Off).
- **Menu Size, Ball Size and Resize:** scale the whole menu, the button, or the tabs, rows and buttons separately.
- **Reset Layout** and **Reset Ball** put everything back where it started.
- **Faster menu:** every tab draws its backgrounds in a single batch, only the tab you tapped is rebuilt, and rows outside the scroll area are not drawn.
- **Desktop:** hold Tab and press W to open or close the menu.

### Global
- **Safe Mode:** completions count as test runs. Cheat-like options (No Clip, Jump Hack, Speedhack, a changed TPS, macros, the Frame Counter) always send a test run, whatever this says.
- **No Clip**, **Speedhack**, **Freeze Player** and **Frame Step** (adds a Step button to the Auto tab).
- **Fix Click** (Misc): blocks double clicks; the same press or release can only happen once per tick.
- **Macro Safety Policy**, **Auto Save**, **Open Macro Folder** and **Open Data Folder**.

### Player
- **Jump Hack** (jump in mid-air; completions count as test runs).
- **No Rotation**.
- **Solid Wave Trail**.

### Level
- **Show Level Info** (name, author and ID at the start of a level).
- **Auto Practice** (start every level in practice mode).
- **Practice Music Sync** (resync the music on practice respawn).

### Visuals
- **Hitboxes.**
- **Hide UI.**
- **No Glow**, **No Particles**, **No Death Effect.**
- **Low Detail Mode 2:** deletes blocks and decoration you have already passed so the game draws less. Triggers and gameplay objects are never touched, and everything comes back on death, restart, checkpoint respawn, when you turn it off, or when you leave the level. It turns itself off in platformer levels.
- **Smooth:** smooth texture filtering at full quality, with no background or ground textures, no glow and no particles.

### Labels
- **FPS**, **CPS**, **Clock**, **Run Time** and **Frame** labels, with adjustable **Label Opacity**.
- Frame Counter is no longer a label: it lives in the Auto tab (see below).

### FPS
- **FPS Boost** with **Target FPS** presets from 60 up to 1000. Once chosen, the frame rate is locked: no drops below it, no going above it. It is re-checked every second, menus included.
- **TPS** from 60 to 240 (240 is the game's own rate). A lower TPS changes how a level plays and a macro only matches the TPS it was made at, so anything other than 240 is sent as a test run.
- **Zero-Delay CBF** (mobile) and **Frame-Time Diagnostics** in the level HUD.

### Auto
The Auto tab has two parts: **Macro** and **Frame Counter**.

**Macro** (only `.gdr` files)
- Record and play back inputs, then save, load, **rename** and delete macros. Rename uses an on-screen keyboard (letters, numbers, `_` and `-`); on desktop you can also type.
- Any `.gdr` macro can be played on any level. Copy `.gdr` files into the macro folder (Open Macro Folder) and they show up in the list.
- Pause, resume, restart, step and checkpoint + / - without leaving the menu.

**Frame Counter** (`.fcm` files, works only from the level's pause menu)
- **Read level:** the screen turns black while the level is run at full speed with your macro. It shows the progress, the step count and the clicks marked by frame window, low to high (0-1, 2, 3, 4, 5-6, 7-8, 9-12). The read stops if the macro dies or ends before the level does, and is cancelled if it takes longer than 3 minutes (short levels), 7 minutes (long) or 15 minutes (XL).
- When the read finishes it saves a `.fcm` file and asks whether you want a **Square**, a **Sound**, both or neither, then plays the level on its own. Squares mark every click, coloured by frame window; fewer frames gives a lower pitch.
- Saved `.fcm` files can be played again later from the same level.
- A run that uses the Frame Counter is sent as a test run.

### Editor
A short editor: tap inputs to select them, move them earlier or later (by 1, 5, 10 or 30 steps), delete, undo and redo, then save over the macro or as a new one.

### Safety
A run that was helped by a macro or the Frame Counter is never counted as a clean completion.
