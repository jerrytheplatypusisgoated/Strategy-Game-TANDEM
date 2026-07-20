#include "Game.h"
#include <SDL.h>
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <cmath>
#include <iostream>
#include <queue>
#include <unordered_map>

Game::Game()
    : window(nullptr), renderer(nullptr), running(false), cursorX(0), cursorY(0), selectedIdx(-1), currentTeam(0), lastAITick(0)
{
    std::srand((unsigned)std::time(nullptr));
    reachableGrid.assign(GRID_H, std::vector<int>(GRID_W, 0));
}

Game::~Game() { cleanup(); }

bool Game::init() {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) return false;
    window = SDL_CreateWindow("Military Strategy", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              GRID_W * TILE, GRID_H * TILE, 0);
    if (!window) return false;
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) return false;

    units.clear();
    units.push_back({1, 1, 12, 0, 3});
    units.push_back({2, 2, 12, 0, 3});
    units.push_back({7, 6, 10, 1, 3});
    units.push_back({8, 5, 10, 1, 3});

    running = true;
    return true;
}

static int manhattan(int ax, int ay, int bx, int by) {
    return abs(ax - bx) + abs(ay - by);
}

static bool inBounds(int x, int y) {
    return x >= 0 && y >= 0 && x < Game::GRID_W && y < Game::GRID_H;
}

bool occupiedAt(const std::vector<Unit>& units, int x, int y, int ignoreIdx = -1) {
    for (size_t i = 0; i < units.size(); ++i) {
        if ((int)i == ignoreIdx) continue;
        if (units[i].hp > 0 && units[i].x == x && units[i].y == y) return true;
    }
    return false;
}

std::vector<std::pair<int,int>> Game::findPath(int sx, int sy, int gx, int gy) {
    using Node = std::pair<int,int>;
    struct PQItem { int f; int g; Node p; };
    struct Cmp { bool operator()(PQItem const& a, PQItem const& b) const { return a.f > b.f; } };
    std::priority_queue<PQItem, std::vector<PQItem>, Cmp> open;
    std::unordered_map<int,int> gscore;
    std::unordered_map<int,int> cameFrom;
    auto key = [](int x,int y){ return (y<<8) | x; };

    open.push({manhattan(sx,sy,gx,gy), 0, {sx,sy}});
    gscore[key(sx,sy)] = 0;

    const int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
    while (!open.empty()) {
        auto cur = open.top(); open.pop();
        int x = cur.p.first, y = cur.p.second;
        if (x==gx && y==gy) {
            std::vector<std::pair<int,int>> path;
            int k = key(x,y);
            while (gscore.find(k) != gscore.end()) {
                int cx = k & 0xFF;
                int cy = (k >> 8) & 0xFF;
                path.push_back({cx,cy});
                if (cx==sx && cy==sy) break;
                k = cameFrom[k];
            }
            std::reverse(path.begin(), path.end());
            return path;
        }
        for (auto &d: dirs) {
            int nx = x + d[0], ny = y + d[1];
            if (!inBounds(nx,ny)) continue;
            if (!(nx==gx && ny==gy) && occupiedAt(units, nx, ny, -1)) continue;
            int tentative = cur.g + 1;
            int nk = key(nx,ny);
            if (!gscore.count(nk) || tentative < gscore[nk]) {
                gscore[nk] = tentative;
                cameFrom[nk] = key(x,y);
                int f = tentative + manhattan(nx,ny,gx,gy);
                open.push({f, tentative, {nx,ny}});
            }
        }
    }
    return {};
}

void Game::computeReachable(int ux, int uy, int range) {
    for (int y=0;y<GRID_H;++y) for (int x=0;x<GRID_W;++x) reachableGrid[y][x] = 0;
    std::queue<std::tuple<int,int,int>> q;
    q.push({ux,uy,0});
    reachableGrid[uy][ux] = 1;
    const int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
    while (!q.empty()) {
        auto [x,y,c] = q.front(); q.pop();
        if (c >= range) continue;
        for (auto &d: dirs) {
            int nx = x + d[0], ny = y + d[1];
            if (!inBounds(nx,ny)) continue;
            if (reachableGrid[ny][nx]) continue;
            if (occupiedAt(units, nx, ny, selectedIdx)) {
                reachableGrid[ny][nx] = c+1+1;
                continue;
            }
            reachableGrid[ny][nx] = c + 1 + 1;
            q.push({nx,ny,c+1});
        }
    }
}

void Game::handleEvents() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) running = false;
        else if (e.type == SDL_KEYDOWN) {
            SDL_Keycode k = e.key.keysym.sym;
            if (k == SDLK_ESCAPE) running = false;
            else if (k == SDLK_LEFT) cursorX = std::max(0, cursorX - 1);
            else if (k == SDLK_RIGHT) cursorX = std::min(GRID_W - 1, cursorX + 1);
            else if (k == SDLK_UP) cursorY = std::max(0, cursorY - 1);
            else if (k == SDLK_DOWN) cursorY = std::min(GRID_H - 1, cursorY + 1);
            else if (k == SDLK_SPACE) { nextTurn(); }
            else if (k == SDLK_RETURN) {
                int tx = cursorX, ty = cursorY;
                int idxAt = -1;
                for (size_t i = 0; i < units.size(); ++i) {
                    if (units[i].x == tx && units[i].y == ty && units[i].hp > 0) { idxAt = (int)i; break; }
                }
                if (selectedIdx == -1) {
                    if (idxAt != -1 && units[idxAt].team == currentTeam) {
                        selectedIdx = idxAt;
                        computeReachable(units[selectedIdx].x, units[selectedIdx].y, units[selectedIdx].move);
                    }
                } else {
                    if (idxAt != -1 && units[idxAt].team != units[selectedIdx].team) {
                        units[idxAt].hp -= 5;
                        if (units[idxAt].hp <= 0) units[idxAt].hp = 0;
                        selectedIdx = -1;
                    } else {
                        bool occupied = false;
                        for (auto &u : units) if (&u != &units[selectedIdx] && u.x == tx && u.y == ty && u.hp>0) occupied = true;
                        if (!occupied) {
                            auto path = findPath(units[selectedIdx].x, units[selectedIdx].y, tx, ty);
                            if (!path.empty()) {
                                int steps = std::min((int)path.size()-1, units[selectedIdx].move);
                                units[selectedIdx].x = path[steps].first;
                                units[selectedIdx].y = path[steps].second;
                            }
                        }
                        selectedIdx = -1;
                    }
                }
            }
        } else if (e.type == SDL_MOUSEBUTTONDOWN) {
            int mx = e.button.x, my = e.button.y;
            int tx = mx / TILE, ty = my / TILE;
            cursorX = tx; cursorY = ty;
            int idxAt = -1;
            for (size_t i = 0; i < units.size(); ++i) {
                if (units[i].x == tx && units[i].y == ty && units[i].hp > 0) { idxAt = (int)i; break; }
            }
            if (selectedIdx == -1) {
                if (idxAt != -1 && units[idxAt].team == currentTeam) {
                    selectedIdx = idxAt;
                    computeReachable(units[selectedIdx].x, units[selectedIdx].y, units[selectedIdx].move);
                }
            } else {
                if (idxAt != -1 && units[idxAt].team != units[selectedIdx].team) {
                    if (manhattan(units[selectedIdx].x, units[selectedIdx].y, tx, ty) == 1) {
                        units[idxAt].hp -= 6;
                        if (units[idxAt].hp <= 0) units[idxAt].hp = 0;
                    }
                    selectedIdx = -1;
                } else {
                    if (inBounds(tx,ty) && reachableGrid[ty][tx] > 0) {
                        auto path = findPath(units[selectedIdx].x, units[selectedIdx].y, tx, ty);
                        if (!path.empty()) {
                            int steps = std::min((int)path.size()-1, units[selectedIdx].move);
                            units[selectedIdx].x = path[steps].first;
                            units[selectedIdx].y = path[steps].second;
                        }
                    }
                    selectedIdx = -1;
                }
            }
        }
    }
}

void Game::update() {
    bool havePlayer = false, haveEnemy = false;
    for (auto &u : units) {
        if (u.hp > 0) { if (u.team == 0) havePlayer = true; else haveEnemy = true; }
    }
    if (!havePlayer || !haveEnemy) running = false;

    if (currentTeam == 1) {
        Uint32 now = SDL_GetTicks();
        if (now - lastAITick < 300) return;
        lastAITick = now;
        for (size_t i = 0; i < units.size(); ++i) {
            Unit &u = units[i];
            if (u.team != 1 || u.hp<=0) continue;
            int bestIdx = -1, bestDist = 1e9;
            for (size_t j = 0; j < units.size(); ++j) {
                if (units[j].team == 0 && units[j].hp>0) {
                    int d = manhattan(u.x,u.y,units[j].x,units[j].y);
                    if (d < bestDist) { bestDist = d; bestIdx = (int)j; }
                }
            }
            if (bestIdx == -1) continue;
            if (bestDist == 1) {
                units[bestIdx].hp -= 5;
                if (units[bestIdx].hp <= 0) units[bestIdx].hp = 0;
            } else {
                auto path = findPath(u.x,u.y, units[bestIdx].x, units[bestIdx].y);
                if (path.size() > 1) {
                    int steps = std::min(u.move, (int)path.size()-1);
                    u.x = path[steps].first;
                    u.y = path[steps].second;
                }
            }
            break;
        }
        nextTurn();
    }
}

void Game::render() {
    SDL_SetRenderDrawColor(renderer, 30, 30, 30, 255);
    SDL_RenderClear(renderer);

    for (int y = 0; y < GRID_H; ++y) {
        for (int x = 0; x < GRID_W; ++x) {
            SDL_Rect r{ x * TILE, y * TILE, TILE - 2, TILE - 2 };
            SDL_SetRenderDrawColor(renderer, 50, 50, 60, 255);
            SDL_RenderFillRect(renderer, &r);
        }
    }

    if (selectedIdx >= 0 && selectedIdx < (int)units.size() && units[selectedIdx].hp>0) {
        for (int y=0;y<GRID_H;++y) for (int x=0;x<GRID_W;++x) {
            if (reachableGrid[y][x] > 0) {
                SDL_Rect r{ x * TILE + 2, y * TILE + 2, TILE - 4, TILE - 4 };
                SDL_SetRenderDrawColor(renderer, 100, 140, 220, 80);
                SDL_RenderFillRect(renderer, &r);
            }
        }
    }

    for (size_t i = 0; i < units.size(); ++i) {
        auto &u = units[i];
        if (u.hp <= 0) continue;
        SDL_Rect r{ u.x * TILE + 8, u.y * TILE + 8, TILE - 16, TILE - 16 };
        if (u.team == 0) SDL_SetRenderDrawColor(renderer, 80, 180, 80, 255);
        else SDL_SetRenderDrawColor(renderer, 200, 80, 80, 255);
        SDL_RenderFillRect(renderer, &r);
        SDL_Rect hb{ u.x * TILE + 8, u.y * TILE + TILE - 12, (int)((TILE - 16) * (std::max(0,u.hp) / 12.0f)), 6 };
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderFillRect(renderer, &hb);
    }

    SDL_Rect cr{ cursorX * TILE + 2, cursorY * TILE + 2, TILE - 4, TILE - 4 };
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 80);
    SDL_RenderFillRect(renderer, &cr);

    if (selectedIdx >= 0 && selectedIdx < (int)units.size() && units[selectedIdx].hp>0) {
        SDL_Rect sr{ units[selectedIdx].x * TILE + 4, units[selectedIdx].y * TILE + 4, TILE - 8, TILE - 8 };
        SDL_SetRenderDrawColor(renderer, 255, 255, 0, 150);
        SDL_RenderDrawRect(renderer, &sr);
    }

    SDL_RenderPresent(renderer);
}

void Game::nextTurn() {
    selectedIdx = -1;
    for (int y=0;y<GRID_H;++y) for (int x=0;x<GRID_W;++x) reachableGrid[y][x] = 0;
    currentTeam = 1 - currentTeam;
}

void Game::cleanup() {
    if (renderer) { SDL_DestroyRenderer(renderer); renderer = nullptr; }
    if (window) { SDL_DestroyWindow(window); window = nullptr; }
    SDL_Quit();
}

void Game::run() {
    while (running) {
        handleEvents();
        update();
        render();
        SDL_Delay(16);
    }
}
