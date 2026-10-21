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
        Require(game.npcs.size() >= 6 && game.npcs.size() <= 32, "NPC population is missing or exceeds its budget");
        for (const NpcActor& npc : game.npcs)
        {
            Require(game.navigation.Reachable(npc.position) && !game.scene.Blocked(npc.position, 18),
                    "NPC spawn is unreachable");
            Require(npc.routeCount >= 1 && npc.routeCount <= 4, "NPC patrol route is invalid");
            Require(game.scene.Find(npc.Id()) == &npc, "NPC is not owned by SceneGraph");
        }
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
        Require(game.outposts.size() > 0 && game.outposts.size() <= 3, "No exploration destinations");
        Press(game, 'n');
        Require(!game.intro, "Area advanced before communications were secured");
        game.enemies.clear();
        game.items.clear();
        for (auto& outpost : game.outposts)
        {
            Require(game.navigation.Reachable(outpost.position) && !game.scene.Blocked(outpost.position, 18),
                    "Outpost is unreachable");
            game.player = outpost.position;
            const int before = game.totalExperience;
            LevelOneGame::Enemy guard;
            guard.position = outpost.position;
            game.enemies.push_back(guard);
            Press(game, 'e');
            Require(!outpost.secured && game.totalExperience == before, "Hostile outpost awarded progress");
            game.enemies.clear();
            Press(game, 'e');
            Require(outpost.secured && game.totalExperience == before + 80, "Outpost reward missing");
            Press(game, 'e');
            Require(game.totalExperience == before + 80, "Outpost reward can be farmed repeatedly");
        }
        const Vec2 checkpoint = game.checkpoint;
        const int totalExperience = game.totalExperience;
        game.health = 0;
        game.dead = true;
        Press(game, 'r');
        Require(!game.dead && game.level == 5 && game.power == 2, "Respawn lost progression");
        Require(game.player.x == checkpoint.x && game.player.y == checkpoint.y, "Respawn ignored checkpoint");
        Press(game, 'n');
        Require(game.intro && game.level == 5 && game.points == 0 && game.magazine == 24 && game.power == 2 &&
                    game.vitality == 1 && game.protection == 1 && game.totalExperience == totalExperience,
                "Next expedition lost progression");
        Require(game.SecuredOutposts() == 0 && game.health == game.MaximumHealth(),
                "Next expedition kept old objectives");
        Press(game, 13);
        game.items.clear();
        game.enemies.clear();
        bool testedMedic = false, testedSupply = false;
        for (NpcActor& npc : game.npcs)
        {
            if (npc.role == NpcRole::Medic && !testedMedic)
            {
                game.player = npc.position;
                game.health = 40;
                Press(game, 'e');
                Require(game.health == 75 && npc.serviceCooldown == 30, "Medic service failed");
                Press(game, 'e');
                Require(game.health == 75, "Medic cooldown can be bypassed");
                testedMedic = true;
            }
            if (npc.role == NpcRole::Quartermaster && !testedSupply)
            {
                game.player = npc.position;
                game.reserve = 220;
                Press(game, 'e');
                Require(game.reserve == 240 && npc.serviceCooldown == 45, "Supply service exceeded ammunition cap");
                game.reserve = 100;
                Press(game, 'e');
                Require(game.reserve == 100, "Supply cooldown can be bypassed");
                testedSupply = true;
            }
        }
        Require(testedMedic && testedSupply, "Support roles are missing");
        Require(game.MonitorSnapshot(true).find("\"home_town_id\"") != std::string::npos,
                "NPC metadata is missing from monitor snapshot");
    }
};
