// ============================================================================
//  MILITARY STRATEGY  ·  a turn-based tactics game
//  game.h — shared state, data model, and cross-module declarations
// ============================================================================
#pragma once
#include "raylib.h"
#include <vector>
#include <string>
#include <utility>

// ---- layout ---------------------------------------------------------------
constexpr int   WIN_W    = 1280;
constexpr int   WIN_H    = 800;
constexpr int   PANEL_X  = 960;          // right command panel
constexpr int   PANEL_W  = WIN_W - PANEL_X;
constexpr int   BANNER_H = 46;           // top phase banner
constexpr int   ACTION_H = 74;           // bottom action/help bar
constexpr int   GRID_W   = 30;           // the battlefield now stretches well past one screen
constexpr int   GRID_H   = 22;
constexpr int   TILE     = 60;           // reference size for unit art / fx
// hexagonal board (pointy-top, odd-r offset) drawn in an isometric projection:
// rows are foreshortened by ISO_SQUASH and tiles are extruded for a 2.5D look.
constexpr float HEX_SIZE  = 41.0f;                    // centre -> vertex (horizontal)
constexpr float ISO_SQUASH = 0.64f;                   // vertical foreshortening
constexpr float ISO_DEPTH  = 11.0f;                   // extruded tile thickness (px)
constexpr float HEX_W    = 1.7320508f * HEX_SIZE;     // flat-to-flat width   (~57.2)
constexpr float HEX_V    = 1.5f * HEX_SIZE * ISO_SQUASH;   // foreshortened row spacing
constexpr float BOARD_W  = HEX_W * (GRID_W + 0.5f);
constexpr float BOARD_H  = HEX_V * (GRID_H - 1) + 2 * HEX_SIZE * ISO_SQUASH;
// The board is bigger than the viewport, so ORIGIN is a fixed world origin and the
// camera (gCam) scrolls over it. The board viewport is the screen area left of the panel.
constexpr int   ORIGIN_X = 52;
constexpr int   ORIGIN_Y = BANNER_H + 44;
constexpr int   VIEW_X0  = 0, VIEW_X1 = PANEL_X;
constexpr int   VIEW_Y0  = BANNER_H, VIEW_Y1 = WIN_H - ACTION_H;

// ---- palette (C_ prefix: raylib's RED/BLUE/... are macros — never shadow) --
// These are runtime-swappable: applyTheme() (theme.cpp) rewrites them per aesthetic.
inline Color C(unsigned char r, unsigned char g, unsigned char b, unsigned char a = 255) { return Color{r, g, b, a}; }
inline Color C_BG0       = C(16, 20, 28);
inline Color C_BG1       = C(9, 12, 18);
inline Color C_PANEL     = C(20, 26, 36);
inline Color C_PANEL2    = C(28, 36, 50);
inline Color C_INK       = C(226, 232, 240);
inline Color C_INK_DIM   = C(140, 152, 170);
inline Color C_LINE      = C(44, 54, 70);
inline Color C_PLAYER    = C(64, 190, 130);   // friendly
inline Color C_PLAYER_D  = C(28, 120, 84);
inline Color C_ENEMY     = C(224, 86, 82);    // hostile
inline Color C_ENEMY_D   = C(150, 44, 44);
inline Color C_MOVE      = C(72, 150, 235);   // movement overlay
inline Color C_ATTACK    = C(232, 96, 86);    // attack overlay
inline Color C_SELECT    = C(250, 214, 90);   // selection accent
inline Color C_OVERWATCH = C(196, 150, 255);  // overwatch
inline Color C_HEAL      = C(120, 224, 176);
inline Color C_TERR[6]   = { C(48,70,52), C(30,52,38), C(84,80,58), C(28,62,100), C(98,88,68), C(66,66,74) }; // plains,forest,hill,water,road,rubble

// ---- visual themes --------------------------------------------------------
// TH_GREATWAR is the default: a muddy WWI Western Front (Historyline 1914-1918).
// The rest are the alternate "punk" aesthetics.
enum ThemeId { TH_GREATWAR, TH_DIESEL, TH_STEAM, TH_SOLAR, TH_CYBER, TH_AETHER, TH_COUNT };
void        applyTheme(int t);
int         themeCount();
const char* themeName(int t);
const char* themeTagline(int t);

// ---- geometry helpers -----------------------------------------------------
struct Pt { int x = 0, y = 0; };
inline bool inBounds(int x, int y) { return x >= 0 && y >= 0 && x < GRID_W && y < GRID_H; }
// hex distance (odd-r offset -> cube coords)
inline int hexDist(int ax, int ay, int bx, int by) {
    int aq = ax - ((ay - (ay & 1)) / 2), ar = ay;
    int bq = bx - ((by - (by & 1)) / 2), br = by;
    int dq = aq - bq, dr = ar - br, ds = (-aq - ar) - (-bq - br);
    dq = dq < 0 ? -dq : dq; dr = dr < 0 ? -dr : dr; ds = ds < 0 ? -ds : ds;
    return (dq + dr + ds) / 2;
}
// the six neighbours of a hex (dir 0..5), parity-dependent (odd-r)
inline void hexNeighbor(int x, int y, int dir, int& nx, int& ny) {
    static const int D[2][6][2] = {
        { {+1,0},{0,-1},{-1,-1},{-1,0},{-1,+1},{0,+1} },   // even rows
        { {+1,0},{+1,-1},{0,-1},{-1,0},{0,+1},{+1,+1} }    // odd rows
    };
    const int* d = D[y & 1][dir];
    nx = x + d[0]; ny = y + d[1];
}
// ---- camera (the board scrolls; screen = world + gCam) --------------------
inline Vector2 gCam = { 0, 0 };          // scroll offset, baked into tileCenter/pixelToHex
// cam-free ("world") centre of a tile — used for camera focus maths
inline Vector2 tileWorld(int x, int y) {
    return Vector2{ ORIGIN_X + x * HEX_W + (y & 1) * HEX_W * 0.5f + HEX_W * 0.5f,
                    ORIGIN_Y + y * HEX_V + HEX_SIZE * ISO_SQUASH };
}
inline Vector2 tileCenter(int x, int y) { Vector2 w = tileWorld(x, y); return { w.x + gCam.x, w.y + gCam.y }; }
Pt pixelToHex(float px, float py);   // screen point -> hex (defined in game.cpp)
void clampCamera();                  // keep the camera target over the board
void focusCameraWorld(float wx, float wy, bool instant);
void centerCameraOnSquad(bool instant);
bool onScreenWorld(float wx, float wy, float margin = 0.f);

// ---- terrain --------------------------------------------------------------
enum Terrain { T_PLAINS, T_FOREST, T_HILL, T_WATER, T_ROAD, T_RUBBLE, T_COUNT };
struct TerrainDef { const char* name; int moveCost; int cover; bool passable; bool blocksSight; };
const TerrainDef& terr(int t);
int  elevationAt(int x, int y);   // terrain height level (hills = high ground)

// ---- unit formations (platoons, armour, artillery, mechs) -----------------
enum UClass { U_INFANTRY, U_RECON, U_ARMOR, U_ARTILLERY, U_SUPPORT, U_MECH, U_WARLORD, U_CLASS_COUNT };
enum ArtKind { ART_INFANTRY, ART_RECON, ART_TANK, ART_ARTILLERY, ART_SUPPORT, ART_MECH, ART_HEAVYTANK };

// signature special abilities (one per formation)
enum Ability { ABIL_NONE, ABIL_GRENADE, ABIL_SPRINT, ABIL_APSHELL, ABIL_BARRAGE, ABIL_RALLY, ABIL_ROCKETS };

struct ClassDef {
    const char* name;   char glyph;
    int hp, move, range, dmg, aim, crit, vision, armor;
    int splash;         // AoE radius on normal attack (0 = single target)
    int art;            // ArtKind — how it is drawn
    bool healer;
    int  abil;          // Ability id
    int  abilCd;        // ability cooldown in turns
    const char* abilName;
    const char* blurb;
};
const ClassDef& cls(int c);

// ability descriptors (defined in game.cpp)
struct Unit;
int  abilRange(int ability);
int  abilAoE(int ability);
int  abilAoEOf(const Unit& u);         // rank-scaled blast radius
bool abilNeedsLOS(int ability);
bool abilTargetsGround(int ability);   // true = pick a tile, false = pick an enemy / self
bool abilIsSelf(int ability);

// ---- audio (procedurally synthesised in audio.cpp) ------------------------
enum Sfx { SFX_SELECT, SFX_MOVE, SFX_TREAD, SFX_SHOT, SFX_CANNON, SFX_HIT,
           SFX_EXPLODE, SFX_HEAL, SFX_LEVEL, SFX_OVERWATCH, SFX_MISS,
           SFX_WIN, SFX_LOSE, SFX_UI, SFX_COMBO, SFX_BIGBOOM, SFX_COUNT };
void audioInit();
void audioClose();
void sfx(int id);

// ---- a unit ---------------------------------------------------------------
struct Unit {
    int   id = 0;
    int   cls = U_INFANTRY;
    int   team = 0;              // 0 = player, 1 = enemy
    int   x = 0, y = 0;
    int   hp = 10, maxHp = 10;
    bool  hasMoved = false;      // used its move this turn
    bool  hasActed = false;      // used its action this turn (also blocks further move)
    bool  overwatch = false;     // will take a reaction shot
    int   cd = 0;                // ability cooldown remaining (turns)
    int   moveBonus = 0;         // extra move points this turn (e.g. Sprint)
    int   abilRank = 1;          // ability rank 1..3 (upgraded at HQ)
    int   burn = 0;              // turns of fire damage-over-time
    int   stun = 0;              // turns it will skip (shell-shock)
    int   shield = 0;            // absorbs incoming damage (from Rally)
    bool  charged = false;       // next attack lands a charge bonus (Cavalry)
    int   xp = 0, level = 1;
    int   facing = 1;            // -1 left, +1 right (art only)
    // visual walk animation (cosmetic; logic position is x,y)
    bool  anim = false;
    std::vector<Pt> animPath;
    float animT = 0.f;
    Vector2 vpos{0, 0};          // current interpolated pixel centre
    float hitFlash = 0.f;        // white flash timer on taking damage
    float lunge = 0.f;           // attack lunge/recoil timer
    float lungeDX = 0.f, lungeDY = 0.f; // lunge direction (toward target)
    float bob = 0.f;             // idle bob phase seed
    bool  alive() const { return hp > 0; }
    int   coverAt() const;       // terrain cover on current tile
};

// ---- floating combat text & particles live in fx.* ------------------------

// ---- screens / flow -------------------------------------------------------
enum Screen { SC_TITLE, SC_BRIEF, SC_PLAY, SC_WIN, SC_LOSE, SC_VICTORY, SC_BASE };
enum Phase  { PH_PLAYER, PH_ENEMY };
enum Command { CMD_FIRE, CMD_OVERWATCH, CMD_HEAL, CMD_ABILITY };
struct BaseHit { Rectangle r; int kind; int arg; };   // kind: 0 recruit(class), 1 upgrade(rosterIdx), 2 deploy

struct LogLine { std::string text; Color col; float age = 0.f; };

// objective kinds — the campaign mixes these up
enum ObjType { OBJ_ELIMINATE,    // destroy every hostile
               OBJ_ASSASSINATE,  // destroy the enemy command tank(s)
               OBJ_REACH,        // get any unit onto the objective hex (breakthrough)
               OBJ_CAPTURE,      // seize and hold the objective hex for N turns
               OBJ_SURVIVE };    // hold out until turn N (or wipe them out)
struct Mission {
    std::string name;
    std::string objective;
    std::string flavor;
    int type = OBJ_ELIMINATE;
    int arg  = 0;            // survive-until / hold-for turn count
    Pt  objTile{ -1, -1 };   // objective hex for reach / capture
    int wave = 0;            // enemies reinforcing per turn (survive missions)
};
const char* objProgress(const Mission& m);   // short HUD status string (defined in game.cpp)

// ---- global game state ----------------------------------------------------
struct Game {
    int    screen = SC_TITLE;
    int    phase  = PH_PLAYER;
    int    turn   = 1;
    int    mission = 0;                 // 0-based index
    int    winner = -1;
    int    difficulty = 0;              // 0 Recruit, 1 Veteran, 2 Elite (default easy)
    int    theme = TH_GREATWAR;         // visual aesthetic (ThemeId)
    int    req = 0;                     // requisition (currency) — persists across missions
    int    baseNextMission = 0;         // mission to deploy to from the base
    int    holdCount = 0;               // consecutive turns the objective hex has been held
    int    nextEnemyId = 1000;          // id source for wave reinforcements
    std::vector<BaseHit> baseHit;       // clickable regions on the base screen

    unsigned char terrain[GRID_H][GRID_W];
    bool   visible[GRID_H][GRID_W];
    bool   explored[GRID_H][GRID_W];
    bool   threat[GRID_H][GRID_W];      // tiles an enemy could move-and-shoot
    bool   showThreat = true;           // toggle the danger overlay

    std::vector<Unit> units;
    int    sel = -1;                    // selected unit index (player)
    int    hoverX = -1, hoverY = -1;

    // movement solve for the selected unit
    int    moveCost[GRID_H][GRID_W];    // -1 unreachable
    Pt     cameFrom[GRID_H][GRID_W];
    bool   attackable[GRID_H][GRID_W];  // enemy-occupied tiles this unit can hit

    // targeting mode
    bool   aiming = false;              // showing attack targets, awaiting pick
    std::vector<int> targets;          // unit indices currently targetable
    int    hoverTarget = -1;
    int    abilAim = ABIL_NONE;        // != ABIL_NONE: aiming a special ability

    // enemy turn pacing
    float  aiTimer = 0.f;
    int    aiCursor = 0;
    int    aiStage = 0;                 // 0 = pick/move, 1 = post-move shot
    bool   busy = false;                // an animation is playing; input locked

    // presentation
    float  bannerT = 0.f;               // phase banner slide timer
    std::string bannerText;
    float  shake = 0.f;
    float  hitstop = 0.f;
    float  time = 0.f;
    std::vector<LogLine> log;

    // combo system — chain kills for escalating damage & mayhem
    int    combo = 0;                   // current chain length
    int    comboBest = 0;               // best chain this mission
    float  comboT = 0.f;                // time left before the chain lapses
    float  flash = 0.f;                  // white screen flash (big explosions)

    // squad carry-over between missions (by class + xp/level + ability rank)
    struct Vet { int cls; int xp; int level; int abilRank = 1; };
    std::vector<Vet> roster;

    // ui hit-testing (filled by render.cpp each frame, read by main.cpp on click)
    std::vector<std::pair<Rectangle, int>> uiSquad;   // rect -> unit index
    Rectangle uiEnd{};                                // end-turn button
    struct UiCmd { Rectangle r; int id; bool on; };
    std::vector<UiCmd> uiCmds;                         // contextual command buttons

    // camera control
    Vector2 gCamTarget{ 0, 0 };                       // where the camera is easing toward
    float   camUserT = 0.f;                           // >0: player is driving the camera; suppress auto-focus
    Rectangle uiMinimap{};                            // minimap rect (click to recenter)

    // harness
    bool   shotMode = false;

    // helpers
    Unit*  unitAt(int x, int y);
    int    unitIdxAt(int x, int y);
    void   addLog(const std::string& s, Color col);
};

extern Game G;

// ---- game.cpp -------------------------------------------------------------
int   missionCount();
const Mission& missionDef(int i);
void  startCampaign();               // fresh roster + funds, go to base
void  beginMission(int i);           // build board + squad, enter brief
void  enterPlay();                   // brief -> play
// base / requisition economy
int   recruitCost(int cls);
int   upgradeCost(int level);
int   abilUpCost(int rank);
const char* abilNameRanked(int ability, int rank);   // ability's display name at a rank
void  baseRecruit(int cls);
void  baseUpgrade(int rosterIdx);
void  baseAbilityUpgrade(int rosterIdx);
void  baseDeploy();
void  solveMovement(int unitIdx);    // fill moveCost/cameFrom for a unit
std::vector<Pt> pathTo(int tx, int ty);
bool  hasLOS(int ax, int ay, int bx, int by);
void  computeVisibility();
void  computeThreat();
const char* difficultyName(int d);
void  computeTargets(int unitIdx);   // fill G.targets for a unit at its tile
bool  canAttack(int attacker, int target);
int   hitChance(int attacker, int target);
void  selectUnit(int idx);
void  clearSelection();
void  commitMove(int unitIdx, int tx, int ty);   // logic + spawn walk anim
void  doAttack(int attacker, int target);        // resolve one shot/heal
void  doOverwatch(int unitIdx);
void  endTurn();
void  updateGame(float dt);          // per-frame sim (animations, ai, fx)
void  onBoardClick(int tx, int ty, bool rightClick);
void  execCommand(int id);           // run a contextual command on the selected unit
void  doHeal(int medicIdx, int allyIdx);
void  execAbilityAt(int unitIdx, int tx, int ty);   // targeted ability resolution
bool  abilValidTarget(int unitIdx, int tx, int ty); // is (tx,ty) a legal ability target?
Unit* selUnit();

// ---- fx.* -----------------------------------------------------------------
void  fxInit();
void  fxClear();
void  fxUpdate(float dt);
void  fxDraw();
void  fxFloater(Vector2 p, const std::string& s, Color col, float rise = 34.f, float size = 22.f);
void  fxSpark(Vector2 p, Color col, int n = 14, float spd = 190.f);
void  fxTracer(Vector2 a, Vector2 b, Color col);
void  fxMuzzle(Vector2 p, Vector2 dir, Color col);
void  fxRing(Vector2 p, Color col, float r0, float r1, float life);
void  fxBigBoom(Vector2 p, float scale, Color core);   // big multi-ring explosion + flash + shake

// ---- render.cpp -----------------------------------------------------------
void  renderInit();
void  drawFrame();                   // draw everything for current screen
