# Tinytopia

**A cozy town and theme-park tycoon, written in C with [raylib](https://www.raylib.com/).**

Build roads, homes, shops, factories and rides. Every citizen has needs, a personality, friends,
moods and a story. Keep them happy and your hamlet grows into a city. If you neglect them, they pack their
bags and leave.

![Overview](docs/screenshots/overview.png)

| Citizens with feelings | Golden hour | Night | Seasons & holidays |
|---|---|---|---|
| ![Citizen](docs/screenshots/citizen.png) | ![Golden hour](docs/screenshots/golden.png) | ![Night](docs/screenshots/night.png) | ![Winter](docs/screenshots/winter.png) |

## Features

- **Living citizens.** Each citizen has 7 needs (hunger, energy, fun, social, hygiene, shopping, comfort), two of
  15 personality traits (Thrill Seeker, Foodie, Loner, Night Owl, Spooky, Geek and more), a wallet, a home,
  a job, friends, a partner and sometimes a pet. They plan their day, walk the sidewalks, queue for rides,
  complain about litter and pollution, fall in love, have babies, grow old and pass away.
- **Feelings you can see.** Emote bubbles above their heads, thoughts in the inspector ("That coaster was
  AMAZING!", "Ugh, the air here stinks!"), and a happiness score that drives the whole town.
- **Build your world.** Roads with auto-tiling, park paths, terraforming (grass, sand, water) and 60+
  buildings across housing, shops, industry, attractions, parks, services and seasonal decorations.
- **Animated attractions.** Six coaster styles with trains that climb ramps, a go-kart track, a swinging
  pirate ship, a toy train, a petting zoo with wandering animals, arcade, skate park, gladiator arena, dungeon
  escape room, haunted graveyard, space museum, crystal cave and more.
- **The catalog.** Every 3D model from every asset pack (about 1,700) can be placed as decoration, with
  thumbnails.
- **Tycoon economy.** Ticket sales, taxes, rent, exports, clean energy, upkeep, tax and price sliders, and
  income graphs.
- **Events.** Fires (fire trucks drive to them), night-time raiders (police stop them), tourists (and aliens),
  Halloween zombies, festive winters with snow, and illness (clinics heal).
- **Town requests.** Residents ask for what the town lacks ("We're hungry! Build another place to eat."),
  each with a deadline. Meet them for cash, a mood boost and a streak bonus; miss them and people grumble.
- **Variety matters.** Citizens remember where they have been. The same food stall or playground every
  day gets dull ("Playground again? Same old, same old."), restores less and pushes them to look for
  something new, so a town thrives on a mix of places, not more copies of one.
- **Town policies.** Street Sweepers, Neighbourhood Watch, Tourism Campaign, Community Festivals and a
  Clean Air Act: programmes with a daily cost that grows with your population, so a rich town has
  something to spend on, and a broke one loses them.
- **Progression.** Town ranks from Hamlet to Megalopolis, 9 medals with cash rewards, and buildings that
  unlock as your population grows. Growth needs jobs as well as homes.
- **Atmosphere.** HDR linear lighting with soft, hardware-filtered shadows from the sun and moon, contact
  shadows, wall-base ambient occlusion and specular highlights. A post-processing stack adds bloom, filmic
  (ACES) tonemapping, time-of-day colour grading (crisp noon, warm golden hour, cool night), vignette and
  FXAA. At night, windows light up, street lamps glow, and shops spill light onto the pavement. Plus blended
  skyboxes, animated water with fresnel and sun glints, fog, four seasons, traffic and pets.
- Save and load, minimap, on-screen camera pad, data overlays (beauty, pollution, fire, health, police),
  a citizens list, an event chronicle and custom cursors.

## Building

Tinytopia needs a C99 compiler and OpenGL 3.3. raylib 5.5 is fetched automatically.

### Linux / macOS / MSYS2 (Make)

```bash
# Linux dependencies (Debian/Ubuntu)
sudo apt install build-essential git libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev libasound2-dev

make            # fetches raylib 5.5 into external/, builds build/tinytopia
make run        # build and play
make debug      # AddressSanitizer + UBSan build
make format CLANG_FORMAT="uvx clang-format"   # or any clang-format 16+
```

### Any platform (CMake)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
./build/tinytopia      # or build\Release\tinytopia.exe
```

The game finds `assets/` relative to the working directory or the executable, so you can run it from the
repository root or from the build folder.

### Assets

The `assets/` folder is generated from the Kenney zip packs by:

```bash
scripts/import_assets.sh [folder-with-zips]    # defaults to the repository root
```

It extracts GLB models with their texture atlas, the 64 px preview thumbnails, skyboxes, UI sprites, fonts
and sounds. The raw zips are git-ignored because their contents already live in `assets/`.

## Controls

| Input | Action |
|---|---|
| `W A S D` / arrows, right-drag | Pan camera |
| `Q` / `E`, middle-drag | Rotate camera |
| Mouse wheel, `+` / `-` | Zoom |
| Left click | Select citizen or building / place / drag roads |
| `R` | Rotate building (by default, buildings turn to face the nearest road) |
| Right click / `Esc` | Cancel the current tool |
| `Space`, `1` `2` `3` | Pause, game speed |
| `B` | Bulldoze |
| `O` | Cycle data overlays |
| `Tab` / `C` / `L` / `P` / `F1` | Stats & medals / citizens / chronicle / policies / help |
| `H` | Jump to the town hall |
| `F2` | Toggle shadows |
| `F3` | Toggle post effects (bloom, tonemapping, anti-aliasing) |
| `F5` / `F9` | Quick save / load |
| `F12` | Screenshot |

### Command-line options

```
--demo                 start in a pre-built showcase town
--no-shadows           disable shadow mapping (faster on software renderers)
--no-post              disable bloom / tonemapping / FXAA
--msaa                 enable 4x MSAA
--hour H, --season S   set the time of day (0-24) and season (0 spring .. 3 winter)
--simulate-days D      fast-forward the simulation, printing a daily report (balancing / testing)
--policies MASK        start with these policies enacted (bit 0 sweepers .. bit 4 clean air)
--screenshot N FILE    run N frames, save a screenshot and quit
--size W H             window size (minimum 1100 x 700)
--no-ui                hide the HUD and floating labels (clean screenshots)
--save FILE / --load FILE   save after start-up / load a save file
```

## Project layout

```
include/game.h      shared types, constants and module interfaces
src/main.c          entry point, command-line options, main loop
src/game.c          new game, demo town, per-frame update
src/defs.c          building catalog: every building assembled from Kenney pieces
src/world.c         terrain generation, roads, placement, BFS pathfinding, environment fields
src/citizens.c      needs, traits, schedules, friendships, life events, drawing
src/vehicles.c      traffic, service vehicles, pets
src/economy.c       time, money, seasons, events, medals, notifications
src/render.c        shadows, lighting, sky, terrain mesh, water, buildings, rides
src/build.c         tools: select, build, roads, bulldoze, terraform
src/ui.c            HUD, build menu, inspectors, windows, minimap, title screen
src/fx.c            particles (3D coins, hearts, stars, smoke, snow) and floating text
src/camera.c        orbit camera
src/save.c          binary save files
assets/shaders/     GLSL: lit (+ GPU skinning), depth, sky, water
scripts/            asset import and raylib setup
docs/               design notes, asset usage and screenshots
```

See [docs/DESIGN.md](docs/DESIGN.md) for how the simulation works and [docs/ASSETS.md](docs/ASSETS.md) for
where each asset pack is used.

## Credits

- Art, audio, fonts and UI by **[Kenney](https://www.kenney.nl)**, all CC0 (see `assets/licenses/`).
- Built with **[raylib](https://github.com/raysan5/raylib)** (zlib license).

Code is released under the MIT License (see [LICENSE](LICENSE)).
