# ATARI Star Wars Arcade — Recomp Edition

**Star Wars (1983)** and **The Empire Strikes Back (1985)**, Atari's vector
arcade classics, **recompiled for modern PCs**: a true 16:9
field of view (not a stretched 4:3 picture), a vector-drawn options menu in the
games' own style, 120 Hz+ smoothness, autofire, full controller support, and a
vector game-selection page.

- **Star Wars (1983)** runs on the [C port](c_src/README.md) of this
  repository: Atari's 6809 program translated to C.
- **The Empire Strikes Back (1985)** runs its original ROM on emulated 6809
  cores ([`esb_src/`](esb_src/README.md)), behind the same PC engine.

> **No ROMs are included.** You must supply your own MAME ROM sets and place
> them yourself in the `roms` folder of each game (see
> [Installing your ROMs](#installing-your-roms)).

## What's new

- **v1.15** — the display settings are now shared by both games (set them once). The d-pad now works in the options menu.
- **v1.14** — the options menu (F1) now works with the **mouse** (pointer and wheel) and with a **pad or yoke**. Fixed: HOT SPOTS, CURVE and REFLECTION are now saved.
- **v1.13** — vector monitor look, three new lines in the options menu (F1), all OFF by default: **HOT SPOTS** (brighter line ends and corners), **CURVE** (curved tube face), **REFLECTION** (glass reflection in the corners). The **PHOSPHOR** trail is now smoothed into streaks instead of a string of dots.
- **v1.12** — new **CONTROLS** page (F1): assign gamepad, yoke and mouse buttons in the game, including the mouse button that fires the tow cable. **F1 now pauses the game**, F1 again resumes.
- **v1.11** — bloom (glow) fix: the halo was barely visible on red and blue beams. Your ship, your lasers and the red enemy fire now glow like the rest.
- **v1.10** — bloom (glow) added to both games, **GLOW** line in the options menu (F1).

## Download

A ready-to-play package — **one program, `AtariStarWarsArcadeRE.exe`**, with an empty
`roms` folder and **no ROMs** — is on the [Releases](../../releases) page. Unzip
it anywhere, put your ROM sets in `roms`, run `AtariStarWarsArcadeRE.exe`.

The selection page has a **GITHUB PAGE** button and an **UPDATE** button: it
checks the latest release here and, when there is a newer one, replaces the exe
and restarts (your ROMs, settings and high scores are kept).

**Requirements:** Windows 10 or 11 (64-bit), a graphics card with OpenGL 3.3.
Nothing to install: the C runtime is built into the exe. It is not code-signed:
Windows SmartScreen or an antivirus may ask you to confirm the first launch.

![Game selection page](docs/widescreen/selection.png)

| Star Wars — 16:9 cockpit | The Empire Strikes Back — AT-AT walkers |
|---|---|
| ![Star Wars](docs/widescreen/starwars-play.png) | ![ESB walkers](docs/widescreen/esb-walkers.png) |
| ![Star Wars title](docs/widescreen/starwars-title.png) | ![ESB space](docs/widescreen/esb-space.png) |

![Options menu](docs/widescreen/options-menu.png)

## Features

| | |
|---|---|
| **True 16:9** | The games' own field is widened: 3D objects, stars and lasers use the full width, the cockpit guns sit at the edges of the wider picture, lasers start from the moved guns. The **SCREEN** line of the options menu switches between 16:9 and the original 4:3, live. |
| **Vector options menu** | Press **F1** (also shown at launch). Drawn with the game beam and an AVG-style stroke font. |
| **Presets** | `ARCADE 1983` / `ARCADE 1985` (the cabinet: original 4:3 screen, original timing, no phosphor trail, no glow, no autofire) and `MODERN PC` (16:9, 120 Hz+ presentation, short phosphor trail, glow, autofire). Any change shows `CUSTOM`. |
| **Smoothness** | `DISPLAY 120HZ+` redraws at the monitor's refresh rate and recomputes the phosphor decay every frame; game speed is unchanged. |
| **Glow** | A soft halo around the beams, like a vector monitor. The **GLOW** line of the options menu sets it from OFF to 10 (default 4). `ARCADE` presets turn it off. |
| **Autofire** | Hold a trigger to fire repeatedly; rate 1–30 shots/s. |
| **Controllers** | Mouse, keyboard, gamepads and flight yokes (GRS Star Wars Flight Yoke included). Every connected controller is read; buttons are assigned in the game (**F1 → CONTROLS**). |
| **Game selection page** | Both title logos, framed, drawn as vectors, with the Star Wars attract-mode theme playing in a loop. The logos and the music are produced by the games themselves on first run, so the page contains no ROM data. |
| **Fullscreen** | Both games and the selection page start in borderless fullscreen (**Alt+Enter** toggles). |
| **Clean audio** | XAudio2 stream fixed (no crackle). |

## Display options (F1)

Open the menu with **F1** (the game pauses). The display settings are **shared by both games**.

| Line | What it does | Values |
|---|---|---|
| **PRESET** | `ARCADE` gives the look of the cabinet, `MODERN PC` the recommended PC settings. Changing anything else shows `CUSTOM`. | ARCADE · MODERN PC |
| **FULLSCREEN** | Borderless fullscreen (also **Alt+Enter**). | ON · OFF |
| **SCREEN** | Wider field of view, or the original picture. | 16:9 · 4:3 |
| **VSYNC** | Syncs with the monitor, to avoid tearing. | ON · OFF |
| **SMOOTHNESS** | Redraws at your monitor's refresh rate; game speed is unchanged. | ORIGINAL · DISPLAY 120HZ+ |
| **PHOSPHOR** | Trail left by moving objects. Higher is longer; 6–12 ms is a good start. | 0 ms (off) and up |
| **GLOW** | Soft halo around the beams. | OFF to 10 |
| **HOT SPOTS** | Line ends and corners burn brighter, as on a vector monitor. | OFF to 10 |
| **CURVE** | Curved face of the tube. Menus stay flat. | OFF to 10 |
| **REFLECTION** | Light reflected by the glass, in the corners. | OFF to 10 |
| **LINE WIDTH** | Thickness of the beams. | number |
| **BRIGHTNESS** | Intensity of the beams. | number |

**HOT SPOTS**, **CURVE** and **REFLECTION** are off by default: try 5 to start.

## Installing your ROMs

Use your own, legally obtained **MAME** ROM sets, as zip files. Chips are
recognised by their CRC, as MAME does, so older sets with different file names
work too. Nothing is ever written to your zips: every 16:9 change is applied in
memory when the game loads.

| Game | MAME set | Put it here |
|---|---|---|
| Star Wars | `starwars` (revision 2, or revision 1 `starwars1`) | `roms/starwars.zip` |
| The Empire Strikes Back | `esb` | `roms/esb.zip` |

If a ROM set is missing or incomplete, the game says which file it expected and
where.

## Folder layout (ready to play)

```
AtariStarWarsArcadeRE.exe        <- run it: the selection page
roms/
    starwars.zip                 <- your ROM set
    esb.zip                      <- your ROM set
```

Created next to the exe as you play: `starwars.ini` / `esb.ini` /
`selection.ini` (settings), `starwars.nv` / `esb.nv` (high scores), `logos/`
(the title logos and the theme, drawn by the games on first run).
`AtariStarWarsArcadeRE.exe --game starwars` or `--game esb` starts a game directly.

## Controls

| Action | Mouse | Keyboard | Controller (Windows button no.) |
|---|---|---|---|
| Aim (yoke) | move | arrow keys | stick |
| Fire (triggers) | left button · Star Wars: right button too | Left Ctrl, Alt | 1, 2 |
| Thumb buttons — Star Wars: fire · **ESB: tow cable** | ESB: right & middle buttons | Space, Shift | 3, 4 |
| Insert coin | — | 5 | 7 |
| Options menu (pauses the game, F1 again resumes) | — | F1 | — |
| Quit | — | Esc | — |

In ESB the **tow cable** is fired from the yoke's thumb buttons, exactly as on
the cabinet; autofire never applies to them, so a held button does not spend
all four cables.

### Remapping a controller

Buttons of your gamepad, yoke and mouse are set in the game: **F1 → CONTROLS**, pick an action, press Enter, then the button.

In the menu: mouse (point, wheel to change line, left click raises a value, right click lowers it), or pad / yoke (stick or d-pad to move and adjust, fire to select, left fire to go back). The same settings are stored in the `.ini`:

In `starwars.ini` / `esb.ini`, section `[joystick]`:

```ini
ignore=ROCCAT            ; device names to skip, ';'-separated (e.g. a mouse dock that poses as a joystick)
button_fire_r=1          ; numbers as shown in Windows' "Game Controllers" panel, 0 = none
button_fire_l=2
button_thumb_r=3
button_thumb_l=4
button_coin=7
deadzone=19
```

## Building

Visual Studio 2022 (Build Tools are enough), x64:

```
cmd /c trilogy_src\build_trilogy.bat    -> trilogy_src\AtariStarWarsArcadeRE.exe
```

One exe from three parts on one platform layer (`c_src/platform/windows`):
Star Wars ([`c_src/`](c_src/README.md), the C port), The Empire Strikes Back
([`esb_src/`](esb_src/README.md), its board in C++ namespace `esb`), and the
selection page ([`selector_src/`](selector_src/README.md)). The scripts use the
VS 2022 *Build Tools* path; edit the `VsDevCmd.bat` line for another edition.
The C port alone still builds as upstream: `c_src\build_win_bt.bat` ->
`sw_win.exe` (Star Wars only).

## How the 16:9 widening works

Full details, addresses and values: [Star Wars changes](docs/widescreen/PATCHES-16-9.md)
· [The Empire Strikes Back changes](docs/widescreen/PATCHES-ESB-16-9.md).

**Star Wars** (C port, see [`c_src/`](c_src/README.md)):

- object clamp `VGEDG` ±510 → ±680, laser origins `VGLIM` ±480 → ±730,
  new HUD anchors `VGHUD` ±650 (score and wave stay on screen);
- star visibility cone widened ×4/3;
- 16:9 picture space in the renderer;
- cockpit guns: the four `VOFF` words of the vector ROM set to ±650, in memory.

**The Empire Strikes Back** (real ROM, see [`esb_src/`](esb_src/README.md)):

- the board's extra hardware: second ROM bank at `$A000`, the **137412-101
  Slapstic** protection chip (state machine from MAME), 64K sound map;
- the 6809's dead bus cycles in indexed addressing, also from MAME: the
  Slapstic's alternate bank sequence (`$9Exx`, `$FFFF`, `$9B5x`) is keyed on
  them, and the game crashes without them;
- in memory: object clamp ±680, star cone ×1.31 (a 25-byte 6809 routine in free
  ROM space), snowspeeder and space-phase guns moved to 4/3 of their offset,
  laser-origin table moved with them.

## Credits and license

- Disassembly, C port, emulator twin and PC engine: **Tim Cottrill**
  (this repository's upstream). See [README-upstream.md](README-upstream.md) (the original project README).
- Slapstic 137412-101 logic and 6809 dead-cycle table: from **MAME**
  (`slapstic.cpp`, `m6809.lst`, BSD-3-Clause; Aaron Giles, Nathan Woods and
  the MAME team).
- Source licenses: see [LICENSE](LICENSE) and the SPDX headers of each file
  (GPL-2.0 / GPL-3.0-or-later, plus the Unlicense/MIT-style vendored files).

*Star Wars* and *The Empire Strikes Back* are trademarks of Lucasfilm Ltd. The
games are © Atari / Atari Games. This is a non-commercial fan project, not
affiliated with or endorsed by Lucasfilm, Disney or Atari. **No ROM data is
distributed**; you need your own ROM sets.
