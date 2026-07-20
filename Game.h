#pragma once

#include <vector>
#include <SDL.h>

struct Unit {
    int x, y;
    int hp;
    int team; // 0 = player, 1 = enemy
    int move; // movement range
};

class Game {
public:
    Game();
    ~Game();
    bool init();
    void run();

private:
    void handleEvents();
    void update();
    void render();
    void cleanup();
    void nextTurn();
    std::vector<std::pair<int,int>> findPath(int sx, int sy, int gx, int gy);
    void computeReachable(int ux, int uy, int range);

    SDL_Window* window;
    SDL_Renderer* renderer;
    bool running;

    static const int GRID_W = 10;
    static const int GRID_H = 8;
    static const int TILE = 64;

    int cursorX, cursorY;
    int selectedIdx; // index into units or -1
    int currentTeam; // whose turn
    std::vector<Unit> units;
    Uint32 lastAITick;
    std::vector<std::vector<int>> reachableGrid; // 0 = not reachable, >0 = cost
};
