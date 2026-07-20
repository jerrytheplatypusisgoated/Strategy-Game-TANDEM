# MILITARY STRATEGY — THE GREAT WAR, 1914–1918

A turn-based tactics game on the **WWI Western Front** — command **infantry, cavalry,
rhomboid tanks, field artillery and armoured walkers** across a **9-mission** Great War
campaign, fought on a **huge scrolling isometric hex map** with chain-reaction explosions
and escalating kill combos. Inspired by Blue Byte's *Historyline: 1914-1918*. Rewritten from
the ground up in **C++17 on [raylib](https://www.raylib.com/)**, packaged as a native,
double-clickable macOS app.

> This is the C++ successor to the old Python/Pygame prototype (kept in `legacy_sdl/`).
> The renderer, AI and every sound effect are generated in code; the hand-drawn **pixel-art
> sprites** (infantry, mech, grassland & forest hexes) are **baked into the binary** (see
> `tools/gen_assets.py`). Either way there are no loose asset files at runtime — the whole
> game ships as a single self-contained binary.

## Run it

```bash
cd ~/military-strategy-app
make            # build            (build/military_strategy)
make run        # build + play
make app        # package dist/MilitaryStrategy.app
open "dist/MilitaryStrategy.app"
```

The raylib static library ships in `vendor/`, so `make` is all you need — no Homebrew,
no SDL, no external packages.

## The game

Fought on a **big isometric hex battlefield that runs off the edge of the screen**, rendered
with **hand-drawn pixel-art tiles** (grassland & forest) and **unit sprites** (infantry & the
armoured walker). Pan the camera to see it all (drag with the middle mouse button, **WASD**/arrow
keys, shove the mouse into a screen edge, or click the **minimap** in the corner). Deploy your force, seize the high
ground, and complete the objective. An **enemy danger overlay** shows which hexes you'd be shot
on before you commit a move (toggle with **T**). Terrain matters: forests and rubble give cover
and block line of sight, hills grant range, rivers cross only at the bridges. **Hover any unit**
for an inspect card (health, cover, armour, hit chance).

**Chain reactions & combos.** Tanks, walkers and guns **cook off when destroyed**, detonating
into everything around them — set up a blast in a packed formation and watch it cascade. Every
kill in a chain feeds a **combo meter** that pumps up your damage and your requisition payout,
so a single well-placed shell can snowball into a whole enemy line going up at once.

Between missions you return to **Field Headquarters**: spend **requisition** (earned from kills,
combos and victories) to **recruit new formations**, **level them up**, and **upgrade their
abilities** — each ability has three ranks that unlock bigger blast radii, cluster munitions,
incendiary fire, concussion stuns and shields. Your regiment — survivors, promotions and
purchases — **carries over** and grows across the campaign. Three difficulties (default
**Recruit** is forgiving).

Two settings on the title screen:

- **Difficulty** — Recruit / Veteran / Elite (scales enemy toughness and firepower).
- **Aesthetic** — six visual themes that reskin the entire palette live. The default
  **Great War** is the muddy Western Front; the rest are alt-history "punk" skins:
  **Dieselpunk**, **Steampunk**, **Solarpunk**, **Cyberpunk**, **Aetherpunk**.

### Your formations

| | Role | Signature ability |
|---|---|---|
| **Infantry** | Rifle platoon; holds and takes ground | **Grenade** → *Frag Cluster* → *Cluster Bombs* (bigger blast + sub-munitions + fire) |
| **Cavalry** | Fast, far-seeing, exposed | **Charge** → *Lancer/Devastating Charge* (extra move + a charged, crit-heavy first strike) |
| **Tank** | Rhomboid landship, heavily armoured | **AP Shell** → *HEAT/Devastator Round* (armour-piercing; explosive + stun at max rank) |
| **Artillery** | Long-range indirect fire | **Barrage** → *Heavy/Firewall Barrage* (wider saturation + incendiary fire) |
| **Pioneers** | Engineers who repair & heal | **Field Repair** → *Field Hospital/Miracle Rally* (bigger heal + shields + cleanse) |
| **Walker** | Experimental assault walker | **Mortar Salvo** → *Rocket Barrage/Firestorm* (huge blast + fire) |

Each ability has **three ranks**, bought at Headquarters. The enemy fields the same arsenal plus
a **Command Tank** boss (an A7V-style landship).

## The campaign

Nine missions with a mix of objectives, not just "kill everything":

1. **The Frontier, 1914** — destroy all enemy forces (open ground)
2. **Reconnaissance in Force** — *break through* and get a unit onto the far ridge
3. **The Somme, 1916** — force the river crossings and destroy the line
4. **Hold the Line** — *survive* 8 turns against reinforcing waves
5. **The Crossroads** — *seize and hold* the central hex for 3 turns
6. **Breakthrough** — *punch a unit through* to the enemy rear
7. **The Counterattack** — destroy a massed armoured thrust
8. **The Kaiserschlacht** — *survive* 10 turns of the great offensive
9. **The Hundred Days, 1918** — *assassinate* the enemy command landship

### Tactics

- Each unit gets one **move** and one **action** per turn (move-then-act, or act in place).
- **Fire** needs line of sight and range; hit chance drops with distance and enemy cover.
- **Overwatch** ends a turn watching — anything that moves into view gets a reaction shot.
- **Abilities** have cooldowns; artillery can't fire the turn it moves, but Barrage is indirect.

## Controls

| Input | Action | Input | Action |
|-------|--------|-------|--------|
| **Click** unit | Select | **F** | Fire (then click a target) |
| **Click** ground | Move | **Q** | Special ability |
| **Click** enemy | Attack | **O** | Overwatch |
| **Right-click** | Cancel / deselect | **H** | Heal (Support) |
| **Tab** | Cycle units | **Space** | End turn |
| **Esc** | Cancel aiming | **Enter** | Advance menus |

**Move the camera** (the map is bigger than the screen): drag with the **middle mouse button**,
**WASD** / arrow keys, push the mouse into a **screen edge**, or **click the minimap**. The camera
also follows the action automatically on the enemy's turn.

## Layout

```
Makefile              build / run / app
src/game.h            data model, constants, cross-module declarations
src/game.cpp          rules: pathfinding, LOS/fog, combat, abilities, AI, missions
src/render.cpp        all drawing: board, terrain, unit art, overlays, HUD, menus
src/fx.cpp            particles, tracers, floating damage numbers, rings
src/audio.cpp         every sound effect, synthesised as a PCM waveform at startup
src/main.cpp          window, input, screen flow, headless screenshot harness
src/assets_embed.h    pixel-art sprites embedded as byte arrays (generated)
assets/               source PNGs for the embedded sprites (infantry, mech, grass, forest)
vendor/raylib/        vendored raylib static lib + headers
tools/make_app.sh     .app packager
tools/gen_assets.py   regenerates assets/ + src/assets_embed.h from the source art
legacy_sdl/           the original Python/Pygame prototype + abandoned SDL2 stub
```

## Screenshot harness

The game can render itself headlessly for visual checks and smoke-testing:

```bash
./build/military_strategy --shot --mission 0 --select 0 --frames 120 --out shot.png
./build/military_strategy --shot --auto --mission 2 --frames 1500 --out battle.png  # AI plays itself
```

Flags: `--title`, `--brief`, `--mission N`, `--select K`, `--aim`, `--abil`, `--enemy`,
`--auto`, `--hover --hx X --hy Y`, `--frames N`, `--out FILE`, `--seed S`.
`--shot` fixes the timestep so frames are deterministic.
