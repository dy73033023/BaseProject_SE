#pragma once
#include "NavigationGrid.h"
#include <random>

class LevelMap
{
  public:
    int Width = 35;
    float CellSize = 96.f;
    void Configure(int width, float cellSize, Vec2 start);
    void RestrictToReachable(const NavigationGrid& navigation);

    void Generate(unsigned int seed);
    bool IsWall(int x, int y) const;
    bool Blocked(Vec2 position, float radius) const;
    bool Connected() const;
    bool ClearLine(Vec2 from, Vec2 to) const;
    Vec2 Center(int x, int y) const;
    Vec2 Spawn() const;
    const std::vector<Vec2>& Floors() const;
    void ConfigureNavigation(NavigationGrid& navigation) const;

  private:
    Vec2 spawn;
    std::vector<unsigned char> walls;
    std::vector<Vec2> floors;
};
