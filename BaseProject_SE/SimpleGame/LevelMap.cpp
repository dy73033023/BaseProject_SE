#include "stdafx.h"
#include "Profiler.h"
#include "LevelMap.h"
#include <algorithm>
#include <cmath>
#include <queue>

void LevelMap::Configure(int width, float cellSize, Vec2 start)
{
    Width = width;
    CellSize = cellSize;
    spawn = start;
    walls.assign(Width * Width, 0);
    floors.clear();
}

void LevelMap::RestrictToReachable(const NavigationGrid& navigation)
{
    PROFILE_SCOPE("map.reachable_cells");
    floors.clear();
    for (int y = 0; y < Width; ++y)
        for (int x = 0; x < Width; ++x)
        {
            const Vec2 p = Center(x, y);
            const bool reachable = navigation.Reachable(p);
            walls[y * Width + x] = !reachable;
            if (reachable)
                floors.push_back(p);
        }
}

Vec2 LevelMap::Center(int x, int y) const
{
    return {(x + .5f) * CellSize, (y + .5f) * CellSize};
}

Vec2 LevelMap::Spawn() const
{
    return spawn;
}

const std::vector<Vec2>& LevelMap::Floors() const
{
    return floors;
}

bool LevelMap::IsWall(int x, int y) const
{
    return x < 0 || y < 0 || x >= Width || y >= Width || walls[y * Width + x] != 0;
}

bool LevelMap::Connected() const
{
    PROFILE_SCOPE("map.connectivity_check");
    std::vector<bool> visited(Width * Width, false);
    std::queue<int> frontier;
    const int start = (Width / 2) * Width + Width / 2;
    if (walls[start])
    {
        return false;
    }

    frontier.push(start);
    visited[start] = true;
    int reached = 0;
    const int dx[] = {1, -1, 0, 0};
    const int dy[] = {0, 0, 1, -1};

    while (!frontier.empty())
    {
        const int cell = frontier.front();
        frontier.pop();
        ++reached;

        for (int direction = 0; direction < 4; ++direction)
        {
            const int x = cell % Width + dx[direction];
            const int y = cell / Width + dy[direction];
            if (IsWall(x, y))
            {
                continue;
            }

            const int next = y * Width + x;
            if (!visited[next])
            {
                visited[next] = true;
                frontier.push(next);
            }
        }
    }

    return reached == int(std::count(walls.begin(), walls.end(), 0));
}

void LevelMap::Generate(unsigned int seed)
{
    PROFILE_SCOPE("map.generate");
    Configure(75, 96, Vec2(3600, 3600));
    std::mt19937 random(seed);
    walls.assign(Width * Width, 0);
    floors.clear();

    for (int y = 0; y < Width; ++y)
    {
        for (int x = 0; x < Width; ++x)
        {
            walls[y * Width + x] = x == 0 || y == 0 || x == Width - 1 || y == Width - 1;
        }
    }

    // Only accept obstacles that preserve four-way connectivity. A 96-unit passage
    // comfortably fits the 18-unit player/enemy radius, including around corners.
    std::uniform_int_distribution<int> coordinate(2, Width - 3);
    for (int attempt = 0; attempt < 900; ++attempt)
    {
        const int x = coordinate(random);
        const int y = coordinate(random);
        if (std::abs(x - Width / 2) <= 3 && std::abs(y - Width / 2) <= 3)
        {
            continue;
        }

        const int cell = y * Width + x;
        if (walls[cell])
        {
            continue;
        }

        walls[cell] = 1;
        if (!Connected())
        {
            walls[cell] = 0;
        }
    }

    for (int y = 1; y < Width - 1; ++y)
    {
        for (int x = 1; x < Width - 1; ++x)
        {
            if (!IsWall(x, y))
            {
                floors.push_back(Center(x, y));
            }
        }
    }
}

bool LevelMap::Blocked(Vec2 p, float radius) const
{
    const int left = int(std::floor((p.x - radius) / CellSize));
    const int right = int(std::floor((p.x + radius) / CellSize));
    const int top = int(std::floor((p.y - radius) / CellSize));
    const int bottom = int(std::floor((p.y + radius) / CellSize));

    for (int y = top; y <= bottom; ++y)
    {
        for (int x = left; x <= right; ++x)
        {
            if (!IsWall(x, y))
            {
                continue;
            }

            const float nearestX = std::max(x * CellSize, std::min(p.x, (x + 1) * CellSize));
            const float nearestY = std::max(y * CellSize, std::min(p.y, (y + 1) * CellSize));
            const float dx = p.x - nearestX;
            const float dy = p.y - nearestY;
            if (dx * dx + dy * dy <= radius * radius)
            {
                return true;
            }
        }
    }

    return false;
}

bool LevelMap::ClearLine(Vec2 from, Vec2 to) const
{
    const Vec2 delta = to - from;
    const int steps = std::max(1, int(std::sqrt(delta.x * delta.x + delta.y * delta.y) / 8) + 1);
    for (int step = 0; step <= steps; ++step)
    {
        if (Blocked(from + delta * (float(step) / steps), 2))
        {
            return false;
        }
    }

    return true;
}

void LevelMap::ConfigureNavigation(NavigationGrid& navigation) const
{
    navigation.Reset(Width, CellSize, 18);
    for (int y = 0; y < Width; ++y)
    {
        for (int x = 0; x < Width; ++x)
        {
            if (IsWall(x, y))
            {
                navigation.BlockRectangle({x * CellSize + 1, y * CellSize + 1},
                                          {(x + 1) * CellSize - 1, (y + 1) * CellSize - 1});
            }
        }
    }
}
