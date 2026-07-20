// ============================================================================
//  MILITARY STRATEGY  —  a turn-based tactics game in C++17 on raylib
//  main.cpp — window, input, screen flow, and the headless screenshot harness
// ============================================================================
#include "game.h"
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <algorithm>

static bool hasFlag(int c, char** v, const char* k) { for (int i = 1; i < c; i++) if (!strcmp(v[i], k)) return true; return false; }
static const char* argStr(int c, char** v, const char* k, const char* d) { for (int i = 1; i < c - 1; i++) if (!strcmp(v[i], k)) return v[i + 1]; return d; }
static int argI(int c, char** v, const char* k, int d) { const char* s = argStr(c, v, k, nullptr); return s ? atoi(s) : d; }

// index of the k-th living player unit (for harness / Tab)
static int nthPlayer(int k) { int n = 0; for (int i = 0; i < (int)G.units.size(); i++) if (G.units[i].team == 0 && G.units[i].alive()) { if (n == k) return i; n++; } return -1; }

static void cycleSelect() {
    int n = (int)G.units.size();
    int start = G.sel;
    for (int step = 1; step <= n; step++) {
        int i = ((start < 0 ? -1 : start) + step) % n; if (i < 0) i += n;
        if (G.units[i].team == 0 && G.units[i].alive() && !G.units[i].hasActed) { selectUnit(i); return; }
    }
}

// advance the meta screens on Enter / click
static void advanceScreen() {
    switch (G.screen) {
        case SC_TITLE:   startCampaign(); break;            // -> base
        case SC_BRIEF:   enterPlay(); break;
        case SC_WIN:     G.baseNextMission = G.mission + 1; G.screen = SC_BASE; break;
        case SC_LOSE:    beginMission(G.mission); break;    // retry with current roster
        case SC_VICTORY: startCampaign(); break;
        default: break;
    }
    sfx(SFX_UI);
}

// pan the board with drag / keys / screen edges
static void handleCamera() {
    float dt = GetFrameTime(); if (dt > 0.05f) dt = 0.05f;
    Vector2 m = GetMousePosition();
    const float sp = 640.f;
    Vector2 pan = { 0, 0 };
    if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) pan.x -= sp * dt;
    if (IsKeyDown(KEY_LEFT)  || IsKeyDown(KEY_A)) pan.x += sp * dt;
    if (IsKeyDown(KEY_DOWN)  || IsKeyDown(KEY_S)) pan.y -= sp * dt;
    if (IsKeyDown(KEY_UP)    || IsKeyDown(KEY_W)) pan.y += sp * dt;
    if (m.x >= VIEW_X0 && m.x < VIEW_X1 && m.y >= VIEW_Y0 && m.y < VIEW_Y1) {   // edge scroll
        const float edge = 24.f;
        if (m.x < VIEW_X0 + edge) pan.x += sp * dt;
        if (m.x > VIEW_X1 - edge) pan.x -= sp * dt;
        if (m.y < VIEW_Y0 + edge) pan.y += sp * dt;
        if (m.y > VIEW_Y1 - edge) pan.y -= sp * dt;
    }
    if (pan.x != 0 || pan.y != 0) { G.gCamTarget.x += pan.x; G.gCamTarget.y += pan.y; clampCamera(); G.camUserT = 1.3f; }
    if (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {                                // grab-drag
        Vector2 d = GetMouseDelta();
        G.gCamTarget.x += d.x; G.gCamTarget.y += d.y; gCam.x += d.x; gCam.y += d.y;
        clampCamera(); G.camUserT = 1.3f;
    }
}

static void handlePlayInput() {
    handleCamera();
    // hover tile (hex pick)
    Vector2 m = GetMousePosition();
    Pt hp = pixelToHex(m.x, m.y);
    bool overBoard = m.x < PANEL_X && inBounds(hp.x, hp.y);
    int tx = hp.x, ty = hp.y;
    G.hoverX = overBoard ? tx : -1; G.hoverY = overBoard ? ty : -1;

    // keyboard
    if (IsKeyPressed(KEY_ESCAPE)) { if (G.abilAim != ABIL_NONE) G.abilAim = ABIL_NONE; else if (G.aiming) G.aiming = false; else clearSelection(); }
    if (IsKeyPressed(KEY_TAB)) cycleSelect();
    if (IsKeyPressed(KEY_F)) execCommand(CMD_FIRE);
    if (IsKeyPressed(KEY_O)) execCommand(CMD_OVERWATCH);
    if (IsKeyPressed(KEY_H)) execCommand(CMD_HEAL);
    if (IsKeyPressed(KEY_Q)) execCommand(CMD_ABILITY);
    if (IsKeyPressed(KEY_T)) G.showThreat = !G.showThreat;
    if ((IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER)) && G.phase == PH_PLAYER && !G.busy) endTurn();

    // mouse
    bool left = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    bool right = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
    if (left) {
        // minimap: click to recenter the camera anywhere on the board
        if (G.uiMinimap.width > 0 && CheckCollisionPointRec(m, G.uiMinimap)) {
            float u = (m.x - G.uiMinimap.x) / G.uiMinimap.width;
            float v = (m.y - G.uiMinimap.y) / G.uiMinimap.height;
            focusCameraWorld(ORIGIN_X + u * BOARD_W, ORIGIN_Y + v * BOARD_H, false);
            G.camUserT = 1.3f; return;
        }
        // UI first: end turn
        if (CheckCollisionPointRec(m, G.uiEnd) && G.phase == PH_PLAYER && !G.busy) { endTurn(); return; }
        // command buttons
        for (auto& b : G.uiCmds) if (b.on && CheckCollisionPointRec(m, b.r)) { execCommand(b.id); return; }
        // squad rows
        for (auto& s : G.uiSquad) if (CheckCollisionPointRec(m, s.first)) { if (G.units[s.second].alive()) selectUnit(s.second); return; }
        // board
        if (overBoard) onBoardClick(tx, ty, false);
    }
    if (right && overBoard) onBoardClick(tx, ty, true);
}

int main(int argc, char** argv) {
    const bool shot = hasFlag(argc, argv, "--shot");
    srand(shot ? (unsigned)argI(argc, argv, "--seed", 1234) : (unsigned)time(nullptr));

    unsigned flags = FLAG_MSAA_4X_HINT;
    if (!shot) flags |= FLAG_WINDOW_HIGHDPI | FLAG_VSYNC_HINT;   // shot mode: 1x, unthrottled
    SetConfigFlags(flags);
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(WIN_W, WIN_H, "Military Strategy");
    if (!IsWindowReady()) { printf("failed to open a window\n"); return 1; }
    SetExitKey(KEY_NULL);
    SetTargetFPS(shot ? 0 : 60);

    fxInit();
    renderInit();
    if (!shot) audioInit();          // synth SFX (skipped in the deterministic harness)
    G.screen = SC_TITLE;
    applyTheme(G.theme);

    // ---- headless screenshot harness ----------------------------------------
    if (shot) {
        G.shotMode = true;
        G.theme = argI(argc, argv, "--theme", G.theme) % themeCount(); applyTheme(G.theme);
        G.difficulty = argI(argc, argv, "--diff", G.difficulty);
        int mission = argI(argc, argv, "--mission", 0);
        if (G.roster.empty()) G.roster = { {U_INFANTRY,0,1},{U_INFANTRY,0,1},{U_RECON,0,1},{U_SUPPORT,0,1} };
        if (hasFlag(argc, argv, "--title")) { G.screen = SC_TITLE; }
        else if (hasFlag(argc, argv, "--base")) { startCampaign(); G.req = 260; }   // base screen
        else if (hasFlag(argc, argv, "--brief")) { beginMission(mission); }     // stays on brief
        else { beginMission(mission); enterPlay(); }                            // gameplay
        if (hasFlag(argc, argv, "--select")) { int i = nthPlayer(argI(argc, argv, "--select", 0)); if (i >= 0) selectUnit(i); }
        if (hasFlag(argc, argv, "--aim")) G.aiming = true;
        if (hasFlag(argc, argv, "--abil") && selUnit()) G.abilAim = cls(selUnit()->cls).abil;
        if (hasFlag(argc, argv, "--enemy")) { endTurn(); }                      // show enemy phase
        if (hasFlag(argc, argv, "--hover")) { G.hoverX = argI(argc, argv, "--hx", 0); G.hoverY = argI(argc, argv, "--hy", 0); }

        bool autoPlay = hasFlag(argc, argv, "--auto");
        int frames = argI(argc, argv, "--frames", 40);
        const char* out = argStr(argc, argv, "--out", "shot.png");
        for (int f = 0; f < frames; f++) {
            updateGame(1.0f / 60.0f);
            // smoke test: hand the player turn straight to the AI so a whole battle plays out
            if (autoPlay && G.screen == SC_PLAY && G.phase == PH_PLAYER && !G.busy) endTurn();
            BeginDrawing(); drawFrame(); EndDrawing();
        }
        TakeScreenshot(out);
        CloseWindow();
        return 0;
    }

    // ---- interactive loop ---------------------------------------------------
    while (!WindowShouldClose()) {
        float dt = GetFrameTime(); if (dt > 0.05f) dt = 0.05f;
        updateGame(dt);

        if (G.screen == SC_PLAY) handlePlayInput();
        else if (G.screen == SC_BASE) {
            Vector2 m = GetMousePosition();
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
                for (auto& b : G.baseHit) if (CheckCollisionPointRec(m, b.r)) {
                    if (b.kind == 0) baseRecruit(b.arg);
                    else if (b.kind == 1) baseUpgrade(b.arg);
                    else if (b.kind == 3) baseAbilityUpgrade(b.arg);
                    else baseDeploy();
                    break;
                }
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) baseDeploy();
        } else {
            if (G.screen == SC_TITLE) {
                if (IsKeyPressed(KEY_RIGHT)) { G.theme = (G.theme + 1) % themeCount(); applyTheme(G.theme); sfx(SFX_UI); }
                if (IsKeyPressed(KEY_LEFT))  { G.theme = (G.theme + themeCount() - 1) % themeCount(); applyTheme(G.theme); sfx(SFX_UI); }
                if (IsKeyPressed(KEY_UP))    { G.difficulty = (G.difficulty + 1) % 3; sfx(SFX_UI); }
                if (IsKeyPressed(KEY_DOWN))  { G.difficulty = (G.difficulty + 2) % 3; sfx(SFX_UI); }
            }
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) advanceScreen();
        }

        BeginDrawing();
        drawFrame();
        EndDrawing();
    }
    audioClose();
    CloseWindow();
    return 0;
}
