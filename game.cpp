// ============================================================================
//  game.cpp — rules, pathfinding, line-of-sight/fog, combat, AI, missions
// ============================================================================
#include "game.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <queue>

Game G;

// ---- static data ----------------------------------------------------------
static const TerrainDef TERR[T_COUNT] = {
    //  name        cost cover pass  blocksSight
    {  "Plains",     1,   0,   true,  false },
    {  "Forest",     2,  25,   true,  true  },
    {  "Hills",      2,  15,   true,  false },
    {  "Water",     99,   0,   false, false },
    {  "Road",       1,   0,   true,  false },
    {  "Rubble",     2,  40,   true,  true  },
};
const TerrainDef& terr(int t) { return TERR[t]; }

// terrain elevation / "high ground". Hills are raised (level 1); everything else is level 0.
int elevationAt(int x, int y) { return (inBounds(x, y) && G.terrain[y][x] == T_HILL) ? 1 : 0; }

static const ClassDef CLS[U_CLASS_COUNT] = {
    // name           gy  hp   mv rng dmg aim crt vis arm  spl  art            heal   ability        cd  abilName          blurb
    { "Infantry",     'I', 110,  5,  5, 32, 72, 10,  7,  2,  0, ART_INFANTRY,  false, ABIL_GRENADE,  3, "Grenade",        "Rifle platoon. Boots in the trenches; holds ground and takes objectives. Lobs a grenade that ignores cover." },
    { "Cavalry",      'C',  72,  9,  4, 22, 82, 14, 11,  0,  0, ART_RECON,     false, ABIL_SPRINT,   3, "Charge",         "Mounted cavalry. Fast and far-seeing but exposed. Charge for a burst of extra movement." },
    { "Tank",         'T', 190,  5,  6, 48, 74,  8,  6, 11,  0, ART_TANK,      false, ABIL_APSHELL,  3, "AP Shell",       "A rhomboid landship. Slow, heavily armoured, crushes the wire. AP Shell is a guaranteed armour-piercing hit." },
    { "Artillery",    'H',  74,  3, 11, 42, 80,  6,  6,  1,  1, ART_ARTILLERY, false, ABIL_BARRAGE,  3, "Barrage",        "Field battery. Long-range indirect fire, the king of this war. Can't fire the turn it moves; Barrage saturates an area." },
    { "Pioneers",     '+',  96,  5,  3, 16, 72,  5,  7,  2,  0, ART_SUPPORT,   true,  ABIL_RALLY,    3, "Field Repair",   "Engineers and stretcher-bearers. Repair armour and patch infantry. Field Repair mends every nearby unit at once." },
    { "Walker",       'M', 210,  5,  7, 44, 74, 12,  8,  8,  0, ART_MECH,      false, ABIL_ROCKETS,  2, "Mortar Salvo",   "An experimental armoured walker. Tough and versatile, with a mortar salvo that shreds massed troops." },
    { "Command Tank", 'X', 340,  4,  7, 54, 76, 10,  7, 16,  1, ART_HEAVYTANK, false, ABIL_NONE,     0, "-",              "The enemy command landship. A rolling fortress with an area-effect gun." },
};
const ClassDef& cls(int c) { return CLS[c]; }

// ---- ability descriptors --------------------------------------------------
int  abilRange(int a) { switch (a) { case ABIL_GRENADE: return 4; case ABIL_APSHELL: return 6; case ABIL_BARRAGE: return 11; case ABIL_ROCKETS: return 7; case ABIL_RALLY: return 3; default: return 0; } }
int  abilAoE(int a)   { switch (a) { case ABIL_GRENADE: return 1; case ABIL_BARRAGE: return 2; case ABIL_ROCKETS: return 1; default: return 0; } }
bool abilNeedsLOS(int a) { return a == ABIL_GRENADE || a == ABIL_APSHELL || a == ABIL_ROCKETS; } // barrage is indirect
bool abilTargetsGround(int a) { return a == ABIL_GRENADE || a == ABIL_BARRAGE || a == ABIL_ROCKETS; }
bool abilIsSelf(int a) { return a == ABIL_SPRINT || a == ABIL_RALLY; }

// rank-scaled blast radius (rank 3 abilities get noticeably bigger)
int abilAoEOf(const Unit& u) {
    int ab = cls(u.cls).abil, r = u.abilRank;
    switch (ab) {
        case ABIL_GRENADE: return r >= 3 ? 2 : 1;
        case ABIL_ROCKETS: return r >= 2 ? 2 : 1;
        case ABIL_BARRAGE: return r >= 3 ? 3 : 2;
        case ABIL_APSHELL: return r >= 3 ? 1 : 0;   // HEAT/Devastator round gains splash at rank 3
        default: return 0;
    }
}
// ranked ability display names — the "more abilities" the upgrades unlock
const char* abilNameRanked(int ab, int r) {
    switch (ab) {
        case ABIL_GRENADE: return r >= 3 ? "Cluster Bombs"      : r >= 2 ? "Frag Cluster"   : "Grenade";
        case ABIL_SPRINT:  return r >= 3 ? "Devastating Charge" : r >= 2 ? "Lancer Charge"  : "Charge";
        case ABIL_APSHELL: return r >= 3 ? "Devastator Round"   : r >= 2 ? "HEAT Round"     : "AP Shell";
        case ABIL_BARRAGE: return r >= 3 ? "Firewall Barrage"   : r >= 2 ? "Heavy Barrage"  : "Barrage";
        case ABIL_RALLY:   return r >= 3 ? "Miracle Rally"      : r >= 2 ? "Field Hospital" : "Field Repair";
        case ABIL_ROCKETS: return r >= 3 ? "Firestorm"          : r >= 2 ? "Rocket Barrage" : "Mortar Salvo";
        default: return "-";
    }
}

// ---- Unit / Game small helpers -------------------------------------------
int Unit::coverAt() const { return terr(G.terrain[y][x]).cover; }
static int effAim(const Unit& u) { return cls(u.cls).aim + (u.level - 1) * 3; }
static int effDmg(const Unit& u) { return cls(u.cls).dmg + (u.level - 1) * 3; }
static int effMaxHp(int c, int lvl) { return cls(c).hp + (lvl - 1) * 8; }

Unit* Game::unitAt(int x, int y) { int i = unitIdxAt(x, y); return i < 0 ? nullptr : &units[i]; }
int   Game::unitIdxAt(int x, int y) { for (size_t i = 0; i < units.size(); i++) if (units[i].alive() && units[i].x == x && units[i].y == y) return (int)i; return -1; }
void  Game::addLog(const std::string& s, Color col) { log.push_back({ s, col, 0.f }); if (log.size() > 60) log.erase(log.begin()); }
Unit* selUnit() { return (G.sel >= 0 && G.sel < (int)G.units.size()) ? &G.units[G.sel] : nullptr; }

static float frand(float a, float b) { return a + (b - a) * (float)rand() / (float)RAND_MAX; }
static int   iroll(int n) { return rand() % n; }

// ============================================================================
//  Missions
// ============================================================================
static const Mission MISSIONS[] = {
    { "I · The Frontier, 1914", "Destroy all enemy forces in the sector.",
      "The war of movement. A forward screen has run into the enemy vanguard. Deploy your platoons, seize the high ground, and clear the sector before they entrench.",
      OBJ_ELIMINATE, 0, { -1, -1 }, 0 },
    { "II · Reconnaissance in Force", "Break through east and reach the ridge marker.",
      "Corps needs eyes on the far ridge. Don't stop to fight for every hedge - drive a fast column through the screen and get a unit onto the ridge.",
      OBJ_REACH, 0, { 28, 4 }, 0 },
    { "III · The Somme, 1916", "Force the river and destroy the enemy line.",
      "The enemy dug in across the river with guns in support. Only the old road bridges still stand. Force a crossing under fire and break their line.",
      OBJ_ELIMINATE, 0, { -1, -1 }, 0 },
    { "IV · Hold the Line", "Hold out for 8 turns against the assault.",
      "They are coming in force and fresh waves keep arriving. Dig in on the high ground, ration your abilities, and survive until relief comes up.",
      OBJ_SURVIVE, 8, { -1, -1 }, 1 },
    { "V · The Crossroads", "Seize the central crossroads and hold it 3 turns.",
      "Whoever holds the crossroads holds the sector. Fight your way to the centre, plant your flag, and hold the hex while the enemy tries to throw you off.",
      OBJ_CAPTURE, 3, { 15, 11 }, 0 },
    { "VI · Breakthrough", "Punch a unit through to the eastern road.",
      "The line is cracking. Concentrate, blow a gap, and drive a unit clear through to the road junction in the enemy rear.",
      OBJ_REACH, 0, { 28, 17 }, 0 },
    { "VII · The Counterattack", "Destroy the enemy armoured counterattack.",
      "Their tanks are massing for a counterblow. Break up the armour with your guns and walkers before it rolls over the infantry.",
      OBJ_ELIMINATE, 0, { -1, -1 }, 0 },
    { "VIII · The Kaiserschlacht", "Survive the great offensive - 10 turns.",
      "The spring offensive. The enemy throws everything forward in wave after wave. There is nowhere to run on this front - hold, and make them pay for every hex.",
      OBJ_SURVIVE, 10, { -1, -1 }, 2 },
    { "IX · The Hundred Days, 1918", "Destroy the enemy command landship.",
      "The final offensive. Their command landship rallies the last of the division in the ruins. Bring up the tanks and the artillery, kill the beast, and end the war.",
      OBJ_ASSASSINATE, 0, { -1, -1 }, 0 },
};
int missionCount() { return (int)(sizeof(MISSIONS) / sizeof(MISSIONS[0])); }
const Mission& missionDef(int i) { return MISSIONS[i < 0 ? 0 : (i >= missionCount() ? missionCount() - 1 : i)]; }
const char* difficultyName(int d) { return d == 0 ? "RECRUIT" : d == 2 ? "ELITE" : "VETERAN"; }

// short objective status for the HUD
const char* objProgress(const Mission& m) {
    static std::string s;
    int e = 0, boss = 0;
    for (auto& u : G.units) if (u.team == 1 && u.alive()) { e++; if (u.cls == U_WARLORD) boss++; }
    switch (m.type) {
        case OBJ_ELIMINATE:   s = "Hostiles remaining: " + std::to_string(e); break;
        case OBJ_ASSASSINATE: s = boss ? "Command landship: ACTIVE" : "Command landship: DESTROYED"; break;
        case OBJ_REACH:       s = "Reach the marked hex (see minimap)"; break;
        case OBJ_CAPTURE:     s = "Crossroads held: " + std::to_string(G.holdCount) + " / " + std::to_string(m.arg) + " turns"; break;
        case OBJ_SURVIVE:     s = "Hold out: turn " + std::to_string(G.turn) + " / " + std::to_string(m.arg); break;
        default:              s = ""; break;
    }
    return s.c_str();
}
static float enemyDmgMult() { return G.difficulty == 0 ? 0.55f : G.difficulty == 2 ? 1.15f : 0.8f; }

// ---- requisition economy --------------------------------------------------
int recruitCost(int c) {
    switch (c) { case U_INFANTRY: return 40; case U_RECON: return 55; case U_SUPPORT: return 60;
                 case U_ARTILLERY: return 90; case U_ARMOR: return 130; case U_MECH: return 150; default: return 999; }
}
int upgradeCost(int level) { return 40 + level * 30; }
int abilUpCost(int rank) { return 90 + (rank - 1) * 70; }   // rank 1->2: 90, 2->3: 160

// ---- map painting helpers -------------------------------------------------
static void fill(int t) { for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) G.terrain[y][x] = (unsigned char)t; }
static void rectT(int x0, int y0, int x1, int y1, int t) {
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) if (inBounds(x, y)) G.terrain[y][x] = (unsigned char)t;
}
static void blob(int cx, int cy, int r, int t, float dens) {
    for (int y = cy - r; y <= cy + r; y++) for (int x = cx - r; x <= cx + r; x++)
        if (inBounds(x, y) && hexDist(x, y, cx, cy) <= r && frand(0, 1) < dens) G.terrain[y][x] = (unsigned char)t;
}
// like blob, but only converts open plains (keeps roads/water/bridges/existing features intact)
// and stays out of the left staging columns — used to enrich a map with extra terrain.
static void scatterBlob(int cx, int cy, int r, int t, float dens) {
    for (int y = cy - r; y <= cy + r; y++) for (int x = cx - r; x <= cx + r; x++)
        if (inBounds(x, y) && x >= 4 && hexDist(x, y, cx, cy) <= r && frand(0, 1) < dens && G.terrain[y][x] == T_PLAINS)
            G.terrain[y][x] = (unsigned char)t;
}
static void scatterTerrain() {
    int nf = 7 + iroll(5);
    for (int i = 0; i < nf; i++) { int x = 5 + iroll(GRID_W - 7), y = 1 + iroll(GRID_H - 2); scatterBlob(x, y, 1 + iroll(2), T_FOREST, 0.62f); }
    for (int i = 0; i < 6; i++)  { int x = 6 + iroll(GRID_W - 9), y = 1 + iroll(GRID_H - 2); scatterBlob(x, y, 1, T_HILL, 1.0f); }
    for (int i = 0; i < 5; i++)  { int x = 7 + iroll(GRID_W - 11), y = 2 + iroll(GRID_H - 4); scatterBlob(x, y, 1 + iroll(2), T_RUBBLE, 0.5f); }
}

static Unit makeUnit(int id, int c, int team, int x, int y, int level) {
    Unit u; u.id = id; u.cls = c; u.team = team; u.x = x; u.y = y;
    u.level = level; u.maxHp = effMaxHp(c, level); u.hp = u.maxHp;
    u.facing = team == 0 ? 1 : -1; u.bob = frand(0, 6.28f); u.vpos = tileCenter(x, y);
    return u;
}

// Build the player squad for a mission from the carried roster + a free reinforcement.
static void buildSquad(int missionIdx) {
    std::vector<Game::Vet> squad = G.roster;                  // survivors + purchased units
    if (missionIdx >= 2) squad.push_back({ U_ARTILLERY, 0, 1 });  // attached support scales up as the war drags on
    if (missionIdx >= 4) squad.push_back({ U_ARMOR, 0, 1 });
    if (missionIdx >= 6) squad.push_back({ U_MECH, 0, 1 });
    if (missionIdx >= 8) squad.push_back({ U_ARMOR, 0, 2 });
    while ((int)squad.size() < 3) squad.push_back({ U_INFANTRY, 0, 1 });
    if (squad.size() > 8) squad.resize(8);                    // board can stage up to 8
    // staging area: the left three columns, spread over the rows
    int id = 100, si = 0;
    for (int col = 0; col < 3 && si < (int)squad.size(); col++)
        for (int row = 1; row < GRID_H - 1 && si < (int)squad.size(); row += 2) {
            if (!terr(G.terrain[row][col]).passable || G.unitAt(col, row)) continue;
            Unit u = makeUnit(id++, squad[si].cls, 0, col, row, std::max(1, squad[si].level));
            u.xp = squad[si].xp; u.abilRank = std::max(1, squad[si].abilRank); G.units.push_back(u); si++;
        }
    // any leftovers: drop them on the first free passable tile
    for (; si < (int)squad.size(); si++)
        for (int y = 0; y < GRID_H; y++) for (int x = 0; x < 5; x++)
            if (terr(G.terrain[y][x]).passable && !G.unitAt(x, y)) {
                Unit u = makeUnit(id++, squad[si].cls, 0, x, y, std::max(1, squad[si].level));
                u.xp = squad[si].xp; u.abilRank = std::max(1, squad[si].abilRank); G.units.push_back(u); y = GRID_H; break;
            }
}

static void addEnemy(int& id, int c, int x, int y, int level) {
    int lvl = level + (G.difficulty == 2 ? 1 : 0) + G.mission / 4;   // Elite + campaign ramp
    if (inBounds(x, y) && terr(G.terrain[y][x]).passable && !G.unitAt(x, y))
        G.units.push_back(makeUnit(id++, c, 1, x, y, lvl));
}

static void buildMap(int m) {
    fill(T_PLAINS);
    int eid = 1;
    switch (m) {
    case 0: {   // The Frontier — eliminate, open rolling ground
        blob(10, 6, 2, T_FOREST, 0.7f);  blob(18, 4, 2, T_FOREST, 0.65f);
        blob(22, 15, 2, T_FOREST, 0.6f); blob(14, 18, 2, T_FOREST, 0.6f);
        blob(7, 11, 1, T_HILL, 1.0f);    blob(20, 9, 1, T_HILL, 1.0f);
        blob(26, 6, 1, T_HILL, 1.0f);    blob(12, 3, 1, T_HILL, 1.0f);
        rectT(15, 11, 17, 13, T_WATER);  G.terrain[12][16] = T_ROAD;
        for (int i = 0; i < 10; i++) { int x = 8 + iroll(20), y = iroll(GRID_H); G.terrain[y][x] = T_RUBBLE; }
        addEnemy(eid, U_INFANTRY, 16, 3, 1);  addEnemy(eid, U_INFANTRY, 20, 10, 1);
        addEnemy(eid, U_RECON, 18, 16, 1);    addEnemy(eid, U_INFANTRY, 24, 14, 1);
        addEnemy(eid, U_RECON, 22, 6, 1);     addEnemy(eid, U_INFANTRY, 26, 9, 1);
        addEnemy(eid, U_INFANTRY, 13, 19, 1);
        break; }
    case 1: {   // Reconnaissance — reach the ridge {28,4}, a screen with gaps
        blob(9, 7, 2, T_FOREST, 0.6f);   blob(16, 12, 2, T_FOREST, 0.6f); blob(21, 3, 1, T_FOREST, 0.7f);
        blob(12, 4, 1, T_HILL, 1.0f);    blob(24, 6, 1, T_HILL, 1.0f);    blob(20, 15, 1, T_HILL, 1.0f);
        rectT(13, 8, 14, 16, T_WATER);   G.terrain[12][13] = T_ROAD; G.terrain[12][14] = T_ROAD;   // river + ford
        G.terrain[4][28] = T_HILL;
        addEnemy(eid, U_INFANTRY, 17, 5, 1);  addEnemy(eid, U_RECON, 19, 9, 1);
        addEnemy(eid, U_INFANTRY, 22, 7, 1);  addEnemy(eid, U_INFANTRY, 20, 13, 1);
        addEnemy(eid, U_RECON, 25, 3, 1);
        break; }
    case 2: {   // The Somme — eliminate across a broad river with two bridges
        rectT(14, 0, 15, GRID_H - 1, T_WATER);
        for (int r = 0; r < 2; r++) { int ry = r ? 15 : 5;
            G.terrain[ry][13] = T_ROAD; G.terrain[ry][14] = T_ROAD; G.terrain[ry][15] = T_ROAD; G.terrain[ry][16] = T_ROAD; }
        blob(6, 5, 2, T_FOREST, 0.55f);  blob(6, 15, 2, T_FOREST, 0.55f);
        blob(22, 8, 2, T_FOREST, 0.6f);  blob(24, 17, 2, T_FOREST, 0.55f);
        blob(24, 4, 1, T_HILL, 1.0f);    blob(9, 10, 1, T_HILL, 1.0f);  blob(27, 12, 1, T_HILL, 1.0f);
        rectT(20, 6, 21, 7, T_RUBBLE);   rectT(22, 14, 23, 15, T_RUBBLE);
        addEnemy(eid, U_ARTILLERY, 25, 4, 1);  addEnemy(eid, U_INFANTRY, 19, 5, 1);
        addEnemy(eid, U_INFANTRY, 20, 11, 1);  addEnemy(eid, U_RECON, 22, 16, 1);
        addEnemy(eid, U_ARMOR, 24, 9, 1);      addEnemy(eid, U_INFANTRY, 27, 13, 1);
        addEnemy(eid, U_ARTILLERY, 26, 18, 1);
        break; }
    case 3: {   // Hold the Line — survive 8, defensive hills, waves from the east
        blob(6, 7, 1, T_HILL, 1.0f);  blob(7, 14, 1, T_HILL, 1.0f);  blob(5, 11, 1, T_HILL, 1.0f);
        blob(12, 5, 2, T_FOREST, 0.5f); blob(12, 16, 2, T_FOREST, 0.5f); blob(18, 10, 2, T_RUBBLE, 0.4f);
        rectT(9, 9, 9, 13, T_RUBBLE);
        addEnemy(eid, U_INFANTRY, 18, 5, 1);  addEnemy(eid, U_INFANTRY, 18, 16, 1);
        addEnemy(eid, U_RECON, 20, 10, 1);    addEnemy(eid, U_ARMOR, 22, 8, 1);
        addEnemy(eid, U_INFANTRY, 22, 13, 1);
        break; }
    case 4: {   // The Crossroads — capture and hold {15,11}
        rectT(0, 11, GRID_W - 1, 11, T_ROAD);  rectT(15, 0, 15, GRID_H - 1, T_ROAD);
        blob(15, 11, 2, T_RUBBLE, 0.35f);      G.terrain[11][15] = T_ROAD;
        blob(9, 6, 1, T_FOREST, 0.7f);  blob(21, 6, 1, T_FOREST, 0.7f);
        blob(9, 16, 1, T_FOREST, 0.7f); blob(21, 16, 1, T_FOREST, 0.7f);
        blob(18, 8, 1, T_HILL, 1.0f);   blob(12, 14, 1, T_HILL, 1.0f);
        addEnemy(eid, U_INFANTRY, 19, 9, 1);  addEnemy(eid, U_INFANTRY, 19, 13, 1);
        addEnemy(eid, U_RECON, 17, 11, 1);    addEnemy(eid, U_ARMOR, 23, 11, 1);
        addEnemy(eid, U_ARTILLERY, 25, 7, 1); addEnemy(eid, U_INFANTRY, 22, 15, 1);
        break; }
    case 5: {   // Breakthrough — reach the road junction {28,17}, breach a trench line
        rectT(18, 0, 19, GRID_H - 1, T_RUBBLE);
        for (int y = 0; y < GRID_H; y += 3) G.terrain[y][18] = T_FOREST;
        blob(10, 10, 2, T_FOREST, 0.5f);  blob(24, 17, 1, T_ROAD, 1.0f);  G.terrain[17][28] = T_ROAD;
        blob(23, 5, 1, T_HILL, 1.0f);     blob(26, 12, 1, T_HILL, 1.0f);
        addEnemy(eid, U_INFANTRY, 18, 4, 1);  addEnemy(eid, U_INFANTRY, 18, 10, 1);
        addEnemy(eid, U_INFANTRY, 19, 16, 1); addEnemy(eid, U_ARMOR, 21, 17, 1);
        addEnemy(eid, U_ARTILLERY, 24, 6, 1); addEnemy(eid, U_RECON, 25, 17, 1);
        break; }
    case 6: {   // The Counterattack — eliminate an armoured thrust
        blob(11, 6, 2, T_FOREST, 0.55f);  blob(13, 15, 2, T_FOREST, 0.55f);  blob(20, 10, 2, T_RUBBLE, 0.4f);
        blob(8, 11, 1, T_HILL, 1.0f);     blob(24, 7, 1, T_HILL, 1.0f);      blob(24, 15, 1, T_HILL, 1.0f);
        addEnemy(eid, U_ARMOR, 20, 6, 1);     addEnemy(eid, U_ARMOR, 22, 14, 1);
        addEnemy(eid, U_ARMOR, 25, 10, 1);    addEnemy(eid, U_ARTILLERY, 27, 5, 1);
        addEnemy(eid, U_INFANTRY, 18, 11, 1); addEnemy(eid, U_RECON, 19, 17, 1);
        addEnemy(eid, U_INFANTRY, 24, 18, 1);
        break; }
    case 7: {   // The Kaiserschlacht — survive 10, heavy waves
        blob(6, 6, 1, T_HILL, 1.0f);  blob(6, 15, 1, T_HILL, 1.0f);  blob(9, 11, 1, T_HILL, 1.0f);
        blob(13, 4, 2, T_FOREST, 0.5f); blob(13, 18, 2, T_FOREST, 0.5f);  rectT(11, 9, 11, 13, T_RUBBLE);
        addEnemy(eid, U_INFANTRY, 18, 5, 1);  addEnemy(eid, U_INFANTRY, 18, 17, 1);
        addEnemy(eid, U_ARMOR, 21, 11, 1);    addEnemy(eid, U_RECON, 20, 8, 1);
        addEnemy(eid, U_RECON, 20, 14, 1);    addEnemy(eid, U_ARTILLERY, 25, 11, 1);
        break; }
    default: {  // The Hundred Days — assassinate the command landship in the ruins
        for (int i = 0; i < 70; i++) { int x = iroll(GRID_W), y = iroll(GRID_H); if (x > 5) G.terrain[y][x] = T_RUBBLE; }
        blob(12, 3, 1, T_FOREST, 0.7f);  blob(9, 14, 2, T_FOREST, 0.5f);
        blob(20, 6, 1, T_HILL, 1.0f);    blob(23, 16, 1, T_HILL, 1.0f);  blob(16, 11, 1, T_HILL, 1.0f);
        rectT(6, 9, 6, 12, T_WATER);
        addEnemy(eid, U_WARLORD, 26, 11, 1);
        addEnemy(eid, U_ARMOR, 24, 5, 1);      addEnemy(eid, U_ARTILLERY, 27, 16, 1);
        addEnemy(eid, U_INFANTRY, 18, 3, 1);   addEnemy(eid, U_RECON, 17, 12, 1);
        addEnemy(eid, U_ARMOR, 22, 18, 1);     addEnemy(eid, U_INFANTRY, 21, 8, 1);
        addEnemy(eid, U_INFANTRY, 25, 14, 1);
        break; }
    }
    scatterTerrain();      // enrich every map with extra forests, hills and rubble
}

void beginMission(int i) {
    G.mission = i;
    G.units.clear(); G.sel = -1; G.aiming = false; G.phase = PH_PLAYER; G.turn = 1;
    G.winner = -1; G.busy = false; G.shake = 0; G.hitstop = 0; G.log.clear();
    for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) { G.visible[y][x] = false; G.explored[y][x] = false; }
    fxClear();
    G.combo = 0; G.comboBest = 0; G.comboT = 0; G.flash = 0; G.camUserT = 0;
    G.holdCount = 0; G.nextEnemyId = 1000;
    buildMap(i);
    buildSquad(i);
    computeVisibility();
    centerCameraOnSquad(true);
    G.bannerText = "PLAYER PHASE";
    G.bannerT = 1.6f;
    G.screen = SC_BRIEF;
    G.addLog("Mission " + std::to_string(i + 1) + " - " + missionDef(i).name, C_INK);
}

void startCampaign() {
    G.roster = { {U_INFANTRY,0,1},{U_INFANTRY,0,1},{U_RECON,0,1},{U_SUPPORT,0,1} };
    G.req = 150; G.baseNextMission = 0; G.mission = 0;
    G.screen = SC_BASE;
}

// ---- base actions ---------------------------------------------------------
void baseRecruit(int c) {
    int cost = recruitCost(c);
    if (G.req < cost || (int)G.roster.size() >= 8) return;
    G.req -= cost; G.roster.push_back({ c, 0, 1 }); sfx(SFX_UI);
}
void baseUpgrade(int idx) {
    if (idx < 0 || idx >= (int)G.roster.size()) return;
    int cost = upgradeCost(G.roster[idx].level);
    if (G.req < cost || G.roster[idx].level >= 5) return;
    G.req -= cost; G.roster[idx].level++; sfx(SFX_LEVEL);
}
void baseAbilityUpgrade(int idx) {
    if (idx < 0 || idx >= (int)G.roster.size()) return;
    if (cls(G.roster[idx].cls).abil == ABIL_NONE) return;
    int cost = abilUpCost(G.roster[idx].abilRank);
    if (G.req < cost || G.roster[idx].abilRank >= 3) return;
    G.req -= cost; G.roster[idx].abilRank++; sfx(SFX_LEVEL);
}
void baseDeploy() { beginMission(G.baseNextMission); }

void enterPlay() { G.screen = SC_PLAY; }

// ---- hex helpers: cube round + offset conversions -------------------------
static void cubeRound(float fq, float fr, float fs, int& oq, int& or_) {
    float rq = std::round(fq), rr = std::round(fr), rs = std::round(fs);
    float dq = std::fabs(rq - fq), dr = std::fabs(rr - fr), ds = std::fabs(rs - fs);
    if (dq > dr && dq > ds) rq = -rr - rs;
    else if (dr > ds)       rr = -rq - rs;
    // axial (rq, rr) -> odd-r offset
    oq = (int)rq + ((int)rr - ((int)rr & 1)) / 2;
    or_ = (int)rr;
}

// screen pixel -> hex tile (odd-r, pointy-top, isometric-squashed); undoes the camera
Pt pixelToHex(float px, float py) {
    px -= gCam.x; py -= gCam.y;                                       // screen -> world
    float x = px - ORIGIN_X - HEX_W * 0.5f;
    float y = (py - ORIGIN_Y - HEX_SIZE * ISO_SQUASH) / ISO_SQUASH;   // un-squash
    float q = (0.5773503f * x - 0.3333333f * y) / HEX_SIZE;          // sqrt(3)/3, 1/3
    float r = (0.6666667f * y) / HEX_SIZE;
    int col, row; cubeRound(q, r, -q - r, col, row);
    return { col, row };
}

// ============================================================================
//  Camera — the board is larger than the viewport, so it scrolls
// ============================================================================
static float clampf(float v, float lo, float hi) { if (lo > hi) return (lo + hi) * 0.5f; return v < lo ? lo : (v > hi ? hi : v); }

void clampCamera() {
    const float pad = 46.f;
    float minWX = ORIGIN_X, maxWX = ORIGIN_X + BOARD_W;
    float minWY = ORIGIN_Y - 26.f, maxWY = ORIGIN_Y + BOARD_H;
    float loX = VIEW_X1 - maxWX - pad, hiX = VIEW_X0 + pad - minWX;
    float loY = VIEW_Y1 - maxWY - pad, hiY = VIEW_Y0 + pad - minWY;
    G.gCamTarget.x = clampf(G.gCamTarget.x, loX, hiX);
    G.gCamTarget.y = clampf(G.gCamTarget.y, loY, hiY);
}

bool onScreenWorld(float wx, float wy, float margin) {
    float sx = wx + gCam.x, sy = wy + gCam.y;
    return sx > VIEW_X0 + margin && sx < VIEW_X1 - margin && sy > VIEW_Y0 + margin && sy < VIEW_Y1 - margin;
}

void focusCameraWorld(float wx, float wy, bool instant) {
    G.gCamTarget = { PANEL_X * 0.5f - wx, (VIEW_Y0 + VIEW_Y1) * 0.5f - wy };
    clampCamera();
    if (instant) gCam = G.gCamTarget;
}

void centerCameraOnSquad(bool instant) {
    float sx = 0, sy = 0; int n = 0;
    for (auto& u : G.units) if (u.team == 0 && u.alive()) { Vector2 w = tileWorld(u.x, u.y); sx += w.x; sy += w.y; n++; }
    if (n == 0) { Vector2 w = tileWorld(GRID_W / 2, GRID_H / 2); sx = w.x; sy = w.y; n = 1; }
    focusCameraWorld(sx / n, sy / n, instant);
}

// ============================================================================
//  Line of sight — sample the hex line; blockers stop it, endpoints exempt
// ============================================================================
bool hasLOS(int ax, int ay, int bx, int by) {
    int N = hexDist(ax, ay, bx, by);
    if (N <= 1) return true;
    float aq = ax - ((ay - (ay & 1)) / 2), ar = ay, as = -aq - ar;
    float bq = bx - ((by - (by & 1)) / 2), br = by, bs = -bq - br;
    for (int i = 1; i < N; i++) {
        float t = (float)i / N;
        int col, row; cubeRound(aq + (bq - aq) * t, ar + (br - ar) * t, as + (bs - as) * t, col, row);
        if (inBounds(col, row) && terr(G.terrain[row][col]).blocksSight) return false;
    }
    return true;
}

// ============================================================================
//  Visibility / fog of war (player squad only)
// ============================================================================
// Fog of war has been removed: the whole battlefield is always in view. Kept as a
// single call-site so the rest of the code (which still consults visible/explored)
// keeps working unchanged.
void computeVisibility() {
    for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) { G.visible[y][x] = true; G.explored[y][x] = true; }
}

// ============================================================================
//  Movement solve (Dijkstra over terrain cost; units block)
// ============================================================================
static void dijkstra(int unitIdx, int cost[GRID_H][GRID_W], Pt from[GRID_H][GRID_W]) {
    for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) { cost[y][x] = -1; from[y][x] = { -1, -1 }; }
    const Unit& u = G.units[unitIdx];
    int budget = cls(u.cls).move + u.moveBonus;
    typedef std::pair<int, Pt> QE;
    auto cmp = [](const QE& a, const QE& b) { return a.first > b.first; };
    std::priority_queue<QE, std::vector<QE>, decltype(cmp)> pq(cmp);
    cost[u.y][u.x] = 0; pq.push({ 0, { u.x, u.y } });
    while (!pq.empty()) {
        auto [c, p] = pq.top(); pq.pop();
        if (c > cost[p.y][p.x]) continue;
        for (int d = 0; d < 6; d++) {
            int nx, ny; hexNeighbor(p.x, p.y, d, nx, ny);
            if (!inBounds(nx, ny)) continue;
            const TerrainDef& td = terr(G.terrain[ny][nx]);
            if (!td.passable) continue;
            int occ = G.unitIdxAt(nx, ny);
            if (occ >= 0 && occ != unitIdx) continue;             // other units block
            int nc = c + td.moveCost;
            if (nc > budget) continue;
            if (cost[ny][nx] < 0 || nc < cost[ny][nx]) { cost[ny][nx] = nc; from[ny][nx] = p; pq.push({ nc, { nx, ny } }); }
        }
    }
}

void solveMovement(int unitIdx) { dijkstra(unitIdx, G.moveCost, G.cameFrom); }

std::vector<Pt> pathTo(int tx, int ty) {
    std::vector<Pt> path;
    if (!inBounds(tx, ty) || G.moveCost[ty][tx] < 0) return path;
    Pt cur{ tx, ty };
    while (cur.x >= 0) { path.push_back(cur); Pt pv = G.cameFrom[cur.y][cur.x]; if (pv.x < 0) break; cur = pv; }
    std::reverse(path.begin(), path.end());
    return path;
}

// Tiles any living enemy could move to and shoot from — the "danger zone".
void computeThreat() {
    for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) G.threat[y][x] = false;
    for (size_t i = 0; i < G.units.size(); i++) {
        const Unit& e = G.units[i];
        if (e.team != 1 || !e.alive() || e.stun > 0) continue;    // stunned enemies pose no threat next turn
        int cost[GRID_H][GRID_W]; Pt from[GRID_H][GRID_W]; dijkstra((int)i, cost, from);
        for (int ry = 0; ry < GRID_H; ry++) for (int rx = 0; rx < GRID_W; rx++) {
            if (cost[ry][rx] < 0) continue;                       // not reachable by this enemy
            int rng = cls(e.cls).range + elevationAt(rx, ry);
            // only scan tiles within firing range of this stance (bounding box), not the whole map
            for (int py = ry - rng; py <= ry + rng; py++) for (int px = rx - rng; px <= rx + rng; px++) {
                if (!inBounds(px, py) || G.threat[py][px]) continue;
                if (hexDist(rx, ry, px, py) > rng) continue;
                if (hasLOS(rx, ry, px, py)) G.threat[py][px] = true;
            }
        }
    }
}

// ============================================================================
//  Combat maths
// ============================================================================
static int shotChanceFrom(int attIdx, int fx, int fy, int tgtIdx) {
    const Unit& a = G.units[attIdx]; const Unit& t = G.units[tgtIdx];
    int dist = hexDist(fx, fy, t.x, t.y);
    if (dist < 1) return 0;
    int elevA = elevationAt(fx, fy), elevT = elevationAt(t.x, t.y);
    int range = cls(a.cls).range + elevA;             // high ground shoots farther
    if (dist > range) return 0;
    if (!hasLOS(fx, fy, t.x, t.y)) return 0;
    int aim = effAim(a);
    int perTile = (cls(a.cls).range >= 8) ? 1 : 3;   // long-range guns barely fall off
    aim -= perTile * (dist - 1);
    if (dist == 1) aim += 8;
    aim += elevA * 4;                                 // vantage: steadier aim from high ground
    aim += (elevA - elevT) * 8;                       // firing downhill helps; firing uphill hurts
    aim -= t.coverAt();
    if (aim < 5) aim = 5; if (aim > 95) aim = 95;
    return aim;
}
int  hitChance(int attacker, int target) { const Unit& a = G.units[attacker]; return shotChanceFrom(attacker, a.x, a.y, target); }

bool canAttack(int attacker, int target) {
    if (attacker < 0 || target < 0) return false;
    const Unit& a = G.units[attacker]; const Unit& t = G.units[target];
    if (!a.alive() || !t.alive() || a.team == t.team) return false;
    if (a.cls == U_ARTILLERY && a.hasMoved) return false;          // artillery can't fire the turn it moves
    if (a.team == 0 && !G.visible[t.y][t.x]) return false;         // player can't shoot what it can't see
    return shotChanceFrom(attacker, a.x, a.y, target) > 0;
}

void computeTargets(int unitIdx) {
    G.targets.clear();
    for (size_t i = 0; i < G.units.size(); i++) if (canAttack(unitIdx, (int)i)) G.targets.push_back((int)i);
    for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) G.attackable[y][x] = false;
    for (int ti : G.targets) G.attackable[G.units[ti].y][G.units[ti].x] = true;
}

// ============================================================================
//  Selection
// ============================================================================
void clearSelection() { G.sel = -1; G.aiming = false; G.abilAim = ABIL_NONE; G.targets.clear();
    for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) { G.moveCost[y][x] = -1; G.attackable[y][x] = false; } }

void selectUnit(int idx) {
    if (idx < 0 || idx >= (int)G.units.size()) { clearSelection(); return; }
    const Unit& u = G.units[idx];
    if (u.team != 0 || !u.alive()) return;
    if (idx != G.sel) sfx(SFX_SELECT);
    G.sel = idx; G.aiming = false;
    solveMovement(idx);
    computeTargets(idx);
    computeThreat();
    Vector2 w = tileWorld(u.x, u.y);
    if (!onScreenWorld(w.x, w.y, 70)) focusCameraWorld(w.x, w.y, false);   // bring an off-screen unit into view
}

// ============================================================================
//  Resolving actions
// ============================================================================
static void awardXP(int attackerIdx, int amount) {
    if (attackerIdx < 0) return;
    Unit& a = G.units[attackerIdx];
    a.xp += amount;
    while (a.xp >= 100) {
        a.xp -= 100; a.level++;
        int nm = effMaxHp(a.cls, a.level); a.hp += (nm - a.maxHp); a.maxHp = nm;
        fxFloater(a.vpos, "PROMOTED", C_SELECT, 42, 20);
        fxRing(a.vpos, C_SELECT, 8, 40, 0.6f); sfx(SFX_LEVEL);
        G.addLog(cls(a.cls).name + std::string(" promoted to Lv.") + std::to_string(a.level), C_SELECT);
    }
}

// vehicles cook off when destroyed, chaining into their neighbours
static bool isExplosive(int c) { return c == U_ARMOR || c == U_WARLORD || c == U_MECH || c == U_ARTILLERY; }

// current player damage multiplier from the combo chain (up to +60%)
static float comboMult() { return 1.f + 0.05f * std::min(G.combo, 12); }

// register a player kill toward the combo chain
static void bumpCombo(Vector2 at) {
    G.combo++; if (G.combo > G.comboBest) G.comboBest = G.combo;
    G.comboT = 4.5f;
    if (G.combo >= 2) {
        int bonus = 2 * G.combo;                       // escalating requisition reward
        G.req += bonus;
        float sz = std::min(40.f, 20.f + G.combo * 2.f);
        fxFloater({ at.x, at.y - 20 }, "COMBO x" + std::to_string(G.combo), C_SELECT, 46, sz);
        fxRing(at, C_SELECT, 8, 40 + G.combo * 3.f, 0.5f);
        sfx(SFX_COMBO);
        G.shake = std::max(G.shake, 6.0f + G.combo);
    }
}

static void applyDamage(int attackerIdx, int ti, int dmg, bool crit, bool ignoreArmor);
static void explodeUnit(int attackerIdx, int cx, int cy, int deadTeam, int deadCls);

// apply one damage instance to a unit at index ti (used by direct + splash + chain hits)
static void applyDamage(int attackerIdx, int ti, int dmg, bool crit, bool ignoreArmor = false) {
    Unit& t = G.units[ti];
    if (!t.alive()) return;
    if (!ignoreArmor) dmg -= cls(t.cls).armor;
    if (dmg < 2) dmg = 2;
    if (t.shield > 0) {                                // Rally shield soaks the blow first
        int soak = std::min(t.shield, dmg); t.shield -= soak; dmg -= soak;
        fxFloater({ t.vpos.x, t.vpos.y - 6 }, "-" + std::to_string(soak), C(140, 200, 255), 30, 18);
        if (dmg <= 0) { t.hitFlash = 0.35f; return; }
    }
    t.hp -= dmg; t.hitFlash = 0.5f;
    Vector2 tc = t.vpos;
    int creditTeam = 1 - t.team;                       // whoever destroys it (you only ever hit foes)
    fxSpark(tc, crit ? C_SELECT : C(255, 220, 180), crit ? 24 : 14, crit ? 270 : 190);
    fxFloater(tc, (crit ? "CRIT " : "-") + std::to_string(dmg), crit ? C_SELECT : C(255, 236, 210), 36, crit ? 30.f : 22.f);
    if (t.hp <= 0) {
        t.hp = 0;
        int dc = t.cls, dt = t.team, dx = t.x, dy = t.y;
        fxSpark(tc, C(255, 180, 140), 34, 320); fxRing(tc, creditTeam == 0 ? C_PLAYER : C_ENEMY, 8, 50, 0.55f);
        fxFloater({ tc.x, tc.y - 16 }, "DESTROYED", C(255, 120, 110), 30, 22);
        G.shake = std::max(G.shake, 10.0f);
        G.addLog(std::string(creditTeam == 0 ? "You destroyed " : "Lost ") + cls(dc).name, creditTeam == 0 ? C_PLAYER : C_ENEMY);
        if (creditTeam == 0) {
            awardXP(attackerIdx, 40 + cls(dc).armor * 3 + (dc == U_WARLORD ? 140 : 20));
            G.req += 14 + cls(dc).armor + (dc == U_WARLORD ? 80 : 6);
            bumpCombo(tc);
        }
        if (isExplosive(dc)) explodeUnit(attackerIdx, dx, dy, dt, dc);   // cook-off chain reaction
    }
}

// a destroyed vehicle detonates, damaging everything of its own team around it (ammo cook-off).
// Kills are still credited to whoever set off the chain, so player blasts snowball into combos.
static void explodeUnit(int attackerIdx, int cx, int cy, int deadTeam, int deadCls) {
    Vector2 c = tileWorld(cx, cy); c.x += gCam.x; c.y += gCam.y;
    fxBigBoom(c, deadCls == U_WARLORD ? 1.5f : 1.15f, C(255, 180, 90));
    sfx(SFX_BIGBOOM);
    float m = (deadTeam == 0) ? enemyDmgMult() : 1.f;                    // soften cook-offs that hit the player
    int base = 20 + cls(deadCls).armor + (deadCls == U_WARLORD ? 20 : 0);
    for (size_t i = 0; i < G.units.size(); i++) {
        Unit& o = G.units[i];
        if (!o.alive() || o.team != deadTeam) continue;                 // hits its own nearby ranks
        if (o.x == cx && o.y == cy) continue;
        if (hexDist(o.x, o.y, cx, cy) <= 1) applyDamage(attackerIdx, (int)i, (int)std::round(base * m), false, false);
    }
}

void doAttack(int attacker, int target) {
    Unit& a = G.units[attacker]; Unit& t = G.units[target];
    bool reaction = (a.team != G.phase);          // firing team differs from active phase => reaction
    bool heavy = (cls(a.cls).splash > 0 || a.cls == U_ARMOR || a.cls == U_WARLORD);
    int chance = shotChanceFrom(attacker, a.x, a.y, target) - (reaction ? 15 : 0);
    if (chance < 5) chance = 5;
    a.facing = (t.x >= a.x) ? 1 : -1;
    Vector2 ac = a.vpos, tc = t.vpos;
    Vector2 dir = Vector2Subtract(tc, ac);
    Vector2 nd = Vector2Normalize(dir);
    a.lunge = 0.18f; a.lungeDX = nd.x; a.lungeDY = nd.y;   // recoil/lunge toward target
    fxMuzzle(ac, dir, reaction ? C_OVERWATCH : (a.team == 0 ? C_PLAYER : C_ENEMY));
    fxTracer(ac, tc, reaction ? C_OVERWATCH : (a.team == 0 ? C(210, 230, 255) : C(255, 200, 170)));
    sfx(heavy ? SFX_CANNON : SFX_SHOT);
    G.shake = std::max(G.shake, heavy ? 6.0f : 3.5f);

    bool hit = iroll(100) < chance;
    if (hit) {
        int dmg = (int)std::round(effDmg(a) * frand(0.85f, 1.15f));
        int critChance = cls(a.cls).crit;
        if (a.charged) {                                               // Cavalry charge lands with force
            dmg = (int)std::round(dmg * 1.5f); critChance += 35; a.charged = false;
            fxRing(tc, C(120, 220, 235), 8, 48, 0.4f);
            fxFloater({ tc.x, tc.y - 24 }, "CHARGE!", C(150, 225, 240), 34, 22);
        }
        bool crit = iroll(100) < critChance;
        if (crit) dmg = (int)std::round(dmg * 1.7f);
        int elevA = elevationAt(a.x, a.y), elevT = elevationAt(t.x, t.y);
        if (elevA > elevT) {                                           // shooting down from high ground hits harder
            dmg = (int)std::round(dmg * (1.f + 0.25f * (elevA - elevT)));
            fxFloater({ ac.x, ac.y - 24 }, "HIGH GROUND", C_SELECT, 30, 15);
        }
        if (a.team == 0) dmg = (int)std::round(dmg * comboMult());     // combo chain scaling
        if (a.team == 1) dmg = (int)std::round(dmg * enemyDmgMult());  // difficulty scaling
        sfx(SFX_HIT);
        G.shake = std::max(G.shake, crit ? 11.0f : 6.0f);
        G.hitstop = std::max(G.hitstop, crit ? 0.10f : 0.05f);
        applyDamage(attacker, target, dmg, crit);

        // area-effect splash (artillery / heavy tanks)
        int spl = cls(a.cls).splash;
        if (spl > 0) {
            fxRing(tc, C(255, 170, 90), 6, (spl + 1) * TILE * 0.55f, 0.55f);
            fxSpark(tc, C(255, 160, 90), 40, 360);
            sfx(SFX_EXPLODE);
            G.shake = std::max(G.shake, 16.0f);
            G.hitstop = std::max(G.hitstop, 0.10f);
            for (size_t i = 0; i < G.units.size(); i++) {
                if ((int)i == target) continue;
                Unit& o = G.units[i];
                if (!o.alive() || o.team == a.team) continue;
                if (hexDist(o.x, o.y, t.x, t.y) <= spl) applyDamage(attacker, (int)i, (int)std::round(dmg * 0.55f), false);
            }
        }
    } else {
        fxFloater(tc, "MISS", C_INK_DIM, 30, 20);
        sfx(SFX_MISS);
    }
    if (!reaction) { a.hasActed = true; a.hasMoved = true; a.overwatch = false; }
    computeVisibility();
}

void doHeal(int medicIdx, int allyIdx) {
    Unit& m = G.units[medicIdx]; Unit& t = G.units[allyIdx];
    int amt = 34 + (m.level - 1) * 4;
    int before = t.hp; t.hp = std::min(t.maxHp, t.hp + amt); int gained = t.hp - before;
    fxFloater(t.vpos, "+" + std::to_string(gained), C_HEAL, 34, 24);
    fxRing(t.vpos, C_HEAL, 6, 40, 0.5f); sfx(SFX_HEAL);
    G.addLog("Pioneers repaired " + std::string(cls(t.cls).name) + " (+" + std::to_string(gained) + ")", C_HEAL);
    m.hasActed = true; m.hasMoved = true; m.overwatch = false;
}

void doOverwatch(int unitIdx) {
    Unit& u = G.units[unitIdx];
    u.overwatch = true; u.hasActed = true; u.hasMoved = true;
    fxRing(u.vpos, C_OVERWATCH, 6, 30, 0.4f); sfx(SFX_OVERWATCH);
    G.addLog(std::string(cls(u.cls).name) + " is on overwatch", C_OVERWATCH);
}

// ---- special abilities ----------------------------------------------------
bool abilValidTarget(int unitIdx, int tx, int ty) {
    if (unitIdx < 0 || !inBounds(tx, ty)) return false;
    const Unit& u = G.units[unitIdx];
    int ab = cls(u.cls).abil;
    if (ab == ABIL_NONE || abilIsSelf(ab)) return false;
    int dist = hexDist(u.x, u.y, tx, ty);
    if (dist < 1 || dist > abilRange(ab)) return false;
    if (abilNeedsLOS(ab) && !hasLOS(u.x, u.y, tx, ty)) return false;
    if (abilTargetsGround(ab)) return G.explored[ty][tx];       // must have seen the ground
    int ti = G.unitIdxAt(tx, ty);                               // enemy-targeted (AP shell)
    return ti >= 0 && G.units[ti].team != u.team && G.visible[ty][tx];
}

void execAbilityAt(int unitIdx, int tx, int ty) {
    if (!abilValidTarget(unitIdx, tx, ty)) return;
    Unit& u = G.units[unitIdx];
    int ab = cls(u.cls).abil, r = u.abilRank;
    Vector2 uc = u.vpos, tc = tileCenter(tx, ty);
    u.facing = (tx >= u.x) ? 1 : -1;
    int aoe = abilAoEOf(u);
    const char* nm = abilNameRanked(ab, r);

    // one explosion centred on a tile: hurts enemies in radius, sets fire / stuns survivors
    auto blast = [&](int bx, int by, int rad, int dmg, int burnT, int stunT, Color ring, float boom) {
        Vector2 bc = tileCenter(bx, by);
        if (boom > 0) { fxBigBoom(bc, boom, ring); sfx(SFX_BIGBOOM); }
        else { fxRing(bc, ring, 6, (rad + 1) * TILE * 0.55f, 0.55f); fxSpark(bc, ring, 40, 340); sfx(SFX_EXPLODE); }
        G.shake = std::max(G.shake, 10.f); G.hitstop = std::max(G.hitstop, 0.09f);
        for (size_t i = 0; i < G.units.size(); i++) {
            Unit& o = G.units[i];
            if (!o.alive() || o.team == u.team) continue;
            if (hexDist(o.x, o.y, bx, by) > rad) continue;
            applyDamage(unitIdx, (int)i, (int)std::round(dmg * comboMult()), false, false);
            if (o.alive()) { if (burnT > 0) o.burn = std::max(o.burn, burnT); if (stunT > 0) o.stun = std::max(o.stun, stunT); }
        }
    };

    if (ab == ABIL_GRENADE) {
        fxTracer(uc, tc, C(255, 200, 120)); sfx(SFX_SHOT);
        int dmg = 30 + (u.level - 1) * 2 + (r - 1) * 8;
        blast(tx, ty, aoe, dmg, r >= 3 ? 1 : 0, 0, C(255, 180, 90), r >= 3 ? 1.15f : 0.f);
        if (r >= 3) for (int d = 0; d < 6; d += 3) { int nx, ny; hexNeighbor(tx, ty, d, nx, ny);   // cluster sub-munitions
            if (inBounds(nx, ny)) blast(nx, ny, 1, dmg * 3 / 5, 1, 0, C(255, 160, 80), 0.9f); }
        G.addLog(std::string("Infantry - ") + nm, C_PLAYER);
    } else if (ab == ABIL_ROCKETS) {
        for (int k = 0; k < 4 + r; k++) fxTracer({ uc.x, uc.y - 4 }, { tc.x + (float)(k - 2) * 6, tc.y }, C(255, 210, 130));
        int dmg = 40 + (u.level - 1) * 3 + (r - 1) * 8;
        blast(tx, ty, aoe, dmg, r >= 3 ? 2 : 0, 0, C(255, 170, 80), r >= 2 ? 1.2f : 0.f);
        G.addLog(std::string("Walker - ") + nm, C_PLAYER);
    } else if (ab == ABIL_BARRAGE) {
        int dmg = 34 + (u.level - 1) * 3 + (r - 1) * 8;
        for (int k = 0; k < 3; k++) fxRing({ tc.x + (float)(k - 1) * 18, tc.y + (float)(k % 2) * 12 }, C(255, 160, 80), 4, 40, 0.6f);
        blast(tx, ty, aoe, dmg, r >= 3 ? 2 : 0, 0, C(255, 150, 70), r >= 3 ? 1.35f : 1.f);
        G.addLog(std::string("Artillery - ") + nm, C_PLAYER);
    } else if (ab == ABIL_APSHELL) {
        int ti = G.unitIdxAt(tx, ty);
        if (ti < 0) return;
        fxMuzzle(uc, Vector2Subtract(tc, uc), C_SELECT); fxTracer(uc, tc, C_SELECT);
        sfx(SFX_CANNON); sfx(SFX_HIT);
        G.shake = std::max(G.shake, 12.0f); G.hitstop = std::max(G.hitstop, 0.10f);
        int dmg = (int)std::round(effDmg(u) * (1.5f + 0.35f * (r - 1)) * comboMult());
        applyDamage(unitIdx, ti, dmg, true, true);              // guaranteed, armour-piercing
        if (r >= 3) {                                           // Devastator: explosive, concussive round
            if (G.units[ti].alive()) G.units[ti].stun = std::max(G.units[ti].stun, 1);
            blast(tx, ty, aoe, dmg / 2, 0, 1, C(255, 160, 90), 1.2f);
        }
        G.addLog(std::string("Tank - ") + nm, C_PLAYER);
    }
    u.hasActed = true; u.hasMoved = true; u.overwatch = false; u.cd = cls(u.cls).abilCd;
    G.abilAim = ABIL_NONE;
    computeVisibility();
}

// opposing overwatchers fire at a unit that just finished moving
static void reactionFire(int movedIdx) {
    if (movedIdx < 0 || !G.units[movedIdx].alive()) return;
    int movTeam = G.units[movedIdx].team;
    for (size_t i = 0; i < G.units.size(); i++) {
        Unit& o = G.units[i];
        if (!o.alive() || o.team == movTeam || !o.overwatch) continue;
        if (shotChanceFrom((int)i, o.x, o.y, movedIdx) > 0) {
            G.addLog(std::string(cls(o.cls).name) + " reaction fire!", C_OVERWATCH);
            doAttack((int)i, movedIdx);
            o.overwatch = false;
            if (!G.units[movedIdx].alive()) return;
        }
    }
}

void commitMove(int unitIdx, int tx, int ty) {
    Unit& u = G.units[unitIdx];
    std::vector<Pt> path = (unitIdx == G.sel) ? pathTo(tx, ty) : std::vector<Pt>{};
    if (path.empty()) {                          // AI or fallback: recompute
        int c[GRID_H][GRID_W]; Pt f[GRID_H][GRID_W]; dijkstra(unitIdx, c, f);
        if (c[ty][tx] < 0) return;
        Pt cur{ tx, ty };
        while (cur.x >= 0) { path.push_back(cur); Pt pv = f[cur.y][cur.x]; if (pv.x < 0) break; cur = pv; }
        std::reverse(path.begin(), path.end());
    }
    if (path.size() < 2) return;
    if (path.back().x != u.x) u.facing = path.back().x > u.x ? 1 : -1;
    u.x = tx; u.y = ty; u.hasMoved = true;
    u.anim = true; u.animPath = path; u.animT = 0.f; u.vpos = tileCenter(path[0].x, path[0].y);
    bool tracked = (u.cls == U_ARMOR || u.cls == U_WARLORD);
    sfx(tracked ? SFX_TREAD : SFX_MOVE);
    G.busy = true;
    computeVisibility();
}

// ============================================================================
//  Turn / phase flow
// ============================================================================
static void spawnWave(int n);   // defined below (reinforcements for survive missions)

static void beginPhase(int team) {
    for (int i = 0; i < (int)G.units.size(); i++) {
        Unit& u = G.units[i];
        if (u.team != team || !u.alive()) continue;
        u.hasMoved = false; u.hasActed = false; u.overwatch = false; u.moveBonus = 0; u.charged = false;
        if (u.cd > 0) u.cd--;
        if (u.burn > 0) {                              // fire damage-over-time (ignores armour)
            u.burn--;
            fxSpark(u.vpos, C(255, 150, 60), 9, 130);
            fxFloater({ u.vpos.x, u.vpos.y - 10 }, "BURN", C(255, 150, 70), 26, 16);
            applyDamage(-1, i, 11, false, true);
            if (!u.alive()) continue;
        }
        if (u.stun > 0) {                              // shell-shock: skip this turn
            u.stun--; u.hasMoved = true; u.hasActed = true;
            fxFloater({ u.vpos.x, u.vpos.y - 4 }, "STUNNED", C(210, 205, 130), 28, 17);
        }
    }
    G.phase = team;
    G.bannerText = team == 0 ? ("PLAYER PHASE - TURN " + std::to_string(G.turn)) : "ENEMY PHASE";
    G.bannerT = 1.5f;
}

void endTurn() {
    clearSelection();
    if (G.phase == PH_PLAYER) {
        G.combo = 0; G.comboT = 0;                     // the chain ends when you hand over the turn
        beginPhase(PH_ENEMY);
        G.aiCursor = 0; G.aiStage = 0; G.aiTimer = 0.5f;
    } else {
        G.turn++;
        beginPhase(PH_PLAYER);
        const Mission& M = missionDef(G.mission);
        if (M.wave > 0 && G.turn <= M.arg) spawnWave(M.wave);          // fresh assault waves
        if (M.type == OBJ_CAPTURE) {                                   // count turns the objective is held
            bool on = false;
            for (auto& u : G.units) if (u.team == 0 && u.alive() && u.x == M.objTile.x && u.y == M.objTile.y) { on = true; break; }
            G.holdCount = on ? G.holdCount + 1 : 0;
            if (on) fxFloater(tileCenter(M.objTile.x, M.objTile.y), "HELD " + std::to_string(G.holdCount) + "/" + std::to_string(M.arg), C_SELECT, 34, 20);
        }
        computeVisibility();
        computeThreat();
        if (G.camUserT <= 0) centerCameraOnSquad(false);
    }
}

// ============================================================================
//  Enemy AI
// ============================================================================
static int nearestPlayer(int ex, int ey) {
    int best = -1, bd = 1 << 30;
    for (size_t i = 0; i < G.units.size(); i++) { Unit& p = G.units[i]; if (p.team == 0 && p.alive()) { int d = hexDist(ex, ey, p.x, p.y); if (d < bd) { bd = d; best = (int)i; } } }
    return best;
}

// plan: choose best (destTile, targetIdx). destX/destY = where to end; target=-1 => just advance.
struct AIPlan { int dx, dy, target; float score; };
static AIPlan aiPlan(int idx) {
    Unit& e = G.units[idx];
    int cost[GRID_H][GRID_W]; Pt from[GRID_H][GRID_W]; dijkstra(idx, cost, from);
    AIPlan best{ e.x, e.y, -1, -1e9f };
    // evaluate a shot from every reachable tile
    for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) {
        if (cost[y][x] < 0) continue;
        if (e.cls == U_ARTILLERY && (x != e.x || y != e.y)) continue;   // artillery can't move then fire
        for (size_t t = 0; t < G.units.size(); t++) {
            Unit& p = G.units[t]; if (p.team != 0 || !p.alive()) continue;
            int ch = shotChanceFrom(idx, x, y, (int)t);
            if (ch <= 0) continue;
            float exp = ch * 0.01f * effDmg(e);
            float score = exp;
            if (ch >= 50 && effDmg(e) >= p.hp) score += 60;        // likely kill
            score += terr(G.terrain[y][x]).cover * 0.5f;           // value cover
            score -= cost[y][x] * 0.15f;                           // small cost for moving
            if (score > best.score) best = { x, y, (int)t, score };
        }
    }
    if (best.target >= 0) return best;
    // no shot available anywhere: advance toward nearest player, preferring cover
    int np = nearestPlayer(e.x, e.y);
    if (np < 0) return best;
    Unit& p = G.units[np];
    int bx = e.x, by = e.y, bd = hexDist(e.x, e.y, p.x, p.y); float bcover = terr(G.terrain[e.y][e.x]).cover;
    for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) {
        if (cost[y][x] < 0) continue;
        int d = hexDist(x, y, p.x, p.y); float cov = terr(G.terrain[y][x]).cover;
        if (d < bd || (d == bd && cov > bcover)) { bd = d; bcover = cov; bx = x; by = y; }
    }
    best = { bx, by, -1, 0 };
    return best;
}

// process a single enemy's whole action (called between animations)
static void aiStep(float dt) {
    if (G.busy) return;
    if (G.aiTimer > 0) { G.aiTimer -= dt; return; }

    // find next actionable enemy
    while (G.aiCursor < (int)G.units.size()) {
        Unit& e = G.units[G.aiCursor];
        if (e.team != 1 || !e.alive() || e.hasActed) { G.aiCursor++; G.aiStage = 0; continue; }
        break;
    }
    if (G.aiCursor >= (int)G.units.size()) { endTurn(); return; }

    int idx = G.aiCursor;
    Unit& e = G.units[idx];
    if (G.aiStage == 0 && G.camUserT <= 0) {                // keep the acting enemy on screen
        Vector2 w = tileWorld(e.x, e.y);
        if (!onScreenWorld(w.x, w.y, 60)) focusCameraWorld(w.x, w.y, false);
    }

    if (G.aiStage == 0) {
        AIPlan plan = aiPlan(idx);
        if (plan.target >= 0 && (plan.dx != e.x || plan.dy != e.y)) {
            commitMove(idx, plan.dx, plan.dy);   // move first, then shoot after anim
            G.aiStage = 1;
            return;
        }
        if (plan.target >= 0) {                  // shoot from here
            doAttack(idx, plan.target);
            e.hasActed = true; G.aiCursor++; G.aiStage = 0; G.aiTimer = 0.35f;
            return;
        }
        // just advance
        if (plan.dx != e.x || plan.dy != e.y) commitMove(idx, plan.dx, plan.dy);
        e.hasActed = true; e.hasMoved = true; G.aiCursor++; G.aiStage = 0; G.aiTimer = 0.35f;
        return;
    } else { // stage 1: we moved, now try to shoot the best target from the new tile
        int bestT = -1, bestC = 0;
        for (size_t t = 0; t < G.units.size(); t++) {
            if (G.units[t].team != 0 || !G.units[t].alive()) continue;
            int ch = shotChanceFrom(idx, e.x, e.y, (int)t);
            if (ch > bestC) { bestC = ch; bestT = (int)t; }
        }
        if (bestT >= 0) doAttack(idx, bestT);
        e.hasActed = true; G.aiCursor++; G.aiStage = 0; G.aiTimer = 0.35f;
    }
}

// ============================================================================
//  Per-frame update
// ============================================================================
static void updateAnimations(float dt) {
    bool anyAnim = false;
    for (size_t i = 0; i < G.units.size(); i++) {
        Unit& u = G.units[i];
        u.bob += dt;
        if (u.hitFlash > 0) u.hitFlash -= dt;
        if (u.lunge > 0) u.lunge -= dt;
        if (!u.anim) { if (!u.animPath.empty()) u.animPath.clear(); u.vpos = tileCenter(u.x, u.y); continue; }
        anyAnim = true;
        float perTile = 0.085f;                       // seconds per tile
        float total = (u.animPath.size() - 1) * perTile;
        u.animT += dt;
        float k = total > 0 ? u.animT / total : 1.f;
        if (k >= 1.f) {
            u.anim = false; u.vpos = tileCenter(u.x, u.y);
            reactionFire((int)i);
            if (u.team == 0) computeThreat();      // refresh danger zone after a friendly moves
        } else {
            float fseg = k * (u.animPath.size() - 1);
            int seg = (int)fseg; float lt = fseg - seg;
            Vector2 a = tileCenter(u.animPath[seg].x, u.animPath[seg].y);
            Vector2 b = tileCenter(u.animPath[seg + 1].x, u.animPath[seg + 1].y);
            u.vpos = Vector2Lerp(a, b, lt);
            if (u.cls == U_ARMOR || u.cls == U_WARLORD) G.shake = std::max(G.shake, 2.4f);  // tread rumble
        }
    }
    G.busy = anyAnim;
}

// bring on enemy reinforcements at the eastern edge (survive missions)
static void spawnWave(int n) {
    int alive = 0; for (auto& u : G.units) if (u.team == 1 && u.alive()) alive++;
    if (alive >= 14) return;                           // cap the swarm for sanity & performance
    static const int types[4] = { U_INFANTRY, U_INFANTRY, U_RECON, U_ARMOR };
    int spawned = 0;
    for (int k = 0; k < n; k++) {
        for (int tries = 0; tries < 40; tries++) {
            int x = GRID_W - 1 - iroll(3), y = iroll(GRID_H);
            if (!terr(G.terrain[y][x]).passable || G.unitAt(x, y)) continue;
            int c = types[iroll(4)];
            G.units.push_back(makeUnit(G.nextEnemyId++, c, 1, x, y, 1 + G.mission / 4 + (G.difficulty == 2 ? 1 : 0)));
            fxRing(tileCenter(x, y), C_ENEMY, 8, 44, 0.5f);
            spawned++; break;
        }
    }
    if (spawned) G.addLog("Enemy reinforcements arrive from the east!", C_ENEMY);
}

static bool playerHolds(Pt t) {
    if (!inBounds(t.x, t.y)) return false;
    int i = G.unitIdxAt(t.x, t.y);
    return i >= 0 && G.units[i].team == 0;
}

static void winMission() {
    G.roster.clear();
    for (auto& u : G.units) if (u.team == 0 && u.alive()) G.roster.push_back({ u.cls, u.xp, u.level, u.abilRank });
    if (G.roster.size() > 8) G.roster.resize(8);
    G.req += 90 + G.mission * 15;                       // richer payouts later in the war
    if (G.comboBest >= 3) G.req += G.comboBest * 3;     // bonus for showmanship
    G.screen = (G.mission + 1 >= missionCount()) ? SC_VICTORY : SC_WIN;
    sfx(SFX_WIN);
}

static void checkOutcome() {
    if (G.screen != SC_PLAY) return;
    bool anyP = false, anyE = false, anyBoss = false;
    for (auto& u : G.units) if (u.alive()) {
        if (u.team == 0) anyP = true;
        else { anyE = true; if (u.cls == U_WARLORD) anyBoss = true; }
    }
    if (!anyP) { G.screen = SC_LOSE; sfx(SFX_LOSE); return; }
    const Mission& M = missionDef(G.mission);
    bool win = false;
    switch (M.type) {
        case OBJ_ELIMINATE:   win = !anyE; break;
        case OBJ_ASSASSINATE: win = !anyBoss; break;
        case OBJ_REACH:       win = playerHolds(M.objTile); break;
        case OBJ_CAPTURE:     win = (G.holdCount >= M.arg) || !anyE; break;
        case OBJ_SURVIVE:     win = (G.turn > M.arg) || !anyE; break;
        default:              win = !anyE; break;
    }
    if (win) winMission();
}

static void updateCamera(float dt) {
    if (G.camUserT > 0) G.camUserT -= dt;
    clampCamera();
    float k = std::min(1.f, dt * 9.f);
    gCam.x += (G.gCamTarget.x - gCam.x) * k;
    gCam.y += (G.gCamTarget.y - gCam.y) * k;
    // follow the selected unit while it walks, if it drifts toward the edge
    if (G.sel >= 0 && G.sel < (int)G.units.size() && G.units[G.sel].alive() && G.units[G.sel].anim && G.camUserT <= 0) {
        Vector2 v = G.units[G.sel].vpos, wl = { v.x - gCam.x, v.y - gCam.y };
        if (!onScreenWorld(wl.x, wl.y, 90)) focusCameraWorld(wl.x, wl.y, false);
    }
}

void updateGame(float dt) {
    G.time += dt;
    if (G.bannerT > 0) G.bannerT -= dt;
    if (G.shake > 0) G.shake = std::max(0.f, G.shake - dt * 22.f);
    if (G.flash > 0) G.flash = std::max(0.f, G.flash - dt * 3.4f);
    for (auto& l : G.log) l.age += dt;

    if (G.hitstop > 0) { G.hitstop -= dt; fxUpdate(dt * 0.15f); return; }
    fxUpdate(dt);

    if (G.screen != SC_PLAY) return;
    if (G.comboT > 0) { G.comboT -= dt; if (G.comboT <= 0) G.combo = 0; }
    updateAnimations(dt);
    updateCamera(dt);
    if (G.phase == PH_ENEMY && !G.busy) aiStep(dt);
    if (G.sel >= 0 && G.units[G.sel].alive() && !G.busy) { solveMovement(G.sel); computeTargets(G.sel); }
    checkOutcome();
}

void execCommand(int id) {
    Unit* s = selUnit();
    if (!s || s->team != 0 || G.phase != PH_PLAYER || G.busy) return;
    if (id == CMD_FIRE) {
        if (!s->hasActed && !G.targets.empty()) G.aiming = !G.aiming;
    } else if (id == CMD_OVERWATCH) {
        if (!s->hasActed) { doOverwatch(G.sel); clearSelection(); }
    } else if (id == CMD_HEAL) {
        if (!s->hasActed && cls(s->cls).healer) {
            int best = -1, worst = 1 << 30;
            for (size_t i = 0; i < G.units.size(); i++) {
                Unit& a = G.units[i]; if (a.team != 0 || !a.alive() || (int)i == G.sel) continue;
                if (a.hp >= a.maxHp) continue;
                if (hexDist(s->x, s->y, a.x, a.y) > cls(s->cls).range) continue;
                if (a.hp < worst) { worst = a.hp; best = (int)i; }
            }
            if (best >= 0) { doHeal(G.sel, best); clearSelection(); }
        }
    } else if (id == CMD_ABILITY) {
        int ab = cls(s->cls).abil;
        if (ab == ABIL_NONE || s->cd > 0 || s->hasActed) return;
        if (ab == ABIL_SPRINT) {                       // self: extra movement + a charged first strike
            int rk = s->abilRank;
            s->moveBonus += 4 + rk; s->hasMoved = false; s->charged = true; s->cd = cls(s->cls).abilCd;
            fxRing(s->vpos, C(120, 220, 235), 6, 42, 0.4f); sfx(SFX_MOVE);
            G.addLog(std::string("Cavalry - ") + abilNameRanked(ab, rk), C_PLAYER); solveMovement(G.sel);
        } else if (ab == ABIL_RALLY) {                 // self: heal all nearby allies (+ shield/cleanse at rank)
            int rk = s->abilRank;
            int r = abilRange(ab) + (rk - 1), amt = 24 + (s->level - 1) * 3 + (rk - 1) * 10;
            int shieldAmt = rk >= 3 ? 15 : 0, n = 0;
            for (size_t i = 0; i < G.units.size(); i++) {
                Unit& al = G.units[i]; if (al.team != 0 || !al.alive()) continue;
                if (hexDist(s->x, s->y, al.x, al.y) > r) continue;
                int b = al.hp; al.hp = std::min(al.maxHp, al.hp + amt);
                if (rk >= 3) { al.burn = 0; al.stun = 0; }          // Miracle Rally cleanses fire & shell-shock
                if (shieldAmt > 0) al.shield = std::max(al.shield, shieldAmt);
                if (al.hp > b || shieldAmt > 0) { fxFloater(al.vpos, "+" + std::to_string(std::max(al.hp - b, 0)), C_HEAL, 32, 22); n++; }
            }
            fxRing(s->vpos, C_HEAL, 6, (r + 0.5f) * TILE, 0.7f); sfx(SFX_HEAL);
            s->hasActed = true; s->hasMoved = true; s->cd = cls(s->cls).abilCd;
            G.addLog(std::string("Pioneers - ") + abilNameRanked(ab, rk) + " (" + std::to_string(n) + ")", C_HEAL);
            clearSelection();
        } else {                                       // targeted ability: enter aim mode
            G.abilAim = (G.abilAim == ab) ? ABIL_NONE : ab; G.aiming = false;
        }
    }
}

// ============================================================================
//  Input on the board
// ============================================================================
void onBoardClick(int tx, int ty, bool rightClick) {
    if (G.screen != SC_PLAY || G.phase != PH_PLAYER || G.busy) return;
    if (!inBounds(tx, ty)) return;

    if (rightClick) { if (G.abilAim != ABIL_NONE) G.abilAim = ABIL_NONE; else if (G.aiming) G.aiming = false; else clearSelection(); return; }

    int clicked = G.unitIdxAt(tx, ty);

    // ability-aim mode: click a valid target tile to unleash it
    if (G.abilAim != ABIL_NONE && G.sel >= 0) {
        if (abilValidTarget(G.sel, tx, ty)) { execAbilityAt(G.sel, tx, ty); clearSelection(); return; }
        G.abilAim = ABIL_NONE;   // click elsewhere cancels
        return;
    }

    // aiming mode: click a highlighted target to fire
    if (G.aiming && G.sel >= 0) {
        if (clicked >= 0 && std::find(G.targets.begin(), G.targets.end(), clicked) != G.targets.end()) {
            doAttack(G.sel, clicked); clearSelection(); return;
        }
        G.aiming = false; // click elsewhere cancels aim
    }

    Unit* s = selUnit();

    // clicking a friendly selects it
    if (clicked >= 0 && G.units[clicked].team == 0) {
        // medic heal: if a wounded ally is clicked while a medic is selected & in range
        if (s && cls(s->cls).healer && !s->hasActed && clicked != G.sel) {
            int d = hexDist(s->x, s->y, tx, ty);
            if (d <= cls(s->cls).range && G.units[clicked].hp < G.units[clicked].maxHp) { doHeal(G.sel, clicked); clearSelection(); return; }
        }
        selectUnit(clicked); return;
    }

    if (!s) { return; }

    // clicking an enemy: attack if targetable
    if (clicked >= 0 && G.units[clicked].team == 1) {
        if (!s->hasActed && std::find(G.targets.begin(), G.targets.end(), clicked) != G.targets.end()) { doAttack(G.sel, clicked); clearSelection(); }
        return;
    }

    // clicking empty ground: move there if reachable and not yet moved/acted
    if (!s->hasMoved && !s->hasActed && G.moveCost[ty][tx] >= 0) {
        commitMove(G.sel, tx, ty);
        computeTargets(G.sel);   // refresh (will re-solve when anim ends)
    }
}
