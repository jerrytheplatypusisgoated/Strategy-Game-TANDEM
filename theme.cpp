// ============================================================================
//  theme.cpp — the "punk" visual aesthetics. Each rewrites the runtime palette
//  (the C_* colours in game.h) so the whole game reskins live.
// ============================================================================
#include "game.h"

namespace {
struct Theme {
    const char* name; const char* tag;
    Color bg0, bg1, panel, panel2, line, ink, inkDim;
    Color player, playerD, enemy, enemyD;
    Color move, attack, select, overwatch, heal;
    Color terr[6];   // plains, forest, hill, water, road, rubble
};

const Theme THEMES[TH_COUNT] = {
    // ---- GREAT WAR — the WWI Western Front: mud, khaki & field-grey ----
    { "GREAT WAR", "The Western Front, 1914-1918.",
      C(30,28,23), C(17,16,12), C(33,31,26), C(48,45,38), C(70,64,52), C(230,224,206), C(154,146,124),
      C(158,164,98), C(92,98,52), C(150,160,168), C(78,90,102),      // Allied khaki  vs  German field-grey
      C(118,152,176), C(196,92,68), C(224,190,110), C(176,166,126), C(150,196,150),
      { C(84,80,52), C(52,62,42), C(102,90,62), C(72,82,84), C(102,92,68), C(88,80,62) } }, // mud, wood, earthworks, flooded, track, craters

    // ---- DIESELPUNK — oil, olive drab, rust & brass ----
    { "DIESELPUNK", "Oil, iron and olive drab.",
      C(26,24,20), C(14,12,9), C(32,29,24), C(46,41,33), C(66,58,46), C(230,222,204), C(156,144,120),
      C(140,158,86), C(74,90,44), C(206,102,54), C(132,58,32),
      C(120,150,175), C(224,120,72), C(232,192,96), C(198,150,110), C(150,200,150),
      { C(66,64,46), C(46,58,38), C(94,84,56), C(52,68,84), C(88,80,60), C(74,68,58) } },

    // ---- STEAMPUNK — Victorian brass, copper and sepia ----
    { "STEAMPUNK", "Brass, copper and steam.",
      C(34,26,18), C(19,14,9), C(42,32,22), C(58,44,30), C(90,68,44), C(242,226,198), C(182,154,118),
      C(96,168,162), C(48,96,92), C(206,116,58), C(134,66,32),
      C(150,180,170), C(214,128,60), C(228,182,92), C(196,158,120), C(150,210,180),
      { C(80,68,46), C(60,68,42), C(108,90,56), C(62,82,88), C(104,86,56), C(90,78,58) } },

    // ---- SOLARPUNK — sunlit, verdant, optimistic ----
    { "SOLARPUNK", "Sunlight, leaves and hope.",
      C(24,42,38), C(14,28,25), C(24,44,39), C(34,58,51), C(58,92,80), C(234,246,232), C(150,186,164),
      C(96,214,150), C(42,134,92), C(238,146,72), C(150,84,38),
      C(96,196,206), C(240,164,74), C(250,222,120), C(150,224,200), C(120,236,170),
      { C(72,124,74), C(46,100,60), C(124,156,92), C(72,156,152), C(154,144,98), C(112,126,98) } },

    // ---- CYBERPUNK — neon on wet midnight concrete ----
    { "CYBERPUNK", "Neon rain on black glass.",
      C(15,13,26), C(7,6,15), C(19,17,34), C(30,26,52), C(64,52,96), C(233,237,255), C(150,150,196),
      C(58,232,224), C(22,124,124), C(244,60,152), C(150,30,92),
      C(80,168,255), C(255,64,140), C(250,232,86), C(190,120,255), C(90,240,210),
      { C(30,32,52), C(26,44,56), C(56,50,82), C(28,58,120), C(60,58,90), C(52,50,76) } },

    // ---- AETHERPUNK — arcane crystal, violet aether ----
    { "AETHERPUNK", "Arcane crystal and violet aether.",
      C(24,20,40), C(13,10,25), C(28,23,47), C(41,33,64), C(78,62,112), C(236,230,255), C(170,158,206),
      C(140,202,255), C(66,110,172), C(206,96,224), C(122,44,142),
      C(126,150,255), C(214,112,232), C(184,242,222), C(196,150,255), C(150,232,210),
      { C(48,46,76), C(46,58,82), C(78,68,108), C(58,80,152), C(88,76,122), C(68,62,98) } },
};
} // namespace

int         themeCount() { return TH_COUNT; }
const char* themeName(int t) { return THEMES[(t % TH_COUNT + TH_COUNT) % TH_COUNT].name; }
const char* themeTagline(int t) { return THEMES[(t % TH_COUNT + TH_COUNT) % TH_COUNT].tag; }

void applyTheme(int t) {
    const Theme& h = THEMES[(t % TH_COUNT + TH_COUNT) % TH_COUNT];
    C_BG0 = h.bg0; C_BG1 = h.bg1; C_PANEL = h.panel; C_PANEL2 = h.panel2; C_LINE = h.line;
    C_INK = h.ink; C_INK_DIM = h.inkDim;
    C_PLAYER = h.player; C_PLAYER_D = h.playerD; C_ENEMY = h.enemy; C_ENEMY_D = h.enemyD;
    C_MOVE = h.move; C_ATTACK = h.attack; C_SELECT = h.select; C_OVERWATCH = h.overwatch; C_HEAL = h.heal;
    for (int i = 0; i < 6; i++) C_TERR[i] = h.terr[i];
}
