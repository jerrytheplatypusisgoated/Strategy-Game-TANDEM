// ============================================================================
//  audio.cpp — all sound effects synthesised procedurally at startup.
//  No audio files: every click, gunshot, tank boom and chime is generated
//  as a PCM waveform in code, so the .app stays a single self-contained binary.
// ============================================================================
#include "game.h"
#include <vector>
#include <cmath>
#include <cstdlib>

namespace {
const int SR = 44100;
Sound snds[SFX_COUNT];
bool  ready = false;

float rnd() { return rand() / (float)RAND_MAX * 2.f - 1.f; }
std::vector<float> buf(float dur) { return std::vector<float>((int)(dur * SR), 0.f); }

// a swept, optionally-harmonic tone with exponential decay
void tone(std::vector<float>& b, float f0, float f1, float t0, float dur, float amp, float decay, int harm = 1) {
    int n = (int)b.size(), i0 = (int)(t0 * SR), i1 = std::min(n, (int)((t0 + dur) * SR));
    for (int i = i0; i < i1; i++) {
        float t = (i - i0) / (float)SR, env = expf(-t * decay);
        if (t < 0.003f) env *= t / 0.003f;               // tiny attack ramp kills clicks
        float f = f0 + (f1 - f0) * (t / dur), v = 0;
        for (int h = 1; h <= harm; h++) v += sinf(2 * PI * f * h * t) / h;
        b[i] += amp * env * v;
    }
}
// filtered noise burst (lp 0..1 = amount of low-pass smoothing)
void noise(std::vector<float>& b, float t0, float dur, float amp, float decay, float lp = 0.f) {
    int n = (int)b.size(), i0 = (int)(t0 * SR), i1 = std::min(n, (int)((t0 + dur) * SR));
    float prev = 0;
    for (int i = i0; i < i1; i++) {
        float t = (i - i0) / (float)SR, env = expf(-t * decay);
        if (t < 0.002f) env *= t / 0.002f;
        float w = rnd(); if (lp > 0) { prev += (w - prev) * (1 - lp); w = prev; }
        b[i] += amp * env * w;
    }
}
Sound bake(std::vector<float>& b) {
    int n = (int)b.size();
    std::vector<short> d(n);
    for (int i = 0; i < n; i++) { float v = tanhf(b[i] * 1.15f); d[i] = (short)(v * 30000); }
    Wave w{}; w.frameCount = (unsigned)n; w.sampleRate = SR; w.sampleSize = 16; w.channels = 1; w.data = d.data();
    return LoadSoundFromWave(w);
}
} // namespace

void audioInit() {
    InitAudioDevice();
    if (!IsAudioDeviceReady()) { ready = false; return; }
    SetMasterVolume(0.72f);

    { auto b = buf(0.08f); tone(b, 540, 540, 0, .07f, .26f, 40, 2); tone(b, 810, 810, 0, .05f, .10f, 55); snds[SFX_SELECT] = bake(b); }
    { auto b = buf(0.07f); tone(b, 380, 300, 0, .06f, .22f, 30, 2); snds[SFX_UI] = bake(b); }
    { auto b = buf(0.16f); noise(b, 0, .14f, .16f, 14, .18f); tone(b, 170, 120, 0, .10f, .05f, 20); snds[SFX_MOVE] = bake(b); }
    { auto b = buf(0.42f); tone(b, 70, 55, 0, .40f, .48f, 4, 3); noise(b, 0, .40f, .12f, 5, .22f);
      for (int k = 0; k < 4; k++) noise(b, k * 0.095f, .03f, .13f, 45, .4f); snds[SFX_TREAD] = bake(b); }
    { auto b = buf(0.12f); noise(b, 0, .10f, .70f, 46, 0); noise(b, 0, .02f, .5f, 120, 0); tone(b, 220, 80, 0, .05f, .35f, 40); snds[SFX_SHOT] = bake(b); }
    { auto b = buf(0.34f); tone(b, 145, 44, 0, .30f, .80f, 7, 2); noise(b, 0, .18f, .5f, 16, .1f); noise(b, 0, .03f, .6f, 80, 0); snds[SFX_CANNON] = bake(b); }
    { auto b = buf(0.12f); noise(b, 0, .09f, .40f, 30, .2f); tone(b, 180, 120, 0, .08f, .32f, 26); snds[SFX_HIT] = bake(b); }
    { auto b = buf(0.72f); noise(b, 0, .66f, .80f, 6, .28f); tone(b, 62, 34, 0, .5f, .65f, 5, 2); noise(b, 0, .04f, .8f, 60, 0); snds[SFX_EXPLODE] = bake(b); }
    { auto b = buf(0.36f); tone(b, 660, 660, 0, .18f, .28f, 6, 2); tone(b, 880, 880, .12f, .22f, .26f, 6, 2); snds[SFX_HEAL] = bake(b); }
    { auto b = buf(0.48f); float nf[4] = { 523, 659, 784, 1047 }; for (int i = 0; i < 4; i++) tone(b, nf[i], nf[i], i * .09f, .14f, .24f, 7, 2); snds[SFX_LEVEL] = bake(b); }
    { auto b = buf(0.18f); noise(b, 0, .03f, .40f, 60, 0); noise(b, .06f, .03f, .34f, 60, 0); tone(b, 300, 300, 0, .05f, .10f, 30); snds[SFX_OVERWATCH] = bake(b); }
    { auto b = buf(0.12f); noise(b, 0, .10f, .12f, 20, .02f); snds[SFX_MISS] = bake(b); }
    { auto b = buf(0.95f); float nf[4] = { 523, 659, 784, 1047 }; for (int i = 0; i < 4; i++) tone(b, nf[i], nf[i], i * .11f, .6f, .20f, 3); tone(b, 262, 262, .44f, .5f, .16f, 4); snds[SFX_WIN] = bake(b); }
    { auto b = buf(0.85f); float nf[3] = { 392, 330, 247 }; for (int i = 0; i < 3; i++) tone(b, nf[i], nf[i] * .98f, i * .22f, .30f, .24f, 3); snds[SFX_LOSE] = bake(b); }
    { auto b = buf(0.32f); tone(b, 700, 1050, 0, .12f, .26f, 8, 2); tone(b, 1050, 1500, .08f, .16f, .22f, 8, 2); tone(b, 1500, 1500, .16f, .10f, .14f, 6); snds[SFX_COMBO] = bake(b); }
    { auto b = buf(1.00f); tone(b, 52, 24, 0, .78f, .85f, 4, 2); noise(b, 0, .85f, .9f, 5, .3f); noise(b, 0, .05f, .95f, 50, 0); tone(b, 120, 40, 0, .12f, .4f, 30); snds[SFX_BIGBOOM] = bake(b); }

    const float vol[SFX_COUNT] = {
        /*SELECT*/.5f, /*MOVE*/.55f, /*TREAD*/.85f, /*SHOT*/.7f, /*CANNON*/.95f, /*HIT*/.7f,
        /*EXPLODE*/1.f, /*HEAL*/.6f, /*LEVEL*/.7f, /*OVERWATCH*/.6f, /*MISS*/.4f,
        /*WIN*/.9f, /*LOSE*/.8f, /*UI*/.45f, /*COMBO*/.7f, /*BIGBOOM*/1.f };
    for (int i = 0; i < SFX_COUNT; i++) SetSoundVolume(snds[i], vol[i]);
    ready = true;
}

void audioClose() {
    if (!ready) { if (IsAudioDeviceReady()) CloseAudioDevice(); return; }
    for (int i = 0; i < SFX_COUNT; i++) UnloadSound(snds[i]);
    CloseAudioDevice();
    ready = false;
}

void sfx(int id) {
    if (!ready || id < 0 || id >= SFX_COUNT) return;
    PlaySound(snds[id]);
}
