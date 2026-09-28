#pragma once
#include "../LevelOneGame.h"
#include <stdexcept>
#include <cmath>

// Exercise the public input path on both real maps; fixture access only arranges combat situations.
struct GameplayContractTests
{
    static void Require(bool condition, const char* reason)
    {
        if (!condition)
            throw std::runtime_error(reason);
    }

    static void Press(LevelOneGame& game, unsigned char key)
    {
        game.Key(key, true);
        game.Key(key, false);
    }

    static void Verify(LevelOneGame& game)
    {
        game.Reset();
        Require(game.magazine == 24 && game.reserve == 144 && game.grenades == 3, "Starting equipment differs");
        Require(!game.map.Floors().empty(), "No reachable spawn cells");
        for (Vec2 cell : game.map.Floors())
            Require(!game.scene.Blocked(cell, 18), "Supply cell overlaps scenery");
        if (game.environment)
        {
            for (Vec2 landmark : {Vec2(1000, 5150), Vec2(1800, 4600), Vec2(4700, 4500), Vec2(4700, 3500),
                                  Vec2(4700, 1600), Vec2(4950, 1150), Vec2(5000, 650)})
                Require(game.navigation.Reachable(landmark), "Tutorial route is disconnected");
        }
        Press(game, 13);
        game.enemies.clear();
        game.items.clear();
        game.spawnTime = 1000;
        const Vec2 origin = game.player;
        for (unsigned char key : {'w', 'a', 's', 'd'})
        {
            game.player = origin;
            game.Key(key, true);
            game.Update(.02f);
            game.Key(key, false);
            Require(std::abs(game.player.x - origin.x) + std::abs(game.player.y - origin.y) > 0, "WASD does not move");
        }
        game.player = origin;
        game.Mouse(0, true);
        game.Update(.02f);
        game.Mouse(0, false);
        Require(game.magazine == 23, "Left mouse did not fire");
        Press(game, 'r');
        for (int i = 0; i < 90; ++i)
            game.Update(1.f / 60);
        Require(game.magazine == 24 && game.reserve == 143, "Reload differs");
        Press(game, 'f');
        Require(game.meleeCooldown > 0, "F did not attack");
        Press(game, 'c');
        Require(game.parryTime > 0, "C did not parry");
        Press(game, ' ');
        Require(game.dodgeTime > 0, "Space did not dodge");
        Press(game, 'g');
        Require(game.grenades == 2, "G did not consume grenade");
        game.health = 40;
        game.items.push_back({game.player, LevelOneGame::ItemKind::Health});
        Press(game, 'e');
        Require(game.health == 85 && game.items.size() == 0, "E pickup differs");
        LevelOneGame::Enemy enemy;
        enemy.position = game.player;
        enemy.health = 10;
        game.enemies.push_back(enemy);
        game.armor = 20;
        Press(game, 'e');
        Require(game.kills == 1 && game.totalExperience > 0 && game.armor == 55, "Execution or kill XP differs");
        game.GainExperience(700);
        Require(game.level == 5 && game.points == 4, "Growth thresholds differ");
        Press(game, 'i');
        Require(game.statsOpen, "I did not open stats");
        Press(game, '1');
        Press(game, '2');
        Press(game, '3');
        Press(game, '1');
        Require(game.power == 2 && game.vitality == 1 && game.protection == 1 && game.completed,
                "Point allocation differs");
        Require(game.MaximumHealth() == 180 && game.MaximumArmor() == 160 && game.AttackDamage() == 48,
                "Derived stats differ");
        Press(game, 27);
        Require(!game.statsOpen && !game.paused, "Escape did not close stats");
        Press(game, 27);
        game.Mouse(0, true);
        Require(game.paused && !game.firing, "Pause accepts fire");
        Press(game, 27);
        game.health = 0;
        game.dead = true;
        Press(game, 'r');
        Require(!game.dead && game.level == 5 && game.power == 2, "Respawn lost progression");
        Press(game, 'n');
        Require(game.intro && game.level == 1 && game.points == 0 && game.magazine == 24, "New area did not reset");
    }
};
