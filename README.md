**English** · [Français](README.fr.md)

# ATARI Star Wars Arcade — Recomp Edition

[![Watch the trailer on YouTube](docs/vr/trailer.jpg)](https://youtu.be/oH2hwTSsn6s)

**[▶ Watch the trailer on YouTube (4K, 1 min 47)](https://youtu.be/oH2hwTSsn6s)**

**Star Wars (1983)** and **The Empire Strikes Back (1985)**, Atari's vector
arcade classics, **recompiled for modern PCs**: a true 16:9
field of view (not a stretched 4:3 picture), a vector-drawn options menu in the
games' own style, 120 Hz+ smoothness, autofire, full controller support, and a
vector game-selection page. **Since v2.0, both games can also be played in virtual
reality**, in the cockpit cabinet or with the battle all around you.

- **Star Wars (1983)** runs on the [C port](c_src/README.md) of this
  repository: Atari's 6809 program translated to C.
- **The Empire Strikes Back (1985)** runs its original ROM on emulated 6809
  cores ([`esb_src/`](esb_src/README.md)), behind the same PC engine.

> **No ROMs are included.** You must supply your own MAME ROM sets and place
> them yourself in the `roms` folder of each game (see
> [Installing your ROMs](#installing-your-roms)).

## What's new

- **v2.0** — **virtual reality** for both games: sit in the 1983 cockpit cabinet in an arcade, or play in full VR with no screen at all. Binaural sound, VR controllers, a new VR menu. In both 2D and VR: voices at the speed of the real cabinet, and no more slowdown in Empire's walkers level. See [Virtual reality](#virtual-reality).
- **v1.15** — the display settings are now shared by both games (set them once). The d-pad now works in the options menu.
- **v1.14** — the options menu (F1) now works with the **mouse** (pointer and wheel) and with a **pad or yoke**. Fixed: HOT SPOTS, CURVE and REFLECTION are now saved.
- **v1.13** — vector monitor look, three new lines in the options menu (F1), all OFF by default: **HOT SPOTS** (brighter line ends and corners), **CURVE** (curved tube face), **REFLECTION** (glass reflection in the corners). The **PHOSPHOR** trail is now smoothed into streaks instead of a string of dots.
- **v1.12** — new **CONTROLS** page (F1): assign gamepad, yoke and mouse buttons in the game, including the mouse button that fires the tow cable. **F1 now pauses the game**, F1 again resumes.
- **v1.11** — bloom (glow) fix: the halo was barely visible on red and blue beams. Your ship, your lasers and the red enemy fire now glow like the rest.
- **v1.10** — bloom (glow) added to both games, **GLOW** line in the options menu (F1).

## Virtual reality

| Star Wars, full VR | The Empire Strikes Back, full VR |
|---|---|
| ![Star Wars in full VR: towers](docs/vr/star-wars-full-vr.gif) | ![Empire in full VR: a walker](docs/vr/empire-full-vr.gif) |
| ![Star Wars in full VR: the trench](docs/vr/star-wars-trench.gif) | ![The selection page](docs/vr/menu.gif) |

| Star Wars, in the cabinet | The Empire Strikes Back, in the cabinet |
|---|---|
| ![Star Wars in the cabinet](docs/vr/star-wars-cabinet.gif) | ![Empire in the cabinet](docs/vr/empire-cabinet.gif) |

**Lean out of the cabinet to see its side art**

![Lean out of the cabinet to see its side art](docs/vr/cabinet-outside.gif)

Both games can now be played in a VR headset, in two ways: sitting in the arcade cabinet, or with no cabinet, in the middle of the battle. The classic 2D versions are still there, with two fixes.

**What it brings.** In 1983 you climbed into a cabin to fly an X-wing. On a PC monitor the cabin, the distance of the ships and the sound all around you were missing. VR gives all three back: sit in the machine as it was, or step through the screen.

**My rule: leave the original game alone.** Speed and rules are still Atari's. VR only changes how the game is shown, heard and controlled. There is one exception, the walkers level of Empire, explained below.

### Two ways to play in VR

- **Full VR.** No screen, no cabinet: ships, stars and shots sit at their own distance around you. *Why it works:* the 1983 program already worked out how far away every object was in order to draw it. I use those distances; I did not invent the depth.
- **In the cabinet.** You sit in the cockpit machine, with the flat game on its screen. *Why flat:* that is how it was played in the arcades.

### The picture: what I chose, and why

- **The sight adapts to distance.** It moves to the depth of whatever you aim at: a TIE, a trench wall, the floor. With nothing under it, it goes back to the distance. *Why:* at a fixed depth, your eyes would have to choose between sight and target, and see one of them double. The move takes about 60 ms; slower, it lagged behind the target.
- **Lasers end on the sight,** in a straight line from the guns. *Why:* they used to look bent or doubled halfway.
- **Measured depth, not a show-off effect.** *Why:* I tried stronger, and it hurt my eyes. I went back to the comfortable setting.
- **Smooth picture, original speed.** The game only works out its world 10 to 20 times a second; I add the pictures in between. The movement takes 60% of the time between two results. *Why 60%:* spread over all of it, the game felt slower than the original although its speed was the same. The cost is a small picture delay, about 60 ms.
- **Lines are followed one by one from one picture to the next.** *Why:* when a ship turned, its lines swapped places and it seemed to lose its shape.
- **The trench is drawn slightly larger in full VR.** *Why:* its walls came too close to the eyes, and the sight ended up behind them.
- **Score and shields in front, stars at the very back.** *Why:* you read at a glance, and space keeps its depth.
- **The logo and the opening text recede to the horizon,** as in the films.
- **Thinner lines,** about 40% thinner than in my first tests. *Why:* thick lines hid the details of the ships. Stars keep their size, or they would vanish.
- **Your own ship stays in front of the enemies,** and the Executor sits far behind the text. *Why:* on a flat screen everything is at one level; in depth, a distant object drawn in front is jarring.
- **No phosphor trail in VR.** *Why:* it looks good on a monitor, but can make you see double in a headset. VR therefore has its own picture settings.

### Sound

The two VR modes sound different, because you are not sitting in the same place. Effects, music and voices are still those of the original games.

*In the cabinet: the sound of a real machine*

- **Two speakers behind your head, bass under the seat.** *Why:* that is the layout in Atari's manual. Everything comes from the speakers, as in the arcade, not from the screen.
- **The circuit of the real sound board.** Atari engineer Jed Margolin gave it a "stereo faker": the sound goes through a 13.5 ms delay line, then is added on the left and subtracted on the right. The music is also a little quieter than the effects, as on the original board. *Why:* this is what widened the sound in the cabin.
- **A very light resonance** from the walls, roof and floor. *Why:* you should feel the enclosed cabin without it getting in the way.
- **Raised treble.** *Why:* without it, the cabin muffled the sound.
- **About 5 dB more bass.** *Why:* I missed it in my tests.
- **The arcade around you,** muffled, through the two open sides and a little from behind, about 25 dB below the game. *Why so low:* it is background; the game always comes first. Its volume can be set (`arcade_volume`), down to off.

*In full VR: binaural sound, all around you*

- **Every effect comes from whatever makes it.** An enemy shot, an explosion or a passing ship is heard where it is, and the sound follows it. Your guns fire left, then right, ahead of you. *Why ahead:* too far to the sides, the shots seemed to come from your ears. Music surrounds you, voices are in the centre, as in a pilot's helmet. *Why:* placed in the centre or on both sides at once, sounds had no direction.
- **No stereo faker here.** *Why:* it blurs direction on purpose, the opposite of what full VR needs.
- **Sounds stay put when you turn your head.** *Why:* a shot from the left must stay on the left, even if you look away.
- **Real ear measurements:** a sound from the right reaches the right ear slightly earlier and louder, and a sound from behind is duller. Measurements: KEMAR dummy head (Bill Gardner and Keith Martin, MIT Media Lab, 1994).
- **About 6 dB more bass,** for the same reason as in the cabinet.
- **No arcade ambience.** *Why:* you are no longer in an arcade.
- *Limits:* the ears measured are a dummy's, so the effect varies from person to person. Use headphones, or the headset's own speakers.

*In the VR menu*

- **The Star Wars opening or the Imperial March,** depending on the game, played by the sound chips of the original boards. *Why:* the menu first played the Cantina tune, and the main theme is what you expect on the way in.
- **Quieter** than in my first tests, where I found it too loud.

*In every mode, 2D included:* voices are 5% faster and slightly higher. *Why:* the cabinet runs its speech chip faster than standard, and my voices were too slow. The rest of the 2D sound is unchanged.

### The cabinet and the arcade

![The cockpit cabinet, modelled in Blender, turning on itself](docs/vr/cabinet-turntable.gif)

*The cockpit cabinet, modelled in Blender.*

- **A cabinet rebuilt from the original, in Blender:** I modelled it in 3D from cut plans, Atari's manual and photos of real machines.
- **30% larger than the real one.** *Why:* at life size I felt cramped in the headset. The game picture keeps the same apparent size.
- **The yoke follows your aim:** it turns left and right, and its grips tilt.
- **The screen reflects in the cockpit,** within a limit. *Why:* a white flash must not dazzle you.
- **A 1980s arcade around you:** 24 machines, each with its own invented game running on screen, a few players seen from behind, light shifting on the carpet. *Why so dark:* it adds life without pulling you away from the game.

### VR controls

- **Aim:** point either controller at the picture. *Why:* I first copied the cabinet's two-handed grips; it was too complicated, and pointing is more precise.
- **Recentre:** the side button of the aiming hand. *Why:* so you can play with your hands on your knees.
- **Fire:** triggers. **Coin:** click a stick. **Leave VR:** Y.
- **Tow cable (Empire):** X on the left controller, or A or B on the right. *Why not the triggers:* cables are limited, and autofire would spend them all at once.
- **Free play by default in VR.** *Why:* with a headset on, there is no coin at hand.
- **VR controllers, gamepad or mouse:** the last one you use takes the aim. Nothing to set.

### The Empire Strikes Back: the walkers level

- **No more slowdown.** *Why:* with several walkers on screen the 1985 board could not keep up, and the game ran at half speed. In a headset that felt like stutter.
- **The level keeps a normal length:** 20 to 25 seconds if you survive, against 17 to 41 on the original board depending on the game. *Why mention it:* without the slowdown, it was over in less than 10 seconds.
- **The trade-off:** crowded moments are a little harder than on the cabinet. This also applies in 2D.

### Menu

- **VR MODE** leads to the choice of game, then of mode.
- **One click to play:** the program starts Virtual Desktop if needed, waits for the headset and starts the game by itself.
- **Back:** the Back button or Esc. In a VR game, Y returns to the menu.
- **UPDATE also installs the VR files.** From a 1.x version it takes two clicks: the first updates the program, then VR MODE downloads the rest.

### Good to know

- I built and tested it with a Meta Quest 3 and Virtual Desktop. I have not tried other headsets.
- I have not made the 3D screen inside the cabinet yet.
- **No ROMs are included.**
- Arcade ambience: "Arcade 1983" by Andy Hofle, non-commercial use.

## Download

A ready-to-play package — **one program, `AtariStarWarsArcadeRE.exe`**, the VR files, an empty
`roms` folder and **no ROMs** — is on the [Releases](../../releases) page. Unzip
it anywhere, put your ROM sets in `roms`, run `AtariStarWarsArcadeRE.exe`.

The selection page has a **GITHUB PAGE** button and an **UPDATE** button: it
checks the latest release here and, when there is a newer one, replaces the exe and
the VR files, then restarts (your ROMs, settings and high scores are kept).

**Requirements:** Windows 10 or 11 (64-bit), a graphics card with OpenGL 3.3.
Nothing to install: the C runtime is built into the exe. VR needs a headset with an
OpenXR runtime; it was made with a Meta Quest 3 and Virtual Desktop. It is not code-signed:
Windows SmartScreen or an antivirus may ask you to confirm the first launch.

![Game selection page](docs/vr/menu.gif)

| Star Wars, 2D | The Empire Strikes Back, 2D |
|---|---|
| ![Star Wars in 2D](docs/vr/star-wars-2d.gif) | ![Empire in 2D](docs/vr/empire-2d.gif) |

| Star Wars — 16:9 cockpit | The Empire Strikes Back — AT-AT walkers |
|---|---|
| ![Star Wars](docs/widescreen/starwars-play.png) | ![ESB walkers](docs/widescreen/esb-walkers.png) |
| ![Star Wars title](docs/widescreen/starwars-title.png) | ![ESB space](docs/widescreen/esb-space.png) |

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

Open the menu with **F1** (the game pauses).

**Set it once, for both games.** The display settings are shared: what you change in Star Wars also applies to The Empire Strikes Back, and the other way round. VR has its own picture settings.

![Options menu of version 2.0](docs/widescreen/options-menu.png)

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
openxr_loader.dll                <- these four: needed for VR only
cabine.bin                       <- the cabinet and the arcade
ecrans.bin                       <- the screens of the other machines
salle.wav                        <- the sound of the arcade
roms/
    starwars.zip                 <- your ROM set
    esb.zip                      <- your ROM set
```

Created next to the exe as you play: `starwars.ini` / `esb.ini` /
`selection.ini` (settings; VR has its own: `starwars_vr.ini` / `esb_vr.ini`), `starwars.nv` / `esb.nv` (high scores), `logos/`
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

The four VR files are not in the repository: take them from the release zip and put
them beside the exe. The programs that made them are in `c_src/tools`
(`build_cabin.py`, `build_people.py`, `build_room.py`, `hall_games_invented.py`,
`make_cabin.py`, `make_hall_sound.py`).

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
- Arcade ambience: "Arcade Ambience 1983", Andy Hofle (arcade.hofle.com), free for non-commercial use.
- Binaural ears: KEMAR measurements, Bill Gardner and Keith Martin, MIT Media Lab, 1994.
- Sound circuit: Jed Margolin's own [account of the Atari vector generators](https://www.jmargolin.com/vgens/vgens.htm).
- Players in the arcade: made from Blender Studio's Human Base Meshes (CC0).
- OpenXR loader and headers: The Khronos Group (Apache-2.0 OR MIT).
- Source licenses: see [LICENSE](LICENSE) and the SPDX headers of each file
  (GPL-2.0 / GPL-3.0-or-later, plus the Unlicense/MIT-style vendored files).

### Cabinet artwork

**All the visuals of the arcade cabinet belong to Atari and Lucasfilm Ltd.:** side
art, marquee, control panel, logos, characters and ships. They are shown here only
to recreate the original 1983 machine. They are **not** covered by this project's
open-source license, and no right to reuse them is granted.

*Star Wars* and *The Empire Strikes Back* are trademarks of Lucasfilm Ltd. The
games are © Atari / Atari Games. This is a non-commercial fan project, not
affiliated with or endorsed by Lucasfilm, Disney or Atari. **No ROM data is
distributed**; you need your own ROM sets.
