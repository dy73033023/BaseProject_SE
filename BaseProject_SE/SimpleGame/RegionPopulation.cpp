#include "stdafx.h"
#include "LevelOneGame.h"
#include "VillageEnvironment.h"
#include "Profiler.h"
#include "WorldMonitor.h"

std::string LevelOneGame::VillageAtmosphere(const std::string& townId) const
{
    PROFILE_SCOPE("village.atmosphere_sample");
    int town = 0;
    for (; town < VillageLayout::Count; ++town)
        if (townId == VillageLayout::Id(town))
            break;
    if (town == VillageLayout::Count)
        return "{}";
    int population = 0, active = 0, services = 0, hostile = 0;
    for (const NpcActor& npc : npcs)
    {
        if (npc.homeTown != townId || npc.health <= 0)
            continue;
        ++population;
        if (npc.state == "working" || npc.state == "patrolling" || npc.state == "talking" || npc.state == "alert")
            ++active;
        if (npc.role == NpcRole::Quartermaster || (npc.role == NpcRole::Medic && npc.serviceCooldown <= 0))
            ++services;
    }
    for (const Enemy& enemy : enemies)
    {
        const Vec2 delta = enemy.position - VillageLayout::Center(town);
        if (enemy.health > 0 && delta.x * delta.x + delta.y * delta.y < 2200 * 2200)
            ++hostile;
    }
    const char* mood = hostile >= 8 ? "tense" : active >= 10 ? "busy" : "calm";
    std::ostringstream out;
    out << "{\"theme\":" << MonitorJson::String(MonitorJson::Utf8(VillageLayout::Theme(town)))
        << ",\"mood\":" << MonitorJson::String(mood) << ",\"population\":" << population << ",\"active\":" << active
        << ",\"support_ready\":" << services << ",\"nearby_monsters\":" << hostile << "}";
    return out.str();
}

bool LevelOneGame::IsSafeLocation(Vec2 position) const
{
    return definition.safeVillage && (!definition.linkedVillages || VillageLayout::Find(position) >= 0);
}

void LevelOneGame::BuildWildernessPopulation()
{
    PROFILE_SCOPE("wilderness.build_population");
    wildernessSpawns.clear();
    respawnTickets.clear();
    if (!definition.linkedVillages)
        return;
    for (Vec2 p : map.Floors())
    {
        if (VillageLayout::BetweenVillages(p) && navigation.Reachable(p) && !scene.Blocked(p, 18))
            wildernessSpawns.push_back(p);
    }
    for (int i = 0; i < 100; ++i)
    {
        if (!SpawnWildernessEnemy({}, true))
            respawnTickets.push_back({{}, .75f});
    }
    PROFILE_COUNT("wilderness.spawn_candidate_count", wildernessSpawns.size());
}

bool LevelOneGame::SpawnWildernessEnemy(Vec2 avoid, bool initial)
{
    PROFILE_SCOPE("wilderness.spawn");
    if (wildernessSpawns.empty() || enemies.size() >= 100)
        return false;
    std::uniform_int_distribution<size_t> choose(0, wildernessSpawns.size() - 1);
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        const Vec2 position = wildernessSpawns[choose(random)];
        const Vec2 old = position - avoid, delta = position - player;
        if (!initial)
        {
            const Vec2 screen = CameraView::ToScreen(Project(position));
            const bool visible = screen.x > -100 && screen.x < 1380 && screen.y > -120 && screen.y < 920;
            if (old.x * old.x + old.y * old.y < 480 * 480 || delta.x * delta.x + delta.y * delta.y < 700 * 700 ||
                visible)
                continue;
        }
        bool occupied = false;
        for (const Enemy& enemy : enemies)
        {
            const Vec2 distance = enemy.position - position;
            occupied = occupied || distance.x * distance.x + distance.y * distance.y < 60 * 60;
        }
        if (occupied)
            continue;
        Enemy enemy;
        enemy.position = position;
        enemy.elite = random() % 8 == 0;
        enemy.health = enemy.maximumHealth = enemy.elite ? 160.f : 65.f;
        enemies.push_back(enemy);
        return true;
    }
    return false;
}

void LevelOneGame::UpdateWildernessPopulation(float dt)
{
    PROFILE_SCOPE("wilderness.respawn_update");
    for (auto ticket = respawnTickets.begin(); ticket != respawnTickets.end();)
    {
        ticket->remaining -= dt;
        if (ticket->remaining <= 0)
        {
            if (SpawnWildernessEnemy(ticket->defeatedAt, false))
            {
                ticket = respawnTickets.erase(ticket);
                continue;
            }
            ticket->remaining = .25f;
        }
        ++ticket;
    }
    PROFILE_COUNT("wilderness.live_count", enemies.size());
    PROFILE_COUNT("wilderness.pending_respawn_count", respawnTickets.size());
}
