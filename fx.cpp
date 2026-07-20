// ============================================================================
//  fx.cpp — cosmetic layer: particles, tracers, muzzle flashes, floating text
//  Purely visual; carries no game logic.
// ============================================================================
#include "game.h"
#include "raymath.h"
#include <cmath>
#include <cstdlib>
#include <algorithm>

namespace {

struct Particle { Vector2 p, v; float life, maxLife, size; Color col; int kind; }; // kind:0 dot 1 spark 2 smoke
struct Floater  { Vector2 p; std::string s; Color col; float life, maxLife, rise, size; };
struct Tracer   { Vector2 a, b; Color col; float life, maxLife; };
struct RingFx   { Vector2 p; Color col; float r0, r1, life, maxLife; };

std::vector<Particle> parts;
std::vector<Floater>  floats;
std::vector<Tracer>   tracers;
std::vector<RingFx>   rings;

float frand(float a, float b) { return a + (b - a) * (float)rand() / (float)RAND_MAX; }

} // namespace

void fxInit()  { parts.clear(); floats.clear(); tracers.clear(); rings.clear(); }
void fxClear() { fxInit(); }

void fxSpark(Vector2 p, Color col, int n, float spd) {
    for (int i = 0; i < n; i++) {
        float a = frand(0, 2 * PI), s = frand(0.35f, 1.0f) * spd;
        Particle pt;
        pt.p = p; pt.v = { cosf(a) * s, sinf(a) * s - frand(10, 60) };
        pt.maxLife = pt.life = frand(0.25f, 0.6f);
        pt.size = frand(1.6f, 3.4f); pt.col = col; pt.kind = 1;
        parts.push_back(pt);
    }
}

void fxFloater(Vector2 p, const std::string& s, Color col, float rise, float size) {
    Floater f; f.p = p; f.s = s; f.col = col; f.maxLife = f.life = 1.05f; f.rise = rise; f.size = size;
    floats.push_back(f);
}

void fxTracer(Vector2 a, Vector2 b, Color col) {
    Tracer t; t.a = a; t.b = b; t.col = col; t.maxLife = t.life = 0.16f; tracers.push_back(t);
}

void fxMuzzle(Vector2 p, Vector2 dir, Color col) {
    Vector2 d = Vector2Normalize(dir);
    for (int i = 0; i < 10; i++) {
        float spread = frand(-0.5f, 0.5f);
        Vector2 vv = { d.x * cosf(spread) - d.y * sinf(spread), d.x * sinf(spread) + d.y * cosf(spread) };
        Particle pt;
        pt.p = { p.x + d.x * 10, p.y + d.y * 10 };
        pt.v = { vv.x * frand(120, 300), vv.y * frand(120, 300) };
        pt.maxLife = pt.life = frand(0.12f, 0.26f);
        pt.size = frand(2.0f, 4.0f); pt.col = col; pt.kind = 0;
        parts.push_back(pt);
    }
}

void fxRing(Vector2 p, Color col, float r0, float r1, float life) {
    RingFx r; r.p = p; r.col = col; r.r0 = r0; r.r1 = r1; r.maxLife = r.life = life; rings.push_back(r);
}

// a big, layered explosion: white core flash, shock rings, fireball sparks, debris & smoke.
void fxBigBoom(Vector2 p, float scale, Color core) {
    G.flash  = std::max(G.flash, std::min(0.6f, 0.30f * scale));
    G.shake  = std::max(G.shake, 14.f * scale);
    G.hitstop = std::max(G.hitstop, 0.11f);
    fxRing(p, C(255, 255, 255), 4, 34 * scale, 0.18f);        // flash core
    fxRing(p, core, 8, 88 * scale, 0.5f);                     // fireball shock
    fxRing(p, C(255, 220, 160), 6, 60 * scale, 0.4f);         // inner shock
    fxSpark(p, core, (int)(48 * scale), 440);                 // fireball
    fxSpark(p, C(255, 244, 210), (int)(22 * scale), 260);     // hot flecks
    for (int i = 0; i < (int)(10 * scale); i++) {             // dark debris
        float a = frand(0, 2 * PI), s = frand(0.4f, 1.f) * 300;
        Particle pt; pt.p = p; pt.v = { cosf(a) * s, sinf(a) * s - frand(40, 120) };
        pt.maxLife = pt.life = frand(0.4f, 0.9f); pt.size = frand(2.0f, 4.0f); pt.col = C(40, 34, 30); pt.kind = 1;
        parts.push_back(pt);
    }
    for (int i = 0; i < (int)(8 * scale); i++) {              // smoke plume
        float a = frand(0, 2 * PI), s = frand(0, 1.f) * 60 * scale;
        Particle pt; pt.p = { p.x + cosf(a) * 6, p.y + sinf(a) * 4 }; pt.v = { cosf(a) * s, sinf(a) * s - 20 };
        pt.maxLife = pt.life = frand(0.7f, 1.5f); pt.size = frand(9.f, 16.f) * scale;
        float g = frand(0.28f, 0.42f); pt.col = C((unsigned char)(60 * g / 0.35f), (unsigned char)(56 * g / 0.35f), (unsigned char)(52 * g / 0.35f)); pt.kind = 2;
        parts.push_back(pt);
    }
}

void fxUpdate(float dt) {
    for (auto& pt : parts) {
        pt.life -= dt;
        if (pt.kind == 2) {                                // smoke drifts up and slows hard
            pt.v.y -= 26 * dt;
            pt.v.x *= (1 - 1.4f * dt); pt.v.y *= (1 - 1.4f * dt);
        } else {
            pt.v.y += 320 * dt * (pt.kind == 1 ? 1.f : 0.2f); // gravity on sparks
            pt.v.x *= (1 - 2.2f * dt); pt.v.y *= (1 - 1.2f * dt);
        }
        pt.p.x += pt.v.x * dt; pt.p.y += pt.v.y * dt;
    }
    for (auto& f : floats) { f.life -= dt; f.p.y -= f.rise * dt; }
    for (auto& t : tracers) t.life -= dt;
    for (auto& r : rings)   r.life -= dt;
    auto dead = [](auto& v) { v.erase(std::remove_if(v.begin(), v.end(), [](const auto& e) { return e.life <= 0; }), v.end()); };
    dead(parts); dead(floats); dead(tracers); dead(rings);
}

void fxDraw() {
    for (auto& r : rings) {
        float k = 1 - r.life / r.maxLife;
        float rad = r.r0 + (r.r1 - r.r0) * k;
        DrawRing(r.p, rad - 2.5f, rad, 0, 360, 48, Fade(r.col, (1 - k) * 0.7f));
    }
    for (auto& t : tracers) {
        float a = t.life / t.maxLife;
        DrawLineEx(t.a, t.b, 3.5f * a + 0.5f, Fade(t.col, a));
        DrawLineEx(t.a, t.b, 1.2f, Fade(C(255, 255, 255), a));
    }
    for (auto& pt : parts) {
        float a = pt.life / pt.maxLife;
        if (pt.kind == 2) DrawCircleV(pt.p, pt.size * (1.4f - a), Fade(pt.col, a * 0.5f));   // smoke: grows as it fades
        else if (pt.kind == 1) DrawCircleV(pt.p, pt.size * a, Fade(pt.col, a));
        else              DrawRectangleV({ pt.p.x - pt.size / 2, pt.p.y - pt.size / 2 }, { pt.size, pt.size }, Fade(pt.col, a));
    }
    for (auto& f : floats) {
        float a = f.life / f.maxLife;
        float pop = f.life > f.maxLife - 0.12f ? 1.15f : 1.0f;
        int fs = (int)(f.size * pop);
        int w = MeasureText(f.s.c_str(), fs);
        DrawText(f.s.c_str(), (int)(f.p.x - w / 2 + 1), (int)(f.p.y + 1), fs, Fade(C(0, 0, 0), a * 0.6f));
        DrawText(f.s.c_str(), (int)(f.p.x - w / 2),     (int)f.p.y,       fs, Fade(f.col, a));
    }
}
