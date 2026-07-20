#!/usr/bin/env python3
"""
Military Strategy Game - Turn-based tactical game with A* pathfinding
"""

import pygame
import sys
import heapq
from typing import List, Tuple, Optional
from dataclasses import dataclass
from enum import Enum

# Colors
BLACK = (0, 0, 0)
WHITE = (255, 255, 255)
DARK_GRAY = (40, 40, 50)
LIGHT_GRAY = (100, 100, 120)
GREEN = (80, 200, 80)
RED = (220, 80, 80)
BLUE = (100, 140, 220)
YELLOW = (255, 255, 100)

TILE_SIZE = 64
GRID_WIDTH = 12
GRID_HEIGHT = 10
WINDOW_WIDTH = GRID_WIDTH * TILE_SIZE
WINDOW_HEIGHT = GRID_HEIGHT * TILE_SIZE + 60

@dataclass
class Unit:
    x: int
    y: int
    hp: int
    max_hp: int
    team: int  # 0=player (green), 1=enemy (red)
    move_range: int

    def distance(self, other: 'Unit') -> int:
        return abs(self.x - other.x) + abs(self.y - other.y)

class Game:
    def __init__(self):
        pygame.init()
        self.screen = pygame.display.set_mode((WINDOW_WIDTH, WINDOW_HEIGHT))
        pygame.display.set_caption("Military Strategy")
        self.clock = pygame.time.Clock()
        self.font_small = pygame.font.Font(None, 24)
        self.font_large = pygame.font.Font(None, 36)
        
        self.running = True
        self.current_team = 0  # 0=player, 1=enemy
        self.selected_unit: Optional[int] = None
        self.reachable_tiles: set = set()
        self.cursor_x = 0
        self.cursor_y = 0
        self.game_over = False
        self.winner = None
        self.ai_timer = 0
        
        self.units: List[Unit] = [
            Unit(1, 1, 12, 12, 0, 3),
            Unit(2, 2, 12, 12, 0, 3),
            Unit(1, 3, 10, 10, 0, 3),
            Unit(10, 8, 12, 12, 1, 3),
            Unit(9, 7, 12, 12, 1, 3),
            Unit(11, 9, 10, 10, 1, 3),
        ]

    def in_bounds(self, x: int, y: int) -> bool:
        return 0 <= x < GRID_WIDTH and 0 <= y < GRID_HEIGHT

    def get_unit_at(self, x: int, y: int) -> Optional[int]:
        for i, unit in enumerate(self.units):
            if unit.x == x and unit.y == y and unit.hp > 0:
                return i
        return None

    def heuristic(self, a: Tuple[int, int], b: Tuple[int, int]) -> int:
        return abs(a[0] - b[0]) + abs(a[1] - b[1])

    def find_path(self, start: Tuple[int, int], goal: Tuple[int, int], ignore_idx: int = -1) -> List[Tuple[int, int]]:
        """A* pathfinding"""
        open_set = [(0, start)]
        came_from = {}
        g_score = {start: 0}
        f_score = {start: self.heuristic(start, goal)}
        visited = set()

        while open_set:
            _, current = heapq.heappop(open_set)
            
            if current in visited:
                continue
            visited.add(current)
            
            if current == goal:
                path = []
                while current in came_from:
                    path.append(current)
                    current = came_from[current]
                path.append(start)
                return list(reversed(path))
            
            x, y = current
            for dx, dy in [(0, 1), (0, -1), (1, 0), (-1, 0)]:
                neighbor = (x + dx, y + dy)
                nx, ny = neighbor
                
                if not self.in_bounds(nx, ny):
                    continue
                if neighbor in visited:
                    continue
                
                # Check for units blocking path (except goal and ignored unit)
                unit_at = self.get_unit_at(nx, ny)
                if unit_at is not None and unit_at != ignore_idx and neighbor != goal:
                    continue
                
                tentative_g = g_score[current] + 1
                
                if neighbor not in g_score or tentative_g < g_score[neighbor]:
                    came_from[neighbor] = current
                    g_score[neighbor] = tentative_g
                    f = tentative_g + self.heuristic(neighbor, goal)
                    f_score[neighbor] = f
                    heapq.heappush(open_set, (f, neighbor))
        
        return []

    def compute_reachable(self, unit_idx: int):
        """Compute all reachable tiles for a unit using BFS"""
        self.reachable_tiles = set()
        unit = self.units[unit_idx]
        
        queue = [(unit.x, unit.y, 0)]
        visited = {(unit.x, unit.y)}
        
        while queue:
            x, y, dist = queue.pop(0)
            self.reachable_tiles.add((x, y))
            
            if dist >= unit.move_range:
                continue
            
            for dx, dy in [(0, 1), (0, -1), (1, 0), (-1, 0)]:
                nx, ny = x + dx, y + dy
                if not self.in_bounds(nx, ny) or (nx, ny) in visited:
                    continue
                
                # Can move through if empty or if it's the unit itself
                unit_at = self.get_unit_at(nx, ny)
                if unit_at is not None and unit_at != unit_idx:
                    continue
                
                visited.add((nx, ny))
                queue.append((nx, ny, dist + 1))

    def move_unit(self, unit_idx: int, target_x: int, target_y: int) -> bool:
        """Move unit toward target, limited by move range"""
        unit = self.units[unit_idx]
        path = self.find_path((unit.x, unit.y), (target_x, target_y), unit_idx)
        
        if not path or len(path) < 2:
            return False
        
        steps = min(len(path) - 1, unit.move_range)
        unit.x = path[steps][0]
        unit.y = path[steps][1]
        return True

    def attack_unit(self, attacker_idx: int, target_idx: int) -> bool:
        """Attack target unit if adjacent"""
        attacker = self.units[attacker_idx]
        target = self.units[target_idx]
        
        if attacker.distance(target) != 1:
            return False
        
        target.hp -= 5
        if target.hp < 0:
            target.hp = 0
        return True

    def handle_events(self):
        for event in pygame.event.get():
            if event.type == pygame.QUIT:
                self.running = False
            elif event.type == pygame.KEYDOWN:
                if event.key == pygame.K_ESCAPE:
                    self.running = False
                elif event.key == pygame.K_SPACE:
                    self.next_turn()
                elif event.key == pygame.K_UP:
                    self.cursor_y = max(0, self.cursor_y - 1)
                elif event.key == pygame.K_DOWN:
                    self.cursor_y = min(GRID_HEIGHT - 1, self.cursor_y + 1)
                elif event.key == pygame.K_LEFT:
                    self.cursor_x = max(0, self.cursor_x - 1)
                elif event.key == pygame.K_RIGHT:
                    self.cursor_x = min(GRID_WIDTH - 1, self.cursor_x + 1)
                elif event.key == pygame.K_RETURN:
                    self.handle_click(self.cursor_x, self.cursor_y)
            elif event.type == pygame.MOUSEBUTTONDOWN:
                x, y = event.pos
                if y < WINDOW_HEIGHT - 60:
                    tx = x // TILE_SIZE
                    ty = y // TILE_SIZE
                    self.cursor_x = min(tx, GRID_WIDTH - 1)
                    self.cursor_y = min(ty, GRID_HEIGHT - 1)
                    self.handle_click(self.cursor_x, self.cursor_y)

    def handle_click(self, x: int, y: int):
        if not self.in_bounds(x, y):
            return
        
        if self.selected_unit is None:
            # Try to select a unit
            unit_idx = self.get_unit_at(x, y)
            if unit_idx is not None and self.units[unit_idx].team == self.current_team:
                self.selected_unit = unit_idx
                self.compute_reachable(unit_idx)
        else:
            # Try to move or attack
            target_idx = self.get_unit_at(x, y)
            
            if target_idx is not None and self.units[target_idx].team != self.units[self.selected_unit].team:
                # Attack
                self.attack_unit(self.selected_unit, target_idx)
                self.selected_unit = None
                self.reachable_tiles = set()
                self.next_turn()
            elif (x, y) in self.reachable_tiles:
                # Move
                self.move_unit(self.selected_unit, x, y)
                self.selected_unit = None
                self.reachable_tiles = set()
                self.next_turn()

    def update(self):
        if self.game_over:
            return
        
        # Check win condition
        team_alive = {0: False, 1: False}
        for unit in self.units:
            if unit.hp > 0:
                team_alive[unit.team] = True
        
        if not team_alive[0]:
            self.game_over = True
            self.winner = 1
            return
        if not team_alive[1]:
            self.game_over = True
            self.winner = 0
            return
        
        # AI turn (very simple)
        if self.current_team == 1:
            self.ai_timer += 1
            if self.ai_timer > 30:
                self.ai_timer = 0
                self.ai_move()

    def ai_move(self):
        """Simple AI: move toward nearest player unit and attack"""
        for i, unit in enumerate(self.units):
            if unit.team != 1 or unit.hp <= 0:
                continue
            
            # Find nearest player unit
            closest_idx = None
            closest_dist = float('inf')
            for j, other in enumerate(self.units):
                if other.team == 0 and other.hp > 0:
                    dist = unit.distance(other)
                    if dist < closest_dist:
                        closest_dist = dist
                        closest_idx = j
            
            if closest_idx is not None:
                target = self.units[closest_idx]
                if unit.distance(target) == 1:
                    # Attack
                    self.attack_unit(i, closest_idx)
                else:
                    # Move toward target
                    self.move_unit(i, target.x, target.y)
            break
        
        self.next_turn()

    def next_turn(self):
        self.selected_unit = None
        self.reachable_tiles = set()
        self.current_team = 1 - self.current_team

    def render(self):
        self.screen.fill(DARK_GRAY)
        
        # Draw grid
        for y in range(GRID_HEIGHT):
            for x in range(GRID_WIDTH):
                rect = pygame.Rect(x * TILE_SIZE, y * TILE_SIZE, TILE_SIZE - 2, TILE_SIZE - 2)
                pygame.draw.rect(self.screen, LIGHT_GRAY, rect)
        
        # Draw reachable tiles
        if self.selected_unit is not None:
            for tx, ty in self.reachable_tiles:
                rect = pygame.Rect(tx * TILE_SIZE + 2, ty * TILE_SIZE + 2, TILE_SIZE - 4, TILE_SIZE - 4)
                surf = pygame.Surface((TILE_SIZE - 4, TILE_SIZE - 4))
                surf.set_alpha(80)
                surf.fill(BLUE)
                self.screen.blit(surf, (tx * TILE_SIZE + 2, ty * TILE_SIZE + 2))
        
        # Draw units
        for unit in self.units:
            if unit.hp <= 0:
                continue
            
            x, y = unit.x * TILE_SIZE + 8, unit.y * TILE_SIZE + 8
            size = TILE_SIZE - 16
            color = GREEN if unit.team == 0 else RED
            pygame.draw.rect(self.screen, color, (x, y, size, size))
            
            # Health bar
            health_pct = max(0, unit.hp / unit.max_hp)
            health_bar_width = int((TILE_SIZE - 16) * health_pct)
            pygame.draw.rect(self.screen, BLACK, (x, y + size - 6, TILE_SIZE - 16, 6))
            pygame.draw.rect(self.screen, GREEN if health_pct > 0.3 else RED, (x, y + size - 6, health_bar_width, 6))
        
        # Draw cursor
        rect = pygame.Rect(self.cursor_x * TILE_SIZE + 2, self.cursor_y * TILE_SIZE + 2, TILE_SIZE - 4, TILE_SIZE - 4)
        pygame.draw.rect(self.screen, WHITE, rect, 3)
        
        # Draw selected unit highlight
        if self.selected_unit is not None:
            unit = self.units[self.selected_unit]
            rect = pygame.Rect(unit.x * TILE_SIZE + 4, unit.y * TILE_SIZE + 4, TILE_SIZE - 8, TILE_SIZE - 8)
            pygame.draw.rect(self.screen, YELLOW, rect, 3)
        
        # Draw UI bar
        pygame.draw.line(self.screen, WHITE, (0, WINDOW_HEIGHT - 60), (WINDOW_WIDTH, WINDOW_HEIGHT - 60), 2)
        
        if self.game_over:
            winner_text = "You Win!" if self.winner == 0 else "You Lose!"
            text = self.font_large.render(winner_text, True, YELLOW if self.winner == 0 else RED)
            self.screen.blit(text, (WINDOW_WIDTH // 2 - text.get_width() // 2, WINDOW_HEIGHT - 50))
        else:
            team_text = "Player Turn (Green)" if self.current_team == 0 else "Enemy Turn (Red)"
            text = self.font_small.render(team_text, True, YELLOW)
            self.screen.blit(text, (20, WINDOW_HEIGHT - 50))
            
            help_text = "Click/Arrow to move, Space to end turn, ESC to quit"
            text = self.font_small.render(help_text, True, WHITE)
            self.screen.blit(text, (WINDOW_WIDTH - text.get_width() - 20, WINDOW_HEIGHT - 50))
        
        pygame.display.flip()

    def run(self):
        while self.running:
            self.handle_events()
            self.update()
            self.render()
            self.clock.tick(60)
        
        pygame.quit()
        sys.exit()

if __name__ == "__main__":
    game = Game()
    game.run()
