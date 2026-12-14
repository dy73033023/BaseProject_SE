#pragma once
#include "../LevelOneGame.h"
#include "../GameSession.h"
#include "../MapViewport.h"
#include <stdexcept>
#include <cmath>
#include <fstream>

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
        VerifyCombatFeedback(game);
        Require(game.magazine == 24 && game.reserve == 144 && game.grenades == 3, "Starting equipment differs");
        Require(!game.map.Floors().empty(), "No reachable spawn cells");
        Require(game.npcs.size() == 0, "Civilian NPCs leaked into the battlefield");
        for (Vec2 cell : game.map.Floors())
            Require(!game.scene.Blocked(cell, 18), "Supply cell overlaps scenery");
        Press(game, 13);
        game.enemies.clear();
        game.items.clear();
        game.spawnTime = 1000;
        for (Vec2 point : game.map.Floors())
        {
            const Vec2 delta = point - game.transportPosition;
            const float distance = std::sqrt(delta.x * delta.x + delta.y * delta.y);
            if (distance > 420 && distance < 550 && !game.scene.Blocked(point, 32))
            {
                game.player = point;
                break;
            }
        }
        const Vec2 origin = game.player;
        VerifyPickupSelection(game);
        VerifyDefensiveTiming(game);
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
        // A defeated marine requests town evacuation instead of reviving inside the horde.
        game.health = 0;
        game.dead = true;
        Press(game, 'r');
        Require(game.ConsumeTravelRequest(), "Battlefield defeat did not request evacuation");
        Require(game.level == 5 && game.power == 2 && game.totalExperience == totalExperience,
                "Evacuation request lost progression");
        VerifyContracts();
        game.items.clear();
        auto& cache = game.items.push_back({game.player, LevelOneGame::ItemKind::Salvage});
        cache.cacheIndex = 2;
        auto saved = game.CaptureProgress();
        saved.activities.recoveredCaches[2] = true;
        saved.activities.recoveredRelays[0] = true;
        saved.activities.securedRelays = 1;
        game.ApplyProgress(saved, false);
        Require(game.items.size() == 0 && game.outposts[0].secured,
                "Exploration restore replayed a cache or relay reward");
    }

    static void VerifyPickupSelection(LevelOneGame& game)
    {
        game.items.push_back({game.player, LevelOneGame::ItemKind::Health});
        game.items.push_back({game.player, LevelOneGame::ItemKind::Ammo});
        auto& salvage = game.items.push_back({game.player, LevelOneGame::ItemKind::Salvage});
        salvage.cacheIndex = 3;
        Press(game, 'e');
        Require(game.reserve == 192 && game.items.size() == 2 && game.health == game.MaximumHealth(),
                "Full medical supply blocked overlapping ammunition pickup");
        Press(game, 'e');
        Require(game.activities.salvage == 1 && game.activities.credits == 5 && game.activities.recoveredCaches[3] &&
                    game.items.size() == 1 && game.items[0].kind == LevelOneGame::ItemKind::Health,
                "Full supply blocked salvage or consumed the unavailable supply");
        Require(!game.CanAcquire(game.items[0]), "Full medical supply was marked usable");
        game.items.clear();
        game.activities = WorldActivities{};
        game.reserve = 144;
    }

    static void VerifyDefensiveTiming(LevelOneGame& game)
    {
        LevelOneGame::Enemy target;
        target.position = game.player;
        target.windup = .1f;
        auto& parried = game.enemies.push_back(target);
        game.parryTime = .2f;
        game.armor = 0;
        game.UpdateEnemies(.11f);
        Require(parried.stagger > 1 && parried.health == 43 && game.armor == 12 && game.health == 100,
                "Parry damage, stagger or armor recovery changed");
        game.enemies.clear();
        game.parryTime = 0;
        game.armor = 100;
        game.enemies.push_back(target);
        game.UpdateEnemies(.11f);
        Require(game.armor == 82 && game.health == 100, "Normal attack timing or damage changed");
        game.enemies.clear();
        game.armor = 100;
        game.dodgeTime = .2f;
        game.enemies.push_back(target);
        game.UpdateEnemies(.11f);
        Require(game.armor == 100 && game.health == 100, "Dodge did not preserve immunity");
        game.enemies.clear();
        game.dodgeTime = game.injury = game.hitConfirmTime = 0;
        game.hitReadouts = {};
    }

    static void VerifyCombatFeedback(LevelOneGame& game)
    {
        LevelOneGame::Enemy target;
        target.position = game.player;
        game.Hit(target, 12);
        Require(target.health == 53 && game.hitReadouts[0].damage == 12 && !game.hitReadouts[0].lethal &&
                    !game.hitConfirmLethal,
                "Nonlethal hit feedback differs from actual damage");
        const int kills = game.kills;
        game.Hit(target, 1000);
        Require(game.hitReadouts[1].damage == 53 && game.hitReadouts[1].lethal && game.hitConfirmLethal &&
                    game.kills == kills + 1,
                "Lethal feedback did not clamp overkill or confirm kill");
        const size_t cursor = game.nextHitReadout;
        game.Hit(target, 1000);
        Require(game.nextHitReadout == cursor && game.kills == kills + 1,
                "Dead target emitted duplicate hit or reward");
        target.health = 10000;
        for (int index = 0; index < 100; ++index)
            game.Hit(target, 1);
        Require(game.nextHitReadout < game.hitReadouts.size() && game.hitReadouts.size() == 24,
                "Hit feedback storage grew during sustained combat");
        game.intro = false;
        game.UpdateGameplay(.8f);
        for (const auto& readout : game.hitReadouts)
            Require(readout.remaining == 0, "Expired hit feedback remained active");
        Require(game.hitConfirmTime == 0, "Hit confirmation did not expire");
        game.Reset();
    }

    static void VerifyOperation(LevelOneGame& game)
    {
        game.Reset();
        std::array<int, 3> order{0, 1, 2};
        do
        {
            game.activities = WorldActivities{};
            game.kills = 0;
            for (int index = 0; index < 3; ++index)
                game.DiscussContract(index);
            Require(game.trackedActivity == 2, "Accepted quest was not selected for tracking");
            game.kills = 8;
            game.activities.salvage = 5;
            game.activities.securedRelays = 3;
            const int experience = game.totalExperience;
            for (int step = 0; step < 3; ++step)
            {
                game.DiscussContract(order[step]);
                Require(game.activities.ReportedCount() == step + 1 && game.journalOpen == (step == 2),
                        "Operation debrief opened before all reports or did not open at completion");
            }
            Require(game.activities.Finished() && game.activities.credits == 240 &&
                        game.totalExperience == experience + 375 && game.activities.salvage == 0 && !game.firing,
                    "Operation changed rewards, supply cost or input safety");
            const auto progress = game.CaptureProgress();
            game.ApplyProgress(progress, true);
            Require(game.activities.ReportedCount() == 3 && game.activities.Finished(),
                    "Travel lost the completed operation record");
            game.journalOpen = true;
            Press(game, 9);
            Require(!game.journalOpen && !game.paused, "Debrief cannot return to free exploration");
            game.DiscussContract(2);
            Require(game.activities.credits == 240 && game.totalExperience == experience + 375 && !game.journalOpen,
                    "Repeated report duplicated rewards or completion modal");
        } while (std::next_permutation(order.begin(), order.end()));
        game.Reset();
    }

    static void PrepareFeedbackCapture(LevelOneGame& game)
    {
        game.intro = game.dead = game.paused = false;
        game.camera = game.player;
        LevelOneGame::Enemy target;
        target.position = game.player + Vec2(120, 0);
        game.Hit(target, 22);
        target.position = game.player + Vec2(-90, 0);
        target.health = 10;
        game.Hit(target, 22);
    }

    static void PrepareTacticalCapture(LevelOneGame& game)
    {
        game.enemies.clear();
        LevelOneGame::Enemy target;
        target.position = game.player + Vec2(-130, 100);
        target.windup = .4f;
        game.enemies.push_back(target);
        target.position = game.player + Vec2(160, 0);
        target.windup = .09f;
        game.enemies.push_back(target);
        target.position = game.player + Vec2(20, -150);
        target.stagger = 1;
        game.enemies.push_back(target);
    }

    static void PrepareMapCapture(LevelOneGame& game)
    {
        game.player = game.camera = VillageLayout::Center(0);
        game.mapOpen = game.localMapOpen = true;
    }

    static void PrepareOperationCapture(LevelOneGame& game)
    {
        for (auto& contract : game.activities.contracts)
            contract.accepted = contract.claimed = true;
        game.journalOpen = true;
    }

    static void VerifyRelayDefense(LevelOneGame& game)
    {
        game.Reset();
        game.enemies.clear();
        game.items.clear();
        auto& first = game.outposts[0];
        game.player = game.camera = first.WorldPosition();
        Require(!game.StartRelayDefense(first, 0), "Unrepaired relay accepted a defense");
        Press(game, 'e');
        Require(first.secured && game.activities.recoveredRelays[0], "E did not repair the defense prerequisite");
        game.kills = 50;
        Press(game, 'e');
        Require(game.relayDefense.Active() && game.relayDefense.anchor == first.Id() && game.RelayDefenseKills() == 0 &&
                    game.enemies.size() <= 56,
                "E did not start defense safely or counted earlier kills");
        const ActorId anchor = game.relayDefense.anchor;
        Require(!game.StartRelayDefense(first, 0) && game.relayDefense.anchor == anchor,
                "Duplicate activation restarted an active defense");
        Require(game.CurrentGuide().located && game.CurrentGuide().position.x == first.WorldPosition().x,
                "Defense did not override the objective marker");
        Require(game.MonitorSnapshot(true).find("\"relay_defense\":{\"active\":true") != std::string::npos,
                "Monitor omitted the active defense");
        game.enemies.clear();
        for (int step = 0; step < 320; ++step)
            game.UpdateRelayDefense(.1f);
        Require(game.relayDefense.Active() && game.activities.credits == 0,
                "Holding alone awarded a defense without required kills");
        game.kills += 5;
        game.UpdateRelayDefense(.1f);
        Require(game.relayDefense.Active(), "Five kills completed a six-kill defense");
        LevelOneGame::Enemy victim;
        victim.position = game.player;
        victim.health = 1;
        auto& enemy = game.enemies.push_back(victim);
        game.Hit(enemy, 1);
        const int experience = game.totalExperience;
        game.UpdateRelayDefense(.1f);
        Require(!game.relayDefense.Active() && game.activities.defendedRelays[0] && game.activities.credits == 50 &&
                    game.activities.salvage == 2 && game.totalExperience == experience + 75,
                "Defense completion reward differs");
        game.UpdateRelayDefense(.1f);
        Require(!game.StartRelayDefense(first, 0) && !game.activities.ClaimDefense(0) &&
                    game.activities.credits == 50 && game.totalExperience == experience + 75,
                "Defense completion reward can be repeated");
        const auto saved = game.CaptureProgress();
        game.ApplyProgress(saved, true);
        Require(game.activities.DefenseCount() == 1 && !game.relayDefense.Active(),
                "Travel lost defense completion or kept a temporary operation");
        game.items.clear();
        game.enemies.clear();
        auto& second = game.outposts[1];
        second.secured = game.activities.recoveredRelays[1] = true;
        game.activities.securedRelays = 2;
        game.player = second.WorldPosition();
        Require(!game.StartRelayDefense(second, 0), "Mismatched relay ID and persistent slot accepted");
        first.enabled = false;
        Require(game.StartRelayDefense(second, 1), "Second relay cannot start an independent defense");
        first.enabled = true;
        game.journalOpen = true;
        game.UpdateGameplay(.1f);
        Require(game.relayDefense.remainingSeconds == 60 && game.relayDefense.heldSeconds == 0,
                "Journal did not pause the defense timer");
        game.journalOpen = false;
        Actor& wall =
            game.scene.Create("Defense.VisibilityFixture", ActorLayer::World, second.WorldPosition() + Vec2(50, 0));
        game.scene.SetCollider(wall.Id(), {8, 48});
        game.player = second.WorldPosition() + Vec2(100, 0);
        game.UpdateRelayDefense(.1f);
        Require(game.relayDefense.heldSeconds == 0 && game.relayDefense.outsideSeconds > 0,
                "Defense progressed through an occluding wall");
        game.scene.Destroy(wall.Id());
        game.player = second.WorldPosition() + Vec2(600, 0);
        for (int step = 0; step < 90; ++step)
            game.UpdateRelayDefense(.1f);
        Require(!game.relayDefense.Active() && !game.activities.defendedRelays[1] && game.activities.credits == 50,
                "Leaving the zone did not cancel without reward");
        game.player = second.WorldPosition();
        Require(game.StartRelayDefense(second, 1), "Cancelled defense cannot be retried");
        for (int step = 0; step < 620; ++step)
            game.UpdateRelayDefense(.1f);
        Require(!game.relayDefense.Active() && !game.activities.defendedRelays[1],
                "Defense deadline did not expire without the kill goal");
        Require(game.StartRelayDefense(second, 1), "Expired defense cannot be retried");
        game.Damage(10000);
        Require(game.dead && !game.relayDefense.Active() && !game.activities.defendedRelays[1],
                "Death did not cancel the defense");
        game.dead = false;
        game.health = 100;
        game.armor = 100;
        Require(game.StartRelayDefense(second, 1), "Cannot arrange the travel fixture");
        game.travelRequested = true;
        Require(game.ConsumeTravelRequest() && !game.relayDefense.Active(), "Travel did not cancel the defense");
        Require(game.StartRelayDefense(second, 1), "Cannot arrange the destroyed-anchor fixture");
        game.scene.Destroy(second.Id());
        game.UpdateRelayDefense(.1f);
        Require(!game.relayDefense.Active() && game.activities.credits == 50,
                "Deleted anchor retained defense state or awarded a reward");
        game.Reset();
    }

    static void PrepareDefenseCapture(LevelOneGame& game)
    {
        game.Reset();
        game.enemies.clear();
        game.items.clear();
        auto& outpost = game.outposts[0];
        outpost.secured = game.activities.recoveredRelays[0] = true;
        game.activities.securedRelays = 1;
        game.player = game.camera = outpost.WorldPosition();
        Require(game.StartRelayDefense(outpost, 0), "Cannot prepare the defense rendering fixture");
        game.relayDefense.heldSeconds = 12;
        game.relayDefense.remainingSeconds = 45;
        game.kills = game.relayDefense.killsAtStart + 3;
    }

    static void VerifyContracts()
    {
        WorldActivities activity;
        Require(activity.Claim(0, 99, 3, 3) == 0, "Unaccepted quest awarded a reward");
        activity.Accept(0, 10);
        Require(!activity.Ready(0, 17, 0, 3), "Kills before acceptance counted toward the bounty");
        Require(activity.Claim(0, 18, 0, 3) == 100 && activity.credits == 60, "Bounty reward differs");
        Require(activity.Claim(0, 100, 0, 3) == 0 && activity.credits == 60, "Bounty can be claimed twice");
        activity.Accept(1, 18);
        activity.salvage = 5;
        Require(activity.Claim(1, 18, 0, 3) == 125 && activity.salvage == 0, "Recovery did not consume material");
        activity.Accept(2, 18);
        Require(activity.Claim(2, 18, 2, 3) == 0, "Relay quest completed before all relays");
        Require(activity.Claim(2, 18, 3, 3) == 150 && activity.Finished(), "Relay quest did not finish");
    }

    static void VerifyVillage(Renderer& renderer)
    {
        GameSession session(renderer, false);
        auto& village = session.village;
        Require(village.CurrentGuide().located, "Initial quest has no contact marker");
        village.trackedActivity = 3;
        Require(village.CurrentGuide().located, "Undiscovered towns have no exploration marker");
        village.activities.discovered.fill(true);
        Require(!village.CurrentGuide().located, "Completed exploration still points at a town");
        village.activities.discovered.fill(false);
        village.trackedActivity = 0;
        village.activities.Accept(0, 0);
        village.kills = 8;
        Require(village.CurrentGuide().detail.find(L"보상 수령") != std::wstring::npos,
                "Completed quest did not switch to report guidance");
        village.activities = WorldActivities{};
        village.kills = 0;
        Require(village.definition.safeVillage && village.map.Width == 155, "Game does not start in the expanded town");
        Require(village.npcs.size() == 100 && village.enemies.size() == 100, "Town population/safety contract differs");
        Require(village.navigation.Reachable(village.transportPosition), "Town transport is inaccessible");
        for (NpcActor& npc : village.npcs)
        {
            Require(village.scene.Find(npc.Id()) == &npc && village.navigation.Reachable(npc.home) &&
                        !village.scene.Blocked(npc.home, 18),
                    "NPC is detached or unreachable");
            Require(!npc.workplace.empty() && !npc.homeTown.empty(), "NPC has no workplace");
        }
        for (int i = 0; i < 20; ++i)
            session.Update(.05f);
        village.SpawnEnemies(100);
        Require(village.enemies.size() == 100, "Explicit battlefield spawn changed corridor population");
        for (int town = 0; town < VillageLayout::Count; ++town)
        {
            int residents = 0;
            for (const auto& npc : village.npcs)
                residents += npc.homeTown == VillageLayout::Id(town) ? 1 : 0;
            Require(residents == 20, "Village does not have exactly 20 NPCs");
            Require(village.navigation.Reachable(VillageLayout::Center(town)), "Village center is inaccessible");
        }
        for (int end : {0, 2, 3, 4})
        {
            const Vec2 route = VillageLayout::Center(end) - VillageLayout::Center(1);
            const float duration = std::sqrt(route.x * route.x + route.y * route.y) / 240.f;
            Require(std::abs(duration - 20) < .01f, "Adjacent villages are not 20 seconds apart");
            for (int step = 0; step <= 100; ++step)
                Require(!village.scene.Blocked(VillageLayout::Center(1) + route * (step / 100.f), 18),
                        "Village road is obstructed");
        }
        ActorId maximum = 0;
        for (const auto& enemy : village.enemies)
            maximum = std::max(maximum, enemy.Id());
        const Vec2 defeated = village.enemies[0].position;
        village.Hit(village.enemies[0], 10000);
        for (int step = 0; step < 20; ++step)
            session.Update(.05f);
        Require(village.enemies.size() == 100, "Corridor monster did not respawn quickly");
        bool replacementFound = false;
        for (const auto& enemy : village.enemies)
        {
            Require(!village.IsSafeLocation(enemy.position), "Monster spawned inside a village");
            if (enemy.Id() > maximum)
            {
                const Vec2 delta = enemy.position - defeated;
                Require(delta.x * delta.x + delta.y * delta.y >= 480 * 480, "Monster respawned at the same spot");
                replacementFound = true;
            }
        }
        Require(replacementFound, "Respawn did not create a new actor identity");
        village.items.clear();
        bool medicFound = false, shopFound = false;
        for (NpcActor& npc : village.npcs)
        {
            if (npc.role == NpcRole::Medic && !medicFound)
            {
                village.player = npc.position;
                village.health = 40;
                Press(village, 'e');
                Require(village.health == 75, "Town medical service failed");
                Press(village, 'e');
                Require(village.health == 75, "Town medic bypassed cooldown");
                medicFound = true;
            }
            if (npc.role == NpcRole::Quartermaster && !shopFound)
            {
                village.player = npc.position;
                village.activities.credits = 40;
                village.reserve = 220;
                Press(village, 'e');
                Require(village.shopOpen, "Quartermaster did not open the shop");
                Press(village, '2');
                Require(village.reserve == 240 && village.activities.credits == 20, "Purchase failed");
                Press(village, '2');
                Require(village.activities.credits == 20, "Full inventory was charged");
                Press(village, 27);
                shopFound = true;
            }
        }
        Require(medicFound && shopFound, "Town support roles missing");
        VerifyOpenWorldActivities(village);
        village.player = village.transportPosition;
        village.activities.Accept(0, village.kills);
        const auto progress = village.CaptureProgress();
        session.Key('e', true);
        session.Key('e', false);
        session.Update(.02f);
        Require(session.inBattle && session.battlefield && session.battlefield->map.Width == 75,
                "Dropship did not enter the larger battlefield");
        auto& battle = *session.battlefield;
        Require(battle.level == progress.level && battle.activities.credits == progress.activities.credits,
                "Departure lost shared progression");
        Require(battle.enemies.size() > 0 && battle.enemies.size() <= 56, "Battlefield horde missing/unbounded");
        const unsigned battleSeed = battle.seed;
        const float oldTime = village.time;
        for (int i = 0; i < 12; ++i)
            session.Update(.02f);
        Require(village.time > oldTime, "Village residents stopped while the player was in battle");
        battle.activities.salvage = 5;
        battle.activities.securedRelays = 2;
        battle.health = 0;
        battle.dead = true;
        session.Key('r', true);
        session.Key('r', false);
        session.Update(.02f);
        Require(!session.inBattle && village.health > 0 && village.activities.salvage == 5 &&
                    village.activities.securedRelays == 2,
                "Evacuation lost recovered supplies or relay progress");
        Require(village.enemies.size() == 100, "Corridor population was lost across world travel");
        for (const auto& enemy : village.enemies)
            Require(!village.IsSafeLocation(enemy.position), "Monster entered a safe village");
        village.player = village.transportPosition;
        session.Key('e', true);
        session.Key('e', false);
        session.Update(.02f);
        Require(session.inBattle && battle.seed == battleSeed && battle.activities.salvage == 5,
                "Re-entry regenerated the battlefield or lost inventory");
    }

    static void VerifyPersistence(Renderer& renderer)
    {
        GameSession session(renderer, false);
        wchar_t directory[MAX_PATH] = {}, file[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, directory);
        Require(GetTempFileNameW(directory, L"kgs", 0, file) != 0, "Cannot create session fixture");
        session.recordPath = file;
        session.persistence = true;

        struct Cleanup
        {
            bool& enabled;
            std::wstring path;

            ~Cleanup()
            {
                enabled = false;
                DeleteFileW(path.c_str());
                DeleteFileW((path + L".bak").c_str());
                DeleteFileW((path + L".tmp").c_str());
            }
        } cleanup{session.persistence, file};

        session.Update(.02f);
        session.village.player = VillageLayout::Center(2);
        session.Update(.02f);
        session.village.activities.credits = 123;
        session.village.activities.salvage = 4;
        session.Key(128, true);
        session.Key(128, false);
        CheckpointRecord saved{};
        bool recovered = false;
        Require(CheckpointStore::Load(file, saved, recovered) && saved.town == 2, "F5 did not save the current town");
        session.village.activities.credits = 999;
        session.village.RestoreTown(0);
        session.Key(129, true);
        session.Key(129, false);
        Require(session.village.activities.credits == 123 && session.village.activities.salvage == 4 &&
                    session.village.RecordTown() == 2,
                "F9 did not restore shared progress and town");
        session.village.player = (VillageLayout::Center(0) + VillageLayout::Center(1)) * .5f;
        session.village.activities.credits = 999;
        session.Key(128, true);
        session.Key(128, false);
        Require(CheckpointStore::Load(file, saved, recovered) && saved.progress.activities.credits == 123,
                "Wilderness save overwrote a valid safe checkpoint");
        session.village.RestoreTown(2);
        {
            std::ofstream broken(file, std::ios::binary | std::ios::trunc);
            broken << "bad";
        }
        session.Key(129, true);
        session.Key(129, false);
        Require(!session.autosaveEnabled && session.village.activities.credits == 999,
                "Invalid session record changed live state or enabled automatic overwrite");
        session.Update(31.f);
        Require(!CheckpointStore::Load(file, saved, recovered), "Autosave overwrote a corrupt record");
        session.Key(128, true);
        session.Key(128, false);
        Require(CheckpointStore::Load(file, saved, recovered) && saved.progress.activities.credits == 999,
                "Explicit save did not recover from an invalid record");
        session.Key(128, true);
        session.ClearInput(); // Focus can be lost before GLFW delivers key-up.
        session.village.activities.credits = 321;
        session.Key(128, true);
        session.Key(128, false);
        Require(CheckpointStore::Load(file, saved, recovered) && saved.progress.activities.credits == 321,
                "F5 remained latched after focus input reset");
        session.Key(129, true);
        session.ClearInput();
        session.village.activities.credits = 654;
        session.Key(129, true);
        session.Key(129, false);
        Require(session.village.activities.credits == 321, "F9 remained latched after focus input reset");
    }

    static void VerifyOpenWorldActivities(LevelOneGame& game)
    {
        game.player = VillageLayout::Center(0);
        const int credits = game.activities.credits;
        Require(!game.activities.Discover(0) && game.activities.credits == credits,
                "Town discovery can be rewarded twice");
        Press(game, 'm');
        Require(game.mapOpen, "M did not open the region map");
        Press(game, 'v');
        Require(game.localMapOpen && game.mapOpen, "V did not open the local facility map");
        const auto mapView = game.MapWindow(true, {}, {140, 140});
        Require(mapView.Contains(game.player), "Local map lost the player");
        int localResidents = 0;
        for (const auto& npc : game.npcs)
            localResidents += mapView.Contains(npc.WorldPosition()) ? 1 : 0;
        Require(localResidents == 20, "Local map does not isolate the current town residents");
        Press(game, 'v');
        Require(!game.localMapOpen && game.mapOpen, "V did not restore the region map");
        Press(game, '2');
        Require(game.mapOpen && game.player.x == VillageLayout::Center(0).x, "Undiscovered town accepted fast travel");
        Press(game, 27);
        game.player = VillageLayout::Center(1);
        game.Update(.02f);
        Require(game.activities.discovered[1] && game.activities.credits == credits + 20,
                "Town discovery did not reward exploration");
        Press(game, 'm');
        Press(game, '1');
        Require(!game.mapOpen && game.player.x == VillageLayout::Center(0).x, "Discovered town travel failed");
        game.player = (VillageLayout::Center(0) + VillageLayout::Center(1)) * .5f;
        Press(game, 'b');
        Require(!game.craftOpen, "Crafting is available in hostile wilderness");
        Press(game, 'm');
        const Vec2 origin = game.player;
        Press(game, '1');
        Require(game.mapOpen && game.player.x == origin.x, "Fast travel escaped hostile wilderness");
        Press(game, 27);
        game.player = VillageLayout::Center(0);
        game.activities.salvage = 5;
        game.reserve = 220;
        Press(game, 'b');
        Press(game, '1');
        Require(game.reserve == 240 && game.activities.salvage == 3, "Craft recipe cost/cap differs");
        Press(game, '1');
        Require(game.activities.salvage == 3, "Full ammunition consumed material");
        game.activities.credits = 15;
        game.health = 1;
        game.armor = 0;
        Press(game, '4');
        Require(game.health == game.MaximumHealth() && game.armor == game.MaximumArmor() &&
                    game.activities.credits == 0,
                "Rest failed");
        Press(game, 'b');
        game.activities.contracts[0].claimed = true;
        game.DiscussContract(0);
        const int baseline = game.kills;
        game.DiscussContract(0);
        Require(game.activities.credits == 0, "Incomplete repeat bounty awarded credits");
        game.kills = baseline + 12;
        game.DiscussContract(0);
        Require(game.activities.credits == 90 && game.activities.bountiesCompleted == 1, "Repeat bounty reward failed");
        game.DiscussContract(0);
        Require(game.activities.bountyAccepted && game.activities.BountyProgress(game.kills) == 0 &&
                    game.activities.credits == 90,
                "Repeat bounty reused previous kills");
        game.items.clear();
        game.items.push_back({game.player, LevelOneGame::ItemKind::Salvage});
        auto& drop = game.items.push_back({game.player, LevelOneGame::ItemKind::Ammo});
        drop.remaining = .01f;
        game.Update(.02f);
        Require(game.items.size() == 1 && game.items[0].kind == LevelOneGame::ItemKind::Salvage,
                "Drop expiry removed a permanent exploration cache");
        game.items.clear();
    }
};
