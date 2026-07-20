// ============================================================================
//  render.cpp — all drawing: board, terrain, units, overlays, HUD, menus
// ============================================================================
#include "game.h"
#include "raymath.h"
#include "rlgl.h"
#include "assets_embed.h"     // embedded pixel-art sprites (infantry, mech, grass, forest)
#include <cmath>
#include <cstdio>
#include <string>
#include <algorithm>

// ---- embedded sprite textures ---------------------------------------------
static Texture2D texInfantry, texMech, texGrass, texForest;
static bool spritesReady = false;
// tile-sprite placement — scaled to its natural tessellation so each tile's own
// hex outline stays visible as the tactical grid (rather than overlapping into mush)
static const float TILE_SPRITE_SCALE = 1.06f;   // sprite width relative to HEX_W
static const float TILE_TOP_FRAC     = 0.40f;    // vertical pos of the top-face centre within the sprite
static const float TILE_SPRITE_YOFF  = 0.0f;
static const Color TILE_TINT = { 178, 188, 158, 255 };  // muted, desaturated green (easier on the eyes)

static Texture2D loadEmbeddedTex(const unsigned char* data, int len) {
    Image img = LoadImageFromMemory(".png", data, len);
    Texture2D t = LoadTextureFromImage(img);
    UnloadImage(img);
    if (t.id) { SetTextureFilter(t, TEXTURE_FILTER_BILINEAR); }
    return t;
}

// draw a sprite standing on (cx, baseY), scaled to targetH, tinted, optionally mirrored
static void drawSpriteStanding(Texture2D t, float cx, float baseY, float targetH, Color tint, bool flipX) {
    if (t.id == 0) return;
    float sc = targetH / (float)t.height, w = t.width * sc;
    Rectangle src = { 0, 0, (float)t.width * (flipX ? -1.f : 1.f), (float)t.height };
    Rectangle dst = { cx - w / 2.f, baseY - targetH, w, targetH };
    DrawTexturePro(t, src, dst, { 0, 0 }, 0.f, tint);
}

// ---- small text helpers ---------------------------------------------------
static void txt(const std::string& s, int x, int y, int sz, Color c) { DrawText(s.c_str(), x, y, sz, c); }
static void txtC(const std::string& s, int cx, int y, int sz, Color c) { int w = MeasureText(s.c_str(), sz); DrawText(s.c_str(), cx - w / 2, y, sz, c); }
static void txtR(const std::string& s, int rx, int y, int sz, Color c) { int w = MeasureText(s.c_str(), sz); DrawText(s.c_str(), rx - w, y, sz, c); }
static void txtSh(const std::string& s, int x, int y, int sz, Color c) { DrawText(s.c_str(), x + 1, y + 1, sz, Fade(C(0, 0, 0), 0.55f)); DrawText(s.c_str(), x, y, sz, c); }
static void txtCSh(const std::string& s, int cx, int y, int sz, Color c) { int w = MeasureText(s.c_str(), sz); txtSh(s, cx - w / 2, y, sz, c); }

static float pulse(float speed) { return 0.5f + 0.5f * sinf(G.time * speed); }
static bool tileOnScreen(int x, int y);   // board is bigger than the viewport; cull off-screen tiles

// pointy-top hexagon flattened by ISO_SQUASH (isometric projection)
static void hexFill(Vector2 c, float r, Color col) {
    rlPushMatrix(); rlTranslatef(c.x, c.y, 0); rlScalef(1.f, ISO_SQUASH, 1.f);
    DrawPoly({ 0, 0 }, 6, r, 30.f, col); rlPopMatrix();
}
static void hexLines(Vector2 c, float r, float th, Color col) {
    rlPushMatrix(); rlTranslatef(c.x, c.y, 0); rlScalef(1.f, ISO_SQUASH, 1.f);
    DrawPolyLinesEx({ 0, 0 }, 6, r, 30.f, th, col); rlPopMatrix();
}

// ---- terrain visuals (colours derive from the active theme's C_TERR) ------
static Color terrainBase(int t) { return (t >= 0 && t < 6) ? C_TERR[t] : C(40, 40, 40); }
static unsigned hashXY(int x, int y) { unsigned h = x * 374761393u + y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }

static void drawTile(int tx, int ty) {
    Vector2 c = tileCenter(tx, ty);
    float cx = c.x, cy = c.y;
    int t = G.terrain[ty][tx];
    // pixel-art tiles for grassland & forest (the rest stay procedural)
    if (spritesReady && (t == T_PLAINS || t == T_FOREST)) {
        Texture2D tex = (t == T_FOREST) ? texForest : texGrass;
        float w = HEX_W * TILE_SPRITE_SCALE, sc = w / (float)tex.width, hgt = tex.height * sc;
        Rectangle dst = { c.x - w / 2.f, c.y + TILE_SPRITE_YOFF - hgt * TILE_TOP_FRAC, w, hgt };
        DrawTexturePro(tex, { 0, 0, (float)tex.width, (float)tex.height }, dst, { 0, 0 }, 0.f, TILE_TINT);
        return;
    }
    Color base = terrainBase(t);
    int jitter = (int)(hashXY(tx, ty) % 12) - 6;
    base = C((unsigned char)Clamp(base.r + jitter, 0, 255), (unsigned char)Clamp(base.g + jitter, 0, 255), (unsigned char)Clamp(base.b + jitter, 0, 255));
    // extruded thickness (isometric side face) then the top face
    hexFill({ c.x, c.y + ISO_DEPTH }, HEX_SIZE, ColorBrightness(base, -0.5f));
    hexFill(c, HEX_SIZE, base);

    unsigned h = hashXY(tx, ty);
    Color lite = ColorBrightness(base, 0.35f), lite2 = ColorBrightness(base, 0.7f);
    if (t == T_PLAINS) {
        for (int i = 0; i < 3; i++) { float gx = cx - 14 + (h >> (i * 3) & 31) * 0.9f; float gy = cy - 6 + (h >> (i * 4 + 2) & 15) * 1.2f; DrawLineEx({ gx, gy }, { gx, gy - 5 }, 1.4f, Fade(lite, 0.6f)); }
    } else if (t == T_FOREST) {
        for (int i = 0; i < 3; i++) { float ox = ((h >> (i * 5) & 15) - 7); float oy = ((h >> (i * 5 + 3) & 13) - 6); Vector2 p = { cx + ox, cy + oy }; DrawCircleV({ p.x, p.y + 4 }, 8, Fade(C(0, 0, 0), 0.25f)); DrawCircleV(p, 8, lite); DrawCircleV({ p.x - 2, p.y - 2 }, 5, lite2); }
    } else if (t == T_HILL) {
        // raised mound — stacked, brightening caps read as high ground
        hexFill({ cx, cy - 5 }, HEX_SIZE * 0.70f, ColorBrightness(base, 0.16f));
        hexLines({ cx, cy - 5 }, HEX_SIZE * 0.70f, 1.0f, Fade(lite2, 0.4f));
        hexFill({ cx, cy - 10 }, HEX_SIZE * 0.42f, ColorBrightness(base, 0.34f));
        hexLines({ cx, cy - 10 }, HEX_SIZE * 0.42f, 1.0f, Fade(lite2, 0.5f));
        DrawCircleSectorLines({ cx, cy + 4 }, 18, 200, 340, 12, Fade(lite2, 0.4f));
    } else if (t == T_WATER) {
        hexFill(c, HEX_SIZE * 0.78f, ColorBrightness(base, -0.14f));
        for (int i = 0; i < 2; i++) { float yy = cy - 6 + i * 12; for (int k = -18; k < 18; k += 4) { float xx = cx + k; float w = sinf((xx + G.time * 34 + i * 30) * 0.25f) * 2.0f; DrawPixel((int)xx, (int)(yy + w), Fade(lite2, 0.55f)); } }
    } else if (t == T_ROAD) {
        for (int k = -18; k < 18; k += 10) DrawRectangle((int)(cx - 2), (int)(cy + k), 4, 5, Fade(lite2, 0.7f));
    } else if (t == T_RUBBLE) {
        for (int i = 0; i < 4; i++) { float ox = ((h >> (i * 4) & 27) - 13); float oy = ((h >> (i * 4 + 2) & 23) - 11); DrawRectangle((int)(cx + ox), (int)(cy + oy), 6 + (int)(h >> i & 3), 5 + (int)(h >> (i + 1) & 3), Fade(lite, 0.9f)); }
        DrawRectangleRoundedLinesEx({ cx - 16, cy - 2, 32, 11, }, 0.6f, 4, 2, Fade(lite2, 0.55f));
    }
    hexLines(c, HEX_SIZE, 1.0f, Fade(C_LINE, 0.55f));
}

// ---- unit art -------------------------------------------------------------
static void capsule(float cx, float cy, float w, float h, float r, Color fill, Color outline) {
    Rectangle b = { cx - w / 2, cy - h / 2, w, h };
    DrawRectangleRounded({ b.x - 1.5f, b.y - 1.5f, b.width + 3, b.height + 3 }, r, 8, outline);
    DrawRectangleRounded(b, r, 8, fill);
}
static void rrect(float cx, float cy, float w, float h, float rn, Color fill, Color outline) {
    Rectangle b = { cx - w / 2, cy - h / 2, w, h };
    DrawRectangleRounded({ b.x - 1.3f, b.y - 1.3f, b.width + 2.6f, b.height + 2.6f }, rn, 6, outline);
    DrawRectangleRounded(b, rn, 6, fill);
}
static const Color C_METAL = C(28, 32, 40);
static const Color C_STEEL = C(64, 70, 82);

// a single soldier figure (for infantry platoons & recon)
static void drawSoldier(Vector2 p, float fx, Color body, Color bodyD, float s, bool binoc) {
    DrawLineEx({ p.x + fx * 3, p.y - 1 }, { p.x + fx * (binoc ? 11.f : 16.f) * s, p.y - 3 }, 3.0f, C_METAL);
    capsule(p.x, p.y + 2, 17 * s, 21 * s, 0.55f, body, bodyD);
    DrawCircleV({ p.x, p.y - 10 * s }, 6.6f * s, ColorBrightness(body, 0.15f));
    DrawRing({ p.x, p.y - 10 * s }, 5.8f * s, 7.0f * s, 0, 360, 18, bodyD);
    DrawCircleSector({ p.x, p.y - 12 * s }, 6.8f * s, 180, 360, 14, ColorBrightness(bodyD, 0.1f)); // helmet
    if (binoc) { DrawCircleV({ p.x + fx * 4, p.y - 10 * s }, 2.2f, C(18, 22, 28)); DrawCircleV({ p.x - fx * 2, p.y - 10 * s }, 2.2f, C(18, 22, 28)); }
}

static void drawUnit(const Unit& u, bool selected) {
    Vector2 p = u.vpos;
    bool player = u.team == 0;
    bool spent = player && u.hasActed && G.phase == PH_PLAYER;
    float bob = u.anim ? 0 : sinf(u.bob * 2.2f + G.time * 2.2f) * 1.0f;
    p.y += bob;
    if (u.lunge > 0) { float pr = 1.f - u.lunge / 0.18f; float amp = sinf(pr * PI) * 4.5f; p.x += u.lungeDX * amp; p.y += u.lungeDY * amp; }
    float fx = (float)u.facing;
    int art = cls(u.cls).art;

    Color body = player ? C_PLAYER : C_ENEMY;
    Color bodyD = player ? C_PLAYER_D : C_ENEMY_D;
    if (u.cls == U_WARLORD) { body = ColorBrightness(C_ENEMY, 0.2f); bodyD = ColorBrightness(C_ENEMY_D, 0.12f); }
    if (spent) { body = ColorBrightness(body, -0.4f); bodyD = ColorBrightness(bodyD, -0.4f); }

    float shadowW = (art == ART_TANK || art == ART_HEAVYTANK) ? 22 : art == ART_INFANTRY ? 18 : 16;
    DrawEllipse((int)p.x, (int)(p.y + 19), (int)shadowW, 6, Fade(C(0, 0, 0), 0.35f));

    if (u.overwatch) DrawRing({ p.x, p.y + 16 }, 16, 20, 0, 360, 32, Fade(C_OVERWATCH, 0.6f + 0.3f * pulse(4)));
    if (selected)    DrawRing({ p.x, p.y + 16 }, 19, 23, 0, 360, 40, Fade(C_SELECT, 0.7f + 0.3f * pulse(5)));
    if (u.shield > 0) DrawRing({ p.x, p.y + 14 }, 22, 25, 0, 360, 10, Fade(C(120, 200, 255), 0.45f + 0.3f * pulse(3)));

    float topY = p.y - 20;  // health-bar anchor, adjusted per art below

    bool useSprite = spritesReady && (art == ART_INFANTRY || art == ART_MECH);
    if (useSprite) {
        Texture2D tex = (art == ART_MECH) ? texMech : texInfantry;
        float targetH = (art == ART_MECH) ? 68.f : 60.f;
        Color tint = player ? C(255, 255, 255) : C(255, 132, 120);   // enemies read warmer/red
        if (spent) tint = ColorBrightness(tint, -0.45f);
        drawSpriteStanding(tex, p.x, p.y + 22, targetH, tint, u.facing < 0);
        topY = p.y + 17 - targetH;
    } else if (art == ART_INFANTRY) {
        drawSoldier({ p.x - fx * 7, p.y + 3 }, fx, ColorBrightness(body, -0.12f), bodyD, 0.82f, false);
        drawSoldier(p, fx, body, bodyD, 1.0f, false);
        // squad pennant
        DrawLineEx({ p.x - fx * 3, p.y - 17 }, { p.x - fx * 3, p.y - 28 }, 1.6f, C_METAL);
        DrawTriangle({ p.x - fx * 3, p.y - 28 }, { p.x - fx * 3, p.y - 22 }, { p.x + fx * 7, p.y - 25 }, body);
        topY = p.y - 24;
    } else if (art == ART_RECON) {
        // cavalry: horse + rider
        Color horse = ColorBrightness(bodyD, -0.05f);
        DrawLineEx({ p.x - fx * 7, p.y + 3 }, { p.x - fx * 8, p.y + 17 }, 2.6f, C_METAL);   // legs
        DrawLineEx({ p.x - fx * 2, p.y + 4 }, { p.x - fx * 3, p.y + 17 }, 2.6f, C_METAL);
        DrawLineEx({ p.x + fx * 4, p.y + 4 }, { p.x + fx * 5, p.y + 17 }, 2.6f, C_METAL);
        DrawLineEx({ p.x + fx * 8, p.y + 3 }, { p.x + fx * 9, p.y + 17 }, 2.6f, C_METAL);
        DrawEllipse((int)p.x, (int)(p.y + 3), 13, 7, horse);                                // barrel
        DrawCircleV({ p.x - fx * 10, p.y + 2 }, 7, horse);                                  // hindquarter
        DrawLineEx({ p.x - fx * 15, p.y - 1 }, { p.x - fx * 20, p.y + 9 }, 2.5f, horse);    // tail
        DrawLineEx({ p.x + fx * 9, p.y + 1 }, { p.x + fx * 16, p.y - 9 }, 6.0f, horse);     // neck
        DrawLineEx({ p.x + fx * 16, p.y - 9 }, { p.x + fx * 22, p.y - 8 }, 4.5f, horse);    // head
        capsule(p.x - fx * 1, p.y - 9, 10, 12, 0.5f, body, bodyD);                          // rider
        DrawCircleV({ p.x - fx * 1, p.y - 17 }, 4.6f, ColorBrightness(body, 0.15f));
        DrawLineEx({ p.x + fx * 3, p.y - 13 }, { p.x + fx * 13, p.y - 20 }, 2.0f, C_METAL); // carbine
        topY = p.y - 26;
    } else if (art == ART_TANK || art == ART_HEAVYTANK) {
        // WWI rhomboid landship: lozenge track all around, side sponson gun, no turret
        float s = art == ART_HEAVYTANK ? 1.30f : 1.0f;
        float L = 23 * s, H = 13 * s;
        Color track = C(26, 26, 30), trackHi = C(64, 66, 74);
        DrawRectangleRounded({ p.x - L, p.y - H, 2 * L, 2 * H }, 0.85f, 12, track);        // track band
        for (float tx = p.x - L + 5; tx <= p.x + L - 5; tx += 6 * s) {                      // track links
            DrawRectangle((int)tx, (int)(p.y - H + 1), 3, 3, trackHi);
            DrawRectangle((int)tx, (int)(p.y + H - 4), 3, 3, trackHi);
        }
        DrawRectangleRounded({ p.x - L + 5, p.y - H + 4, 2 * L - 10, 2 * H - 8 }, 0.55f, 8, body);   // hull
        DrawRectangleRoundedLinesEx({ p.x - L + 5, p.y - H + 4, 2 * L - 10, 2 * H - 8 }, 0.55f, 8, 1.5f, bodyD);
        for (float rx = p.x - L + 10; rx <= p.x + L - 8; rx += 9 * s) DrawCircleV({ rx, p.y - H + 6 }, 1.1f, Fade(bodyD, 0.8f)); // rivets
        rrect(p.x + fx * L * 0.45f, p.y + H * 0.35f, 12 * s, 10 * s, 0.3f, ColorBrightness(body, -0.06f), bodyD); // sponson
        DrawLineEx({ p.x + fx * L * 0.45f, p.y + H * 0.35f }, { p.x + fx * (L + 9 * s), p.y + H * 0.35f }, 4.0f * s, C_METAL);
        DrawCircleV({ p.x + fx * (L + 9 * s), p.y + H * 0.35f }, 2.2f * s, C_STEEL);
        rrect(p.x - fx * L * 0.15f, p.y - H - 2, 8 * s, 5 * s, 0.4f, bodyD, C_METAL);       // cupola
        if (art == ART_HEAVYTANK) {                                                        // command: second sponson
            rrect(p.x - fx * L * 0.5f, p.y + H * 0.35f, 11 * s, 9 * s, 0.3f, ColorBrightness(body, -0.06f), bodyD);
            DrawLineEx({ p.x - fx * L * 0.5f, p.y + H * 0.35f }, { p.x - fx * (L + 7 * s), p.y + H * 0.35f }, 3.5f, C_METAL);
        }
        topY = p.y - H - 8;
    } else if (art == ART_ARTILLERY) {
        DrawCircleV({ p.x - fx * 9, p.y + 7 }, 6, C(22, 24, 30)); DrawCircleV({ p.x - fx * 9, p.y + 7 }, 2.5f, C_STEEL);
        DrawCircleV({ p.x + fx * 3, p.y + 8 }, 7, C(22, 24, 30));  DrawCircleV({ p.x + fx * 3, p.y + 8 }, 3.0f, C_STEEL);
        rrect(p.x - fx * 3, p.y + 2, 24, 9, 0.4f, body, bodyD);                  // carriage
        rrect(p.x - fx * 6, p.y - 4, 8, 13, 0.3f, ColorBrightness(bodyD, 0.05f), C_METAL); // gun shield
        DrawLineEx({ p.x - fx * 5, p.y + 1 }, { p.x + fx * 27, p.y - 18 }, 5.5f, C_METAL);  // raised barrel
        DrawCircleV({ p.x + fx * 27, p.y - 18 }, 2.6f, C_STEEL);
        topY = p.y - 22;
    } else if (art == ART_MECH) {
        // legs
        DrawLineEx({ p.x - 6, p.y + 2 }, { p.x - 9, p.y + 15 }, 4.5f, C_METAL); DrawLineEx({ p.x - 9, p.y + 15 }, { p.x - 12, p.y + 18 }, 4.5f, C_METAL);
        DrawLineEx({ p.x + 6, p.y + 2 }, { p.x + 9, p.y + 15 }, 4.5f, C_METAL); DrawLineEx({ p.x + 9, p.y + 15 }, { p.x + 12, p.y + 18 }, 4.5f, C_METAL);
        DrawCircleV({ p.x - 6, p.y + 2 }, 3, bodyD); DrawCircleV({ p.x + 6, p.y + 2 }, 3, bodyD);
        // torso
        rrect(p.x, p.y - 6, 24, 18, 0.35f, body, bodyD);
        rrect(p.x, p.y - 6, 15, 10, 0.4f, ColorBrightness(body, 0.12f), bodyD);
        // shoulder rocket pod
        rrect(p.x - fx * 7, p.y - 14, 9, 6, 0.3f, bodyD, C_METAL);
        DrawRectangle((int)(p.x - fx * 7 - 3), (int)(p.y - 15), 2, 2, C(255, 170, 90)); DrawRectangle((int)(p.x - fx * 7 + 1), (int)(p.y - 15), 2, 2, C(255, 170, 90));
        // arm cannons
        DrawLineEx({ p.x + fx * 8, p.y - 8 }, { p.x + fx * 21, p.y - 10 }, 4.5f, C_METAL); DrawCircleV({ p.x + fx * 21, p.y - 10 }, 2.3f, C_STEEL);
        DrawLineEx({ p.x + fx * 8, p.y - 2 }, { p.x + fx * 18, p.y - 3 }, 4.0f, C_METAL);
        // cockpit
        DrawCircleV({ p.x, p.y - 15 }, 6, ColorBrightness(body, 0.1f)); DrawRing({ p.x, p.y - 15 }, 5, 6.6f, 0, 360, 18, bodyD);
        DrawCircleV({ p.x + fx * 2, p.y - 15 }, 2.3f, C(130, 205, 235));
        topY = p.y - 24;
    } else { // ART_SUPPORT
        DrawCircleV({ p.x - fx * 10, p.y + 7 }, 5, C(22, 24, 30)); DrawCircleV({ p.x + fx * 6, p.y + 7 }, 5, C(22, 24, 30));
        rrect(p.x - fx * 2, p.y - 1, 20, 15, 0.25f, body, bodyD);          // cargo box
        rrect(p.x + fx * 10, p.y - 1, 9, 12, 0.3f, ColorBrightness(body, 0.12f), bodyD); // cab
        DrawRectangle((int)(p.x - fx * 2 - 5), (int)p.y - 2, 10, 4, C(240, 240, 245));    // red-cross emblem
        DrawRectangle((int)(p.x - fx * 2 - 2), (int)p.y - 5, 4, 10, C(240, 240, 245));
        DrawRectangle((int)(p.x - fx * 2 - 4), (int)p.y - 1, 8, 2, C(220, 80, 80));
        DrawRectangle((int)(p.x - fx * 2 - 1), (int)p.y - 4, 2, 8, C(220, 80, 80));
        topY = p.y - 22;
    }

    // burning: flickering flames at the base
    if (u.burn > 0) {
        for (int i = 0; i < 4; i++) {
            float ox = (i - 1.5f) * 6, fl = 3.5f + sinf(G.time * 14 + i * 2.1f + u.bob) * 3.0f;
            DrawTriangle({ p.x + ox - 3.2f, p.y + 15 }, { p.x + ox + 3.2f, p.y + 15 }, { p.x + ox, p.y + 15 - fl - 6 }, Fade(C(255, 140, 40), 0.9f));
            DrawTriangle({ p.x + ox - 1.8f, p.y + 15 }, { p.x + ox + 1.8f, p.y + 15 }, { p.x + ox, p.y + 15 - fl - 2 }, Fade(C(255, 225, 120), 0.95f));
        }
    }
    // stunned: orbiting sparks
    if (u.stun > 0) for (int i = 0; i < 3; i++) { float a = G.time * 6 + i * 2.094f; DrawCircleV({ p.x + cosf(a) * 10, topY - 8 + sinf(a) * 3 }, 2.1f, C(235, 222, 120)); }
    // high ground: a small up-chevron badge
    if (elevationAt(u.x, u.y) > 0) {
        float my = topY - 11;
        DrawTriangle({ p.x, my - 5 }, { p.x - 5, my + 2 }, { p.x + 5, my + 2 }, Fade(C_SELECT, 0.95f));
        DrawTriangle({ p.x, my - 1 }, { p.x - 3, my + 2 }, { p.x + 3, my + 2 }, Fade(C(20, 24, 16), 0.6f));
    }

    // level chevrons
    for (int i = 1; i < u.level && i <= 4; i++) DrawRectangle((int)(p.x - 8 + (i - 1) * 5), (int)(p.y + 13), 3, 3, C_SELECT);

    // hit flash
    if (u.hitFlash > 0) { float a = u.hitFlash / 0.5f; DrawCircleV({ p.x, p.y }, 17, Fade(C(255, 255, 255), a * 0.55f)); }

    // health bar
    float pct = (float)u.hp / (float)u.maxHp;
    float bw = 32, bh = 5, bx = p.x - bw / 2, by = topY;
    DrawRectangleRounded({ bx - 1, by - 1, bw + 2, bh + 2 }, 1, 4, Fade(C(0, 0, 0), 0.65f));
    Color hpc = pct > 0.5f ? C(96, 210, 120) : pct > 0.25f ? C(230, 190, 80) : C(226, 90, 84);
    if (!player) hpc = pct > 0.5f ? C(224, 120, 110) : C(200, 70, 66);
    DrawRectangleRounded({ bx, by, bw * pct, bh }, 1, 4, hpc);
    int seg = u.maxHp / 40; for (int i = 1; i < seg && i < 9; i++) DrawRectangle((int)(bx + bw * i / seg), (int)by, 1, (int)bh, Fade(C(0, 0, 0), 0.5f));
}

// ---- board overlays -------------------------------------------------------
// enemy danger zone — tiles a hostile could move to and fire from
static void drawThreatOverlay() {
    Unit* s = selUnit();
    if (!s || !G.showThreat || G.phase != PH_PLAYER || G.busy) return;
    if (G.aiming || G.abilAim != ABIL_NONE) return;
    float a = 0.11f + 0.05f * pulse(2.2f);
    for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) {
        if (!G.threat[y][x] || !tileOnScreen(x, y)) continue;
        Vector2 c = tileCenter(x, y);
        hexFill(c, HEX_SIZE * 0.95f, Fade(C_ATTACK, a));
        DrawLineEx({ c.x - 8, c.y + 4 }, { c.x - 2, c.y - 2 }, 1.5f, Fade(C_ATTACK, 0.4f));
    }
}

static void drawAbilityOverlay() {
    Unit* s = selUnit();
    if (!s || G.abilAim == ABIL_NONE) return;
    int aoe = abilAoEOf(*s);
    Color ac = C(255, 165, 80);
    for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) {
        if (!tileOnScreen(x, y) || !abilValidTarget(G.sel, x, y)) continue;
        hexFill(tileCenter(x, y), HEX_SIZE * 0.9f, Fade(ac, 0.10f + 0.05f * pulse(3)));
    }
    // targeting line + AoE footprint at the cursor
    if (inBounds(G.hoverX, G.hoverY) && abilValidTarget(G.sel, G.hoverX, G.hoverY)) {
        Vector2 c = tileCenter(G.hoverX, G.hoverY);
        DrawLineEx(s->vpos, c, 2.0f, Fade(ac, 0.6f));
        for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) {
            if (hexDist(x, y, G.hoverX, G.hoverY) > aoe || !tileOnScreen(x, y)) continue;
            hexFill(tileCenter(x, y), HEX_SIZE * 0.9f, Fade(ac, 0.30f));
        }
        DrawRing(c, (aoe + 0.55f) * HEX_W - 3, (aoe + 0.55f) * HEX_W, 0, 360, 40, Fade(ac, 0.9f));
        txtCSh(abilNameRanked(cls(s->cls).abil, s->abilRank), (int)c.x, (int)(c.y - (aoe + 1) * HEX_V - 8), 16, ac);
    } else {
        Vector2 c = tileCenter(s->x, s->y);
        txtCSh("SELECT TARGET", (int)c.x, (int)c.y - 40, 14, ac);
    }
}

static void drawMoveOverlay() {
    Unit* s = selUnit();
    if (!s || G.phase != PH_PLAYER || G.busy) return;
    if (G.abilAim != ABIL_NONE) return;                 // ability overlay takes over
    if (!s->hasMoved && !s->hasActed) {
        float a = 0.16f + 0.07f * pulse(3);
        for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) {
            if (G.moveCost[y][x] <= 0 || !tileOnScreen(x, y)) continue;
            if (G.unitIdxAt(x, y) >= 0) continue;
            Vector2 c = tileCenter(x, y);
            hexFill(c, HEX_SIZE * 0.88f, Fade(C_MOVE, a));
            hexLines(c, HEX_SIZE * 0.88f, 1, Fade(C_MOVE, 0.35f));
        }
        // path preview
        if (inBounds(G.hoverX, G.hoverY) && G.moveCost[G.hoverY][G.hoverX] > 0 && G.unitIdxAt(G.hoverX, G.hoverY) < 0) {
            auto path = pathTo(G.hoverX, G.hoverY);
            for (size_t i = 1; i < path.size(); i++) { Vector2 c = tileCenter(path[i].x, path[i].y); DrawCircleV(c, 3.5f, Fade(C_MOVE, 0.9f)); }
            if (!path.empty()) { Vector2 c = tileCenter(G.hoverX, G.hoverY); char b[16]; snprintf(b, 16, "%d", G.moveCost[G.hoverY][G.hoverX]); txtCSh(b, (int)c.x, (int)c.y - 8, 14, C_INK); }
        }
    }
    // attack targets
    for (int ti : G.targets) {
        const Unit& t = G.units[ti];
        Vector2 c = tileCenter(t.x, t.y);
        float a = 0.6f + 0.4f * pulse(6);
        DrawRing(c, 19, 22, 0, 360, 32, Fade(C_ATTACK, a));
        hexLines(c, HEX_SIZE * 0.92f, 2.0f, Fade(C_ATTACK, 0.8f));
    }
    // hovered enemy hit chance
    int hi = inBounds(G.hoverX, G.hoverY) ? G.unitIdxAt(G.hoverX, G.hoverY) : -1;
    if (hi >= 0 && G.units[hi].team == 1 && !s->hasActed) {
        for (int ti : G.targets) if (ti == hi) {
            int ch = hitChance(G.sel, hi); Vector2 c = tileCenter(G.units[hi].x, G.units[hi].y);
            char b[24]; snprintf(b, 24, "%d%%", ch);
            int w = MeasureText(b, 20) + 12;
            DrawRectangleRounded({ c.x - w / 2.f, c.y - 44, (float)w, 22 }, 0.4f, 6, Fade(C(20, 10, 12), 0.9f));
            txtCSh(b, (int)c.x, (int)c.y - 42, 20, ch >= 65 ? C(140, 230, 140) : ch >= 40 ? C_SELECT : C(230, 120, 110));
        }
    }
}

static void drawHoverCursor() {
    if (!inBounds(G.hoverX, G.hoverY) || G.screen != SC_PLAY) return;
    hexLines(tileCenter(G.hoverX, G.hoverY), HEX_SIZE * 0.96f, 2.5f, Fade(C_INK, 0.85f));
}

// objective hex marker (reach / capture missions)
static void drawObjectiveMarker() {
    const Mission& M = missionDef(G.mission);
    if (!(M.type == OBJ_REACH || M.type == OBJ_CAPTURE) || !inBounds(M.objTile.x, M.objTile.y)) return;
    if (!tileOnScreen(M.objTile.x, M.objTile.y)) return;
    Vector2 c = tileCenter(M.objTile.x, M.objTile.y);
    Color oc = C(250, 210, 90);
    float p = pulse(3);
    hexFill(c, HEX_SIZE * 0.92f, Fade(oc, 0.12f + 0.10f * p));
    hexLines(c, HEX_SIZE * 0.95f, 2.6f, Fade(oc, 0.7f + 0.3f * p));
    float rr = 8 + 30 * fmodf(G.time * 0.6f, 1.f);                 // expanding beacon
    DrawRing(c, rr, rr + 2, 0, 360, 40, Fade(oc, 0.5f * (1.f - rr / 40.f)));
    DrawLineEx({ c.x, c.y - 4 }, { c.x, c.y - 34 }, 2.4f, C(28, 32, 40));   // flagpole
    DrawTriangle({ c.x, c.y - 34 }, { c.x, c.y - 24 }, { c.x + 16, c.y - 29 }, oc);
}

// is this tile close enough to the viewport to bother drawing? (the board is bigger than the screen)
static bool tileOnScreen(int x, int y) {
    Vector2 c = tileCenter(x, y);
    return c.x > VIEW_X0 - HEX_W && c.x < VIEW_X1 + HEX_W &&
           c.y > VIEW_Y0 - HEX_SIZE - 8 && c.y < VIEW_Y1 + HEX_SIZE + ISO_DEPTH + 8;
}

static void drawBoard() {
    float shx = G.shake > 0.1f ? sinf(G.time * 90) * G.shake : 0;
    float shy = G.shake > 0.1f ? cosf(G.time * 76) * G.shake : 0;
    rlPushMatrix();
    rlTranslatef(shx, shy, 0);

    for (int y = 0; y < GRID_H; y++) for (int x = 0; x < GRID_W; x++) if (tileOnScreen(x, y)) drawTile(x, y);

    drawThreatOverlay();
    drawMoveOverlay();
    drawAbilityOverlay();
    drawObjectiveMarker();
    drawHoverCursor();

    // units, sorted by y for depth
    std::vector<int> order;
    for (size_t i = 0; i < G.units.size(); i++) if (G.units[i].alive()) order.push_back((int)i);
    std::sort(order.begin(), order.end(), [](int a, int b) { return G.units[a].vpos.y < G.units[b].vpos.y; });
    for (int i : order) {
        const Unit& u = G.units[i];
        if (u.team == 1 && !G.visible[u.y][u.x] && !u.anim) continue;   // hidden by fog
        if (u.vpos.x < VIEW_X0 - 40 || u.vpos.x > VIEW_X1 + 40 || u.vpos.y < VIEW_Y0 - 40 || u.vpos.y > VIEW_Y1 + 40) continue;
        drawUnit(u, i == G.sel);
    }

    fxDraw();
    rlPopMatrix();
}

// ---- top banner -----------------------------------------------------------
static void drawTopBar() {
    DrawRectangle(0, 0, PANEL_X, BANNER_H, C_BG1);
    DrawRectangleGradientV(0, 0, PANEL_X, BANNER_H, C(24, 30, 42), C(14, 18, 26));
    DrawLine(0, BANNER_H, PANEL_X, BANNER_H, C_LINE);
    Color pc = G.phase == PH_PLAYER ? C_PLAYER : C_ENEMY;
    DrawRectangle(0, 0, 6, BANNER_H, pc);
    txtSh(G.phase == PH_PLAYER ? "PLAYER PHASE" : "ENEMY PHASE", 18, 14, 20, pc);
    txtSh("TURN " + std::to_string(G.turn), 200, 15, 18, C_INK_DIM);
    // counts
    int pa = 0, ea = 0; for (auto& u : G.units) if (u.alive()) (u.team == 0 ? pa : ea)++;
    txtR("SQUAD " + std::to_string(pa), PANEL_X - 150, 15, 18, C_PLAYER);
    txtR("HOSTILES " + std::to_string(ea), PANEL_X - 18, 15, 18, C_ENEMY);
}

// ---- right command panel --------------------------------------------------
static void drawBar(int x, int y, int w, int h, float pct, Color fill, Color bg) {
    DrawRectangleRounded({ (float)x, (float)y, (float)w, (float)h }, 0.5f, 6, bg);
    if (pct > 0) DrawRectangleRounded({ (float)x, (float)y, w * Clamp(pct, 0, 1), (float)h }, 0.5f, 6, fill);
}

static void drawPanel() {
    int px = PANEL_X;
    DrawRectangle(px, 0, PANEL_W, WIN_H, C_PANEL);
    DrawLine(px, 0, px, WIN_H, C_LINE);
    int x = px + 16, w = PANEL_W - 32, y = 16;

    // mission header
    txtSh(missionDef(G.mission).name, x, y, 18, C_INK); y += 24;
    // objective + live progress
    txt(missionDef(G.mission).objective, x, y, 12, C_INK_DIM); y += 17;
    txtSh(objProgress(missionDef(G.mission)), x, y, 13, C_SELECT); y += 20;
    DrawLine(x, y, x + w, y, C_LINE); y += 12;

    // selected unit card
    Unit* s = selUnit();
    if (s) {
        Color ac = C_PLAYER;
        DrawRectangleRounded({ (float)x, (float)y, (float)w, 178 }, 0.10f, 6, C_PANEL2);
        DrawRectangleRoundedLinesEx({ (float)x, (float)y, (float)w, 178 }, 0.10f, 6, 1.5f, Fade(ac, 0.5f));
        txtSh(cls(s->cls).name, x + 12, y + 10, 20, C_INK);
        txtR("Lv." + std::to_string(s->level), x + w - 12, y + 12, 16, C_SELECT);
        // hp
        drawBar(x + 12, y + 38, w - 24, 12, (float)s->hp / s->maxHp, C(96, 210, 120), C(30, 36, 46));
        txt(std::to_string(s->hp) + " / " + std::to_string(s->maxHp) + " HP", x + 16, y + 39, 11, C(10, 16, 12));
        // stats grid
        int sy = y + 60;
        auto stat = [&](int col, int row, const std::string& k, const std::string& v) {
            int sx = x + 12 + col * (w / 2 - 6);
            txt(k, sx, sy + row * 22, 12, C_INK_DIM); txtR(v, sx + w / 2 - 18, sy + row * 22, 14, C_INK);
        };
        stat(0, 0, "AIM", std::to_string(cls(s->cls).aim + (s->level - 1) * 3) + "%");
        stat(1, 0, "DMG", std::to_string(cls(s->cls).dmg + (s->level - 1) * 3));
        stat(0, 1, "RANGE", std::to_string(cls(s->cls).range));
        stat(1, 1, "MOVE", std::to_string(cls(s->cls).move));
        stat(0, 2, "COVER", std::to_string(s->coverAt()) + "%");
        stat(1, 2, "ARMOR", std::to_string(cls(s->cls).armor));
        // action pips
        txt("ACTIONS", x + 12, y + 128, 12, C_INK_DIM);
        DrawCircleV({ (float)(x + w - 44), (float)(y + 134) }, 6, s->hasMoved ? C(60, 66, 78) : C_MOVE);
        DrawCircleV({ (float)(x + w - 24), (float)(y + 134) }, 6, s->hasActed ? C(60, 66, 78) : C_ATTACK);
        // ability line
        if (cls(s->cls).abil != ABIL_NONE) {
            Color abc = C(120, 200, 235);
            DrawLine(x + 12, y + 150, x + w - 12, y + 150, Fade(C_LINE, 0.7f));
            txt("ABIL R" + std::to_string(s->abilRank), x + 12, y + 156, 12, C_INK_DIM);
            std::string st = s->cd > 0 ? ("CD " + std::to_string(s->cd) + "t") : "READY";
            txt(abilNameRanked(cls(s->cls).abil, s->abilRank), x + 78, y + 156, 12, abc);
            txtR(st, x + w - 12, y + 156, 12, s->cd > 0 ? C_INK_DIM : abc);
        }
        y += 190;
    } else {
        DrawRectangleRounded({ (float)x, (float)y, (float)w, 60 }, 0.12f, 6, C_PANEL2);
        txtC(G.phase == PH_PLAYER ? "Select a squad member" : "Enemy is moving...", px + PANEL_W / 2, y + 22, 14, C_INK_DIM);
        y += 72;
    }

    // squad roster
    txtSh("SQUAD", x, y, 14, C_INK_DIM); y += 20;
    G.uiSquad.clear();
    for (size_t i = 0; i < G.units.size(); i++) {
        Unit& u = G.units[i]; if (u.team != 0) continue;
        Rectangle row = { (float)x, (float)y, (float)w, 34 };
        bool hov = CheckCollisionPointRec(GetMousePosition(), row);
        bool selrow = (int)i == G.sel;
        DrawRectangleRounded(row, 0.25f, 5, selrow ? Fade(C_SELECT, 0.18f) : hov ? C_PANEL2 : Fade(C_PANEL2, 0.5f));
        if (selrow) DrawRectangleRoundedLinesEx(row, 0.25f, 5, 1.2f, Fade(C_SELECT, 0.7f));
        Color glyphc = u.alive() ? C_PLAYER : C(90, 60, 60);
        DrawCircleV({ row.x + 18, row.y + 17 }, 11, Fade(glyphc, u.alive() ? 0.9f : 0.4f));
        char g[2] = { cls(u.cls).glyph, 0 }; txtC(g, (int)row.x + 18, (int)row.y + 10, 14, u.alive() ? C(12, 20, 16) : C_INK_DIM);
        txt(cls(u.cls).name, (int)row.x + 36, (int)row.y + 5, 13, u.alive() ? C_INK : C_INK_DIM);
        if (u.alive()) {
            drawBar((int)row.x + 36, (int)row.y + 22, w - 100, 6, (float)u.hp / u.maxHp, C(96, 200, 120), C(30, 36, 46));
            if (u.overwatch) txtR("OW", (int)(row.x + row.width - 8), (int)row.y + 6, 12, C_OVERWATCH);
            else if (u.hasActed) txtR("done", (int)(row.x + row.width - 8), (int)row.y + 6, 11, C_INK_DIM);
        } else txtR("K.I.A.", (int)(row.x + row.width - 8), (int)row.y + 6, 11, C(180, 80, 80));
        G.uiSquad.push_back({ row, (int)i });
        y += 38;
    }

    // event log
    y = WIN_H - 150;
    DrawLine(x, y, x + w, y, C_LINE); y += 8;
    txtSh("LOG", x, y, 12, C_INK_DIM); y += 18;
    int shown = 0;
    for (int i = (int)G.log.size() - 1; i >= 0 && shown < 5; i--, shown++) {
        float a = 1.0f - shown * 0.14f;
        txt(G.log[i].text, x, y, 11, Fade(G.log[i].col, a)); y += 15;
    }
}

// ---- bottom action bar ----------------------------------------------------
static bool drawButton(Rectangle r, const std::string& label, const std::string& key, bool enabled, bool active, Color accent) {
    bool hov = enabled && CheckCollisionPointRec(GetMousePosition(), r);
    Color bg = !enabled ? C(24, 28, 36) : active ? accent : hov ? C_PANEL2 : C(30, 38, 50);
    DrawRectangleRounded(r, 0.28f, 6, bg);
    DrawRectangleRoundedLinesEx(r, 0.28f, 6, 1.5f, enabled ? Fade(accent, active ? 1.f : 0.7f) : C_LINE);
    Color tc = !enabled ? C(80, 88, 100) : active ? C(16, 20, 24) : C_INK;
    txtC(label, (int)(r.x + r.width / 2), (int)(r.y + 9), 16, tc);
    if (!key.empty()) txt(key, (int)r.x + 8, (int)(r.y + r.height - 15), 11, Fade(tc, 0.7f));
    return hov;
}

static void drawActionBar() {
    int y = WIN_H - ACTION_H;
    DrawRectangle(0, y, PANEL_X, ACTION_H, C_BG1);
    DrawRectangleGradientV(0, y, PANEL_X, ACTION_H, C(18, 22, 30), C(10, 13, 19));
    DrawLine(0, y, PANEL_X, y, C_LINE);

    G.uiCmds.clear();
    Unit* s = selUnit();
    float bx = 16, by = y + 14, bw = 150, bh = 46, gap = 12;
    bool phase = (G.phase == PH_PLAYER && !G.busy && G.screen == SC_PLAY);

    if (s && phase) {
        bool canFire = !s->hasActed && !G.targets.empty();
        Rectangle rF = { bx, by, bw, bh };
        drawButton(rF, "FIRE", "[F]", canFire, G.aiming, C_ATTACK);
        G.uiCmds.push_back({ rF, CMD_FIRE, canFire }); bx += bw + gap;

        bool canOW = !s->hasActed;
        Rectangle rO = { bx, by, bw, bh };
        drawButton(rO, "OVERWATCH", "[O]", canOW, s->overwatch, C_OVERWATCH);
        G.uiCmds.push_back({ rO, CMD_OVERWATCH, canOW }); bx += bw + gap;

        if (cls(s->cls).healer) {
            bool canHeal = !s->hasActed;
            Rectangle rH = { bx, by, bw, bh };
            drawButton(rH, "HEAL", "[H]", canHeal, false, C_HEAL);
            G.uiCmds.push_back({ rH, CMD_HEAL, canHeal }); bx += bw + gap;
        }
        if (cls(s->cls).abil != ABIL_NONE) {
            bool canAbil = !s->hasActed && s->cd == 0;
            Rectangle rA = { bx, by, bw + 40, bh };
            drawButton(rA, abilNameRanked(cls(s->cls).abil, s->abilRank), s->cd > 0 ? ("CD " + std::to_string(s->cd) + "t") : "[Q]", canAbil, G.abilAim == cls(s->cls).abil, C(120, 200, 235));
            G.uiCmds.push_back({ rA, CMD_ABILITY, canAbil }); bx += bw + 20 + gap;
        }
    } else if (phase) {
        txt("Click a squad member to give orders.  ·  Right-click to deselect.", 18, y + 28, 15, C_INK_DIM);
    } else if (G.busy || G.phase == PH_ENEMY) {
        txt(G.phase == PH_ENEMY ? "Enemy is taking its turn..." : "...", 18, y + 28, 15, C_INK_DIM);
    }

    // end turn (right)
    Rectangle rE = { (float)PANEL_X - 16 - 180, by, 180, bh };
    bool canEnd = (G.phase == PH_PLAYER && !G.busy && G.screen == SC_PLAY);
    drawButton(rE, "END TURN", "[SPACE]", canEnd, false, C_PLAYER);
    G.uiEnd = rE;
}

// ---- hover inspect card (any unit under the cursor) -----------------------
static void drawHoverInfo() {
    if (G.screen != SC_PLAY || !inBounds(G.hoverX, G.hoverY)) return;
    int hi = G.unitIdxAt(G.hoverX, G.hoverY);
    if (hi < 0) return;
    Unit& u = G.units[hi];
    bool enemy = (u.team == 1);
    Color ac = enemy ? C_ENEMY : C_PLAYER;
    Vector2 m = GetMousePosition();
    int bw = 200, bh = 88, bx = (int)m.x + 18, by = (int)m.y + 12;
    if (bx + bw > PANEL_X - 4) bx = (int)m.x - bw - 18;
    if (by + bh > WIN_H - ACTION_H - 4) by = WIN_H - ACTION_H - bh - 6;
    if (bx < 4) bx = 4; if (by < BANNER_H + 4) by = BANNER_H + 4;
    Rectangle box = { (float)bx, (float)by, (float)bw, (float)bh };
    DrawRectangleRounded(box, 0.10f, 6, Fade(C_PANEL, 0.97f));
    DrawRectangleRoundedLinesEx(box, 0.10f, 6, 1.5f, Fade(ac, 0.7f));
    DrawRectangle(bx, by, 5, bh, ac);
    txtSh(cls(u.cls).name, bx + 14, by + 8, 17, C_INK);
    txtR("Lv." + std::to_string(u.level), bx + bw - 10, by + 10, 13, C_SELECT);
    drawBar(bx + 14, by + 32, bw - 26, 9, (float)u.hp / u.maxHp, enemy ? C_ENEMY : C(96, 210, 120), C(30, 36, 46));
    txt(std::to_string(u.hp) + "/" + std::to_string(u.maxHp), bx + 16, by + 32, 10, C(245, 245, 245));
    txt("COVER " + std::to_string(u.coverAt()) + "%", bx + 14, by + 48, 11, C_INK_DIM);
    txtR("ARMOR " + std::to_string(cls(u.cls).armor), bx + bw - 10, by + 48, 11, C_INK_DIM);
    Unit* s = selUnit();
    if (enemy && s && !s->hasActed && s->team == 0) {
        int ch = -1; for (int ti : G.targets) if (ti == hi) ch = hitChance(G.sel, hi);
        if (ch >= 0) txt("HIT CHANCE  " + std::to_string(ch) + "%", bx + 14, by + 66, 12, ch >= 65 ? C(140, 230, 140) : ch >= 40 ? C_SELECT : C_ENEMY);
        else txt("no line of fire", bx + 14, by + 66, 11, C_INK_DIM);
    } else {
        txt(enemy ? "HOSTILE" : "FRIENDLY", bx + 14, by + 66, 11, Fade(ac, 0.9f));
    }
}

// ---- phase banner (sliding, center) --------------------------------------
static void drawPhaseBanner() {
    if (G.bannerT <= 0) return;
    float t = G.bannerT;
    float a = t > 1.2f ? (1.5f - t) / 0.3f : t < 0.35f ? t / 0.35f : 1.f;
    a = Clamp(a, 0, 1);
    Color pc = G.phase == PH_PLAYER ? C_PLAYER : C_ENEMY;
    int cy = VIEW_Y0 + (VIEW_Y1 - VIEW_Y0) / 2 - 30;
    DrawRectangle(0, cy, PANEL_X, 60, Fade(C(0, 0, 0), a * 0.55f));
    DrawRectangle(0, cy, PANEL_X, 3, Fade(pc, a));
    DrawRectangle(0, cy + 57, PANEL_X, 3, Fade(pc, a));
    txtCSh(G.bannerText, PANEL_X / 2, cy + 18, 30, Fade(pc, a));
}

// ---- overlay/menu screens -------------------------------------------------
static void vignette() {
    DrawRectangleGradientV(0, 0, WIN_W, WIN_H, C_BG0, C_BG1);
    for (int i = 0; i < 40; i++) {
        float ph = i * 1.7f;
        float xx = fmodf(i * 137.0f + G.time * (12 + (i % 5) * 3), WIN_W);
        float yy = fmodf(i * 89.0f + G.time * 6, WIN_H);
        DrawCircleV({ xx, yy }, 1.2f + (i % 3) * 0.5f, Fade(C(120, 150, 190), 0.10f + 0.06f * pulse(1 + ph)));
    }
}

static void drawTitle() {
    vignette();
    // faint grid
    for (int x = 0; x < WIN_W; x += TILE) DrawLine(x, 0, x, WIN_H, Fade(C_LINE, 0.25f));
    for (int y = 0; y < WIN_H; y += TILE) DrawLine(0, y, WIN_W, y, Fade(C_LINE, 0.25f));

    int cx = WIN_W / 2;
    // marching squad silhouettes
    for (int i = 0; i < 6; i++) {
        float bx = cx - 150 + i * 60 + sinf(G.time * 2 + i) * 3;
        float by = 250 + (i % 2) * 6;
        DrawEllipse((int)bx, (int)by + 20, 14, 5, Fade(C(0, 0, 0), 0.3f));
        Color c = i % 3 == 0 ? C_ENEMY : C_PLAYER;
        DrawRectangleRounded({ bx - 10, by - 10, 20, 26 }, 0.5f, 6, c);
        DrawCircleV({ bx, by - 16 }, 7, ColorBrightness(c, 0.15f));
    }
    txtCSh("MILITARY", cx, 330, 84, C_INK);
    txtCSh("STRATEGY", cx, 414, 84, C_PLAYER);
    txtC(G.theme == TH_GREATWAR ? "THE GREAT WAR   ·   1914 - 1918" : "A TURN-BASED TACTICS CAMPAIGN", cx, 506, 18, C_INK_DIM);

    // ---- aesthetic (theme) selector ----
    txtCSh("< " + std::string(themeName(G.theme)) + " >", cx, 546, 30, C_SELECT);
    txtC(themeTagline(G.theme), cx, 582, 14, C_INK_DIM);
    // ---- difficulty selector ----
    txtC("DIFFICULTY   < " + std::string(difficultyName(G.difficulty)) + " >", cx, 612, 20, C_PLAYER);
    txtC("[ < > ] aesthetic     ·     [ up / down ] difficulty", cx, 642, 13, Fade(C_INK_DIM, 0.85f));

    float bp = pulse(2.5f);
    txtC("PRESS  ENTER  OR  CLICK  TO  DEPLOY", cx, 684, 22, Fade(C_SELECT, 0.6f + 0.4f * bp));
    txtC("F fire  ·  Q ability  ·  O overwatch  ·  T danger  ·  Space end turn  ·  Esc cancel", cx, 722, 13, C_INK_DIM);
    txtC("Move the map: drag (middle-mouse), WASD / arrows, screen edges, or click the minimap  ·  chain kills for COMBOS", cx, 740, 13, Fade(C_SELECT, 0.75f));
    txtC("Built in C++ with raylib  ·  " + std::to_string(missionCount()) + "-mission campaign  ·  infantry, cavalry, tanks, artillery & walkers", cx, 758, 12, Fade(C_INK_DIM, 0.7f));
}

static void drawBrief() {
    vignette();
    int cx = WIN_W / 2, cw = 640, cxL = cx - cw / 2, y = 150;
    DrawRectangleRounded({ (float)cxL, (float)y, (float)cw, 460 }, 0.05f, 8, Fade(C_PANEL, 0.96f));
    DrawRectangleRoundedLinesEx({ (float)cxL, (float)y, (float)cw, 460 }, 0.05f, 8, 2, Fade(C_PLAYER, 0.5f));
    DrawRectangle(cxL, y, cw, 6, C_PLAYER);
    txtC("MISSION BRIEFING", cx, y + 24, 16, C_INK_DIM);
    txtCSh(missionDef(G.mission).name, cx, y + 48, 34, C_INK);
    // objective
    txtC("OBJECTIVE", cx, y + 104, 14, C_SELECT);
    txtC(missionDef(G.mission).objective, cx, y + 124, 18, C_INK);
    // flavor (word-wrap)
    {
        std::string f = missionDef(G.mission).flavor; std::string line; int ly = y + 170;
        std::string word; auto flush = [&](bool force) {
            if (MeasureText((line + word).c_str(), 15) > cw - 80 || force) { txtC(line, cx, ly, 15, C_INK_DIM); ly += 20; line.clear(); }
        };
        for (char ch : f) { if (ch == ' ') { flush(false); line += word + " "; word.clear(); } else word += ch; }
        line += word; txtC(line, cx, ly, 15, C_INK_DIM);
    }
    // squad preview
    txtC("YOUR SQUAD", cx, y + 300, 14, C_SELECT);
    int n = 0; for (auto& u : G.units) if (u.team == 0) n++;
    int startx = cx - n * 46 / 2, k = 0;
    for (auto& u : G.units) if (u.team == 0) {
        float bx = startx + k * 46 + 23; float by = y + 342;
        DrawCircleV({ bx, by }, 16, Fade(C_PLAYER, 0.9f));
        char g[2] = { cls(u.cls).glyph, 0 }; txtC(g, (int)bx, (int)by - 8, 16, C(12, 20, 16));
        if (u.level > 1) txtC("L" + std::to_string(u.level), (int)bx, (int)by + 18, 11, C_SELECT);
        k++;
    }
    txtC("PRESS  ENTER  TO  DEPLOY", cx, y + 410, 20, Fade(C_SELECT, 0.6f + 0.4f * pulse(2.5f)));
}

static void drawEndCard(const std::string& big, Color bc, const std::string& sub, const std::string& prompt) {
    DrawRectangle(0, 0, WIN_W, WIN_H, Fade(C_BG1, 0.82f));
    int cx = WIN_W / 2;
    txtCSh(big, cx, 300, 72, bc);
    txtC(sub, cx, 392, 20, C_INK);
    // survivors
    int n = 0; for (auto& u : G.units) if (u.team == 0 && u.alive()) n++;
    if (G.screen == SC_WIN || G.screen == SC_VICTORY) txtC("Survivors carried to the next fight: " + std::to_string(n), cx, 440, 15, C_INK_DIM);
    txtC(prompt, cx, 520, 20, Fade(C_SELECT, 0.6f + 0.4f * pulse(2.5f)));
}

// ---- base / headquarters (recruit & upgrade) ------------------------------
static void baseRow(Rectangle r, int cls_, const std::string& right, bool afford, Color accent, bool showStats) {
    bool hov = afford && CheckCollisionPointRec(GetMousePosition(), r);
    DrawRectangleRounded(r, 0.18f, 6, hov ? C_PANEL2 : C_PANEL);
    DrawRectangleRoundedLinesEx(r, 0.18f, 6, 1.4f, Fade(afford ? accent : C_LINE, 0.7f));
    DrawCircleV({ r.x + 24, r.y + 22 }, 14, Fade(C_PLAYER, afford ? 0.9f : 0.35f));
    char g[2] = { cls(cls_).glyph, 0 }; txtC(g, (int)r.x + 24, (int)r.y + 13, 16, C(12, 20, 16));
    txt(cls(cls_).name, (int)r.x + 50, (int)r.y + 7, 18, afford ? C_INK : C_INK_DIM);
    if (showStats) txt("HP " + std::to_string(cls(cls_).hp) + "   AIM " + std::to_string(cls(cls_).aim) + "%   RNG " + std::to_string(cls(cls_).range) + "   MOV " + std::to_string(cls(cls_).move), (int)r.x + 50, (int)r.y + 28, 11, C_INK_DIM);
    txtR(right, (int)(r.x + r.width - 16), (int)r.y + 13, 19, afford ? C_SELECT : C_INK_DIM);
}

static void drawBase() {
    vignette();
    G.baseHit.clear();
    int cx = WIN_W / 2;
    txtCSh("FIELD HEADQUARTERS", cx, 40, 40, C_INK);
    txtC("Spend requisition to recruit formations, raise their level, and upgrade abilities into bigger, chaining blasts.", cx, 88, 15, C_INK_DIM);
    txtCSh("REQUISITION   " + std::to_string(G.req), cx, 116, 26, C_SELECT);
    txtC("NEXT: " + missionDef(G.baseNextMission).name, cx, 156, 15, C_PLAYER);

    int lx = 96, rx = 664, colW = 520, y0 = 214, rowH = 52;
    // recruit
    txtSh("RECRUIT  (purchase a formation)", lx, y0 - 30, 16, C_INK_DIM);
    int classes[6] = { U_INFANTRY, U_RECON, U_SUPPORT, U_ARTILLERY, U_ARMOR, U_MECH };
    for (int i = 0; i < 6; i++) {
        int c = classes[i], cost = recruitCost(c);
        Rectangle r = { (float)lx, (float)(y0 + i * rowH), (float)colW, 44 };
        bool afford = G.req >= cost && (int)G.roster.size() < 8;
        baseRow(r, c, std::to_string(cost), afford, C_PLAYER, true);
        if (afford) G.baseHit.push_back({ r, 0, c });
    }
    // regiment + upgrades (level raises stats; ability unlocks bigger, chaining blasts)
    txtSh("YOUR REGIMENT  " + std::to_string((int)G.roster.size()) + "/8", rx, y0 - 30, 16, C_INK_DIM);
    for (size_t i = 0; i < G.roster.size() && i < 8; i++) {
        auto& v = G.roster[i];
        Rectangle r = { (float)rx, (float)(y0 + (int)i * rowH), (float)colW, 44 };
        DrawRectangleRounded(r, 0.18f, 6, C_PANEL);
        DrawRectangleRoundedLinesEx(r, 0.18f, 6, 1.2f, Fade(C_LINE, 0.8f));
        DrawCircleV({ r.x + 22, r.y + 22 }, 13, Fade(C_PLAYER, 0.9f));
        char g[2] = { cls(v.cls).glyph, 0 }; txtC(g, (int)r.x + 22, (int)r.y + 14, 15, C(12, 20, 16));
        txt(cls(v.cls).name, (int)r.x + 42, (int)r.y + 5, 16, C_INK);
        bool hasAbil = cls(v.cls).abil != ABIL_NONE;
        txt("Lv." + std::to_string(v.level) + (hasAbil ? "   " + std::string(abilNameRanked(cls(v.cls).abil, v.abilRank)) : std::string()),
            (int)r.x + 42, (int)r.y + 26, 11, C_SELECT);

        auto btn = [&](Rectangle b, const std::string& top, const std::string& sub, bool afford, bool maxed, int kind) {
            bool hov = afford && CheckCollisionPointRec(GetMousePosition(), b);
            DrawRectangleRounded(b, 0.3f, 5, hov ? C_PANEL2 : C(30, 38, 50));
            DrawRectangleRoundedLinesEx(b, 0.3f, 5, 1.1f, Fade(maxed ? C_LINE : afford ? C_SELECT : C_LINE, 0.8f));
            txtC(top, (int)(b.x + b.width / 2), (int)b.y + 4, 12, maxed ? C_INK_DIM : afford ? C_INK : C_INK_DIM);
            if (!sub.empty()) txtC(sub, (int)(b.x + b.width / 2), (int)b.y + 18, 11, afford ? C_SELECT : C_INK_DIM);
            if (afford) G.baseHit.push_back({ b, kind, (int)i });
        };
        { int ucost = upgradeCost(v.level); bool maxed = v.level >= 5; bool afford = !maxed && G.req >= ucost;
          Rectangle b = { r.x + colW - 238, r.y + 6, 110, 33 };
          btn(b, maxed ? "LEVEL MAX" : "LEVEL UP", maxed ? "" : std::to_string(ucost), afford, maxed, 1); }
        if (hasAbil) { int acost = abilUpCost(v.abilRank); bool maxed = v.abilRank >= 3; bool afford = !maxed && G.req >= acost;
          Rectangle b = { r.x + colW - 120, r.y + 6, 112, 33 };
          btn(b, maxed ? "ABIL MAX" : "ABILITY UP", maxed ? "" : std::to_string(acost), afford, maxed, 3); }
    }
    if (G.roster.empty()) txtC("(no units — recruit some!)", rx + colW / 2, y0 + 20, 14, C_INK_DIM);

    // deploy
    Rectangle dep = { (float)cx - 150, (float)(WIN_H - 96), 300, 54 };
    bool hov = CheckCollisionPointRec(GetMousePosition(), dep);
    DrawRectangleRounded(dep, 0.3f, 6, hov ? C_PLAYER : C(28, 44, 36));
    DrawRectangleRoundedLinesEx(dep, 0.3f, 6, 2, Fade(C_PLAYER, 0.9f));
    txtC("DEPLOY TO THE FRONT", cx, (int)dep.y + 12, 22, hov ? C(12, 20, 16) : C_INK);
    txtC("[ ENTER ]", cx, (int)dep.y + 36, 12, Fade(hov ? C(12, 20, 16) : C_INK, 0.75f));
    G.baseHit.push_back({ dep, 2, 0 });
}

// ---- combo meter ----------------------------------------------------------
static void drawComboMeter() {
    if (G.combo < 2 || G.screen != SC_PLAY) return;
    int cx = PANEL_X / 2, y = VIEW_Y0 + 14;
    float sc = 1.f + 0.06f * sinf(G.time * 12.f);
    int fs = (int)((28 + std::min(G.combo, 10) * 2) * sc);
    txtCSh("COMBO  x" + std::to_string(G.combo), cx, y, fs, C_SELECT);
    int bw = 170, bx = cx - bw / 2, by = y + fs + 6;
    DrawRectangleRounded({ (float)bx, (float)by, (float)bw, 6 }, 0.5f, 6, Fade(C(0, 0, 0), 0.5f));
    DrawRectangleRounded({ (float)bx, (float)by, bw * Clamp(G.comboT / 4.5f, 0.f, 1.f), 6 }, 0.5f, 6, C_SELECT);
    if (G.combo >= 4) txtCSh("chained kills - keep it going!", cx, by + 10, 12, Fade(C_HEAL, 0.9f));
}

// ---- screen flash (big explosions) ---------------------------------------
static void drawScreenFlash() {
    if (G.flash <= 0.001f) return;
    DrawRectangle(0, 0, PANEL_X, WIN_H, Fade(C(255, 255, 255), std::min(0.5f, G.flash)));
}

// ---- minimap (the board is far bigger than the viewport) ------------------
static void drawMinimap() {
    if (G.screen != SC_PLAY) { G.uiMinimap = { 0, 0, 0, 0 }; return; }
    int mw = 178, mh = (int)(mw * (BOARD_H / BOARD_W)); if (mh > 132) mh = 132;
    int mx = VIEW_X0 + 12, my = VIEW_Y1 - mh - 12;
    Rectangle box = { (float)mx, (float)my, (float)mw, (float)mh };
    G.uiMinimap = box;
    DrawRectangleRounded(box, 0.08f, 6, Fade(C(10, 14, 20), 0.84f));
    DrawRectangleRoundedLinesEx(box, 0.08f, 6, 1.2f, Fade(C_LINE, 0.9f));
    auto toMap = [&](float wx, float wy) -> Vector2 {
        float u = (wx - ORIGIN_X) / BOARD_W, v = (wy - ORIGIN_Y) / BOARD_H;
        return { mx + Clamp(u, 0.f, 1.f) * mw, my + Clamp(v, 0.f, 1.f) * mh };
    };
    const Mission& M = missionDef(G.mission);
    if ((M.type == OBJ_REACH || M.type == OBJ_CAPTURE) && inBounds(M.objTile.x, M.objTile.y)) {
        Vector2 w = tileWorld(M.objTile.x, M.objTile.y), pm = toMap(w.x, w.y);
        DrawCircleV(pm, 3.4f + pulse(3), C_SELECT);
    }
    for (auto& u : G.units) if (u.alive()) {
        Vector2 w = tileWorld(u.x, u.y), pm = toMap(w.x, w.y);
        DrawCircleV(pm, u.cls == U_WARLORD ? 3.2f : 2.0f, u.team == 0 ? C_PLAYER : C_ENEMY);
    }
    Vector2 tl = toMap(VIEW_X0 - gCam.x, VIEW_Y0 - gCam.y), br = toMap(VIEW_X1 - gCam.x, VIEW_Y1 - gCam.y);
    DrawRectangleLinesEx({ tl.x, tl.y, br.x - tl.x, br.y - tl.y }, 1.2f, Fade(C_INK, 0.8f));
    txt("MAP  ·  click to pan", mx + 6, my - 15, 10, Fade(C_INK_DIM, 0.85f));
}

// ---- top-level dispatch ---------------------------------------------------
void renderInit() {
    texInfantry = loadEmbeddedTex(asset_infantry_png, asset_infantry_png_len);
    texMech     = loadEmbeddedTex(asset_mech_png,     asset_mech_png_len);
    texGrass    = loadEmbeddedTex(asset_grass_png,    asset_grass_png_len);
    texForest   = loadEmbeddedTex(asset_forest_png,   asset_forest_png_len);
    spritesReady = texInfantry.id && texMech.id && texGrass.id && texForest.id;
}

void drawFrame() {
    ClearBackground(C_BG0);
    if (G.screen == SC_TITLE) { drawTitle(); return; }
    if (G.screen == SC_BASE)  { drawBase(); return; }
    if (G.screen == SC_BRIEF) { drawBrief(); return; }

    // in-play world always drawn as the backdrop for win/lose too
    DrawRectangleGradientV(0, 0, PANEL_X, WIN_H, C_BG0, C_BG1);
    drawBoard();
    drawScreenFlash();
    drawTopBar();
    drawPanel();
    drawActionBar();
    drawHoverInfo();
    drawMinimap();
    drawComboMeter();
    drawPhaseBanner();

    if (G.screen == SC_WIN)     drawEndCard("SECTOR CLEARED", C_PLAYER, "Mission " + std::to_string(G.mission + 1) + " complete.", "PRESS  ENTER  -  TO HEADQUARTERS");
    if (G.screen == SC_LOSE)    drawEndCard("LINE BROKEN", C_ENEMY, "Your regiment is spent.", "PRESS  ENTER  -  RETRY MISSION");
    if (G.screen == SC_VICTORY) drawEndCard("VICTORY", C_SELECT, "The command tank is destroyed. The war is won.", "PRESS  ENTER  -  NEW CAMPAIGN");
}
