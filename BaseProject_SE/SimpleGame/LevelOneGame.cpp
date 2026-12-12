#include "stdafx.h"
#include "Profiler.h"
#include "LevelOneGame.h"
#include "WorldMonitor.h"
#include "VillageEnvironment.h"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace
{
    const Color White(.85f, .88f, .83f), Gold(.93f, .71f, .35f), Muted(.51f, .62f, .60f);
    const int MaximumLevel = 5;

    float Length(Vec2 value)
    {
        return std::sqrt(value.x * value.x + value.y * value.y);
    }

    Vec2 Unit(Vec2 value)
    {
        const float length = Length(value);
        return length > .001f ? value * (1.f / length) : Vec2();
    }

    unsigned char NormalizeKey(unsigned char key)
    {
        return key >= 'A' && key <= 'Z' ? key + ('a' - 'A') : key;
    }
} // namespace

LevelOneGame::LevelOneGame(Renderer& target, unsigned int fixedSeed, LevelDefinition definition)
    : definition(std::move(definition)), renderer(target), fixedSeed(fixedSeed)
{
    scene.projectToScreen = [this](Vec2 world)
    {
        const Vec2 relative = world - camera;
        return CameraView::ToScreen({640 + (relative.x - relative.y) * .8f, 435 + (relative.x + relative.y) * .4f});
    };
    enemies.draw = [this](const Enemy& actor)
    {
        DrawActor(actor, 2);
    };
    items.draw = [this](const Item& actor)
    {
        DrawActor(actor, 1);
    };
    effects.draw = [this](const Effect& actor)
    {
        DrawEffect(actor);
    };
    outposts.draw = [this](const Outpost& actor)
    {
        DrawActor(actor, 5);
        const bool defended = actor.slot >= 0 && actor.slot < int(activities.defendedRelays.size()) &&
                              activities.defendedRelays[actor.slot];
        const Vec2 screen = Project(actor.position);
        renderer.Text(screen.x - 60, screen.y - 145,
                      relayDefense.anchor == actor.Id() ? L"통신 거점 · 방어 중"
                      : defended                        ? L"통신 거점 · 방어 완료"
                      : actor.secured                   ? L"통신 거점 · E 방어"
                                                        : L"통신 거점 · E 복구",
                      actor.secured ? Muted : Gold, .65f);
    };
    outposts.added = [this](Outpost& outpost)
    {
        Actor& area = scene.Create("Exploration.RelayDefenseArea", ActorLayer::GroundDetail, {}, outpost.Id());
        area.renderHalfSize = {500, 260};
        area.draw = [this](const Actor& actor)
        {
            DrawRelayDefenseArea(actor);
        };
    };
    npcs.draw = [this](const NpcActor& npc)
    {
        DrawNpc(npc);
    };
    playerActor.draw = [this](const Actor& actor)
    {
        DrawActor(actor, 3);
    };
    worldRoot.update = [this](float dt)
    {
        UpdateGameplay(dt);
    };
    scene.Create("LevelOne.HUD", ActorLayer::UserInterface).draw = [this](const Actor& actor)
    {
        renderer.SetScreenOffset(actor.WorldPosition());
        DrawHud();
        renderer.SetScreenOffset({});
    };
    scene.Create("LevelOne.FrameStats", ActorLayer::Overlay).draw = [this](const Actor& actor)
    {
        renderer.SetScreenOffset(actor.WorldPosition());
        const bool menuOpen = journalOpen || shopOpen || craftOpen || mapOpen || statsOpen || paused || dead;
        renderer.DrawFrameStats(menuOpen ? Vec2(850, 20) : Vec2(850, 208));
        renderer.SetScreenOffset({});
    };
    if (this->definition.createEnvironment)
    {
        environment = this->definition.createEnvironment({renderer, scene, sceneryRoot, map, player, camera, time});
    }
    Reset();
}

float LevelOneGame::MaximumHealth() const
{
    return 100.f + (level - 1) * 15.f + vitality * 20.f;
}

float LevelOneGame::MaximumArmor() const
{
    return 100.f + (level - 1) * 10.f + protection * 20.f;
}

float LevelOneGame::AttackDamage() const
{
    return 22.f + (level - 1) * 4.f + power * 5.f;
}

int LevelOneGame::RequiredExperience() const
{
    return 100 + (level - 1) * 50;
}

void LevelOneGame::Notify(const std::wstring& text)
{
    toast = text;
    toastTime = 5;
}

void LevelOneGame::Reset()
{
    PROFILE_SCOPE("level.reset");
    monitoredNpcs.clear();
    Profiler::Get().Context(definition.id, fixedSeed, "loading");
    seed = fixedSeed ? fixedSeed : std::random_device{}();
    random.seed(seed);
    if (environment)
        environment->Build();
    else
    {
        map.Generate(seed);
        BuildScene();
    }
    RebuildNavigation();
    player = camera = map.Spawn();
    checkpoint = player;
    BuildTransport();
    if (definition.safeVillage)
        RebuildNavigation();
    navigation.UpdateTarget(player);
    if (environment)
        map.RestrictToReachable(navigation);
    BuildMinimap();
    BuildOutposts();
    BuildNpcs();
    enemies.clear();
    items.clear();
    effects.clear();
    level = 1;
    experience = totalExperience = points = kills = power = vitality = protection = 0;
    health = armor = 100;
    magazine = 24;
    reserve = 144;
    grenades = 3;
    time = shotCooldown = meleeCooldown = reloadTime = parryTime = parryCooldown = 0;
    dodgeTime = dodgeCooldown = damageDelay = injury = spawnTime = navigationTime = 0;
    hitReadouts = {};
    nextHitReadout = 0;
    hitConfirmTime = 0;
    hitConfirmLethal = false;
    intro = false;
    journalOpen = shopOpen = mapOpen = craftOpen = false;
    shopkeeper = 0;
    activities = WorldActivities{};
    trackedActivity = 0;
    relayDefense = {};
    localMapOpen = false;
    paused = statsOpen = dead = completed = false;
    ClearInput();

    // Supplies occupy the same reachable cell centers used by actors.
    std::vector<Vec2> locations = map.Floors();
    std::shuffle(locations.begin(), locations.end(), random);
    for (int i = 0; i < (definition.safeVillage ? 0 : 36) && i < int(locations.size()); ++i)
    {
        items.push_back({locations[i], static_cast<ItemKind>(i % 4)});
    }
    if (!definition.safeVillage)
        items.push_back({player + Vec2(96, 0), ItemKind::Ammo});
    wave = 1;
    travelRequested = false;
    if (!definition.safeVillage)
    {
        BuildActivities();
        SpawnEnemies(32);
    }
    BuildWildernessPopulation();
    Notify(definition.safeVillage ? L"회색 보루 · 의무소 / 보급창고 / 지휘소에서 준비 후 동쪽 수송 관문에서 E 이동"
                                  : L"전장 진입 · 군체가 몰려옵니다. 수송 관문에서 E를 누르면 마을로 귀환합니다.");
}

void LevelOneGame::BuildOutposts()
{
    PROFILE_SCOPE("exploration.build_outposts");
    outposts.clear();
    if (definition.safeVillage)
        return;
    std::vector<Vec2> eligible;
    for (Vec2 point : map.Floors())
    {
        if (navigation.Reachable(point) && !scene.Blocked(point, 18))
            eligible.push_back(point);
    }
    // Farthest-point sampling spreads objectives across reachable terrain without consuming combat RNG.
    for (int index = 0; index < 3; ++index)
    {
        Vec2 selected;
        float best = map.CellSize * 3;
        for (Vec2 candidate : eligible)
        {
            float distance = Length(candidate - map.Spawn());
            for (const Outpost& outpost : outposts)
            {
                distance = std::min(distance, Length(candidate - outpost.position));
            }
            if (distance > best)
            {
                selected = candidate;
                best = distance;
            }
        }
        if (best <= map.CellSize * 3)
        {
            break;
        }
        outposts.push_back(Outpost(selected, index));
    }
    PROFILE_COUNT("exploration.outpost_count", outposts.size());
}

int LevelOneGame::SecuredOutposts() const
{
    int count = 0;
    for (const Outpost& outpost : outposts)
    {
        count += outpost.secured ? 1 : 0;
    }
    return count;
}

bool LevelOneGame::InteractOutpost()
{
    PROFILE_SCOPE("exploration.interact");
    for (Outpost& outpost : outposts)
    {
        const int slot = outpost.slot;
        if (Length(outpost.position - player) >= 110 || !scene.ClearLine(player, outpost.position))
        {
            continue;
        }
        for (const NpcActor& npc : npcs)
        {
            if (Length(npc.position - player) < Length(outpost.position - player) &&
                scene.ClearLine(player, npc.position))
            {
                return false;
            }
        }
        for (const Enemy& enemy : enemies)
        {
            if (enemy.health > 0 && Length(enemy.position - outpost.position) < 300 &&
                scene.ClearLine(outpost.position, enemy.position))
            {
                Notify(L"거점 주변의 적을 먼저 제거하십시오.");
                return true;
            }
        }
        checkpoint = outpost.position;
        if (!outpost.secured)
        {
            outpost.secured = true;
            if (slot < int(activities.recoveredRelays.size()))
                activities.recoveredRelays[slot] = true;
            activities.securedRelays = SecuredOutposts();
            GainExperience(80);
            reserve = std::min(240, reserve + 48);
            Notify(L"통신 복구 · 경험치 80 / 탄약 최대 48 · 다시 E: 선택형 거점 방어 / I 성장 확인");
        }
        else
        {
            StartRelayDefense(outpost, slot);
        }
        return true;
    }
    return false;
}

void LevelOneGame::Respawn()
{
    PROFILE_SCOPE("gameplay.respawn");
    player = camera = checkpoint;
    navigation.UpdateTarget(player);
    health = MaximumHealth();
    armor = MaximumArmor();
    magazine = 24;
    reserve = std::max(reserve, 72);
    grenades = std::max(grenades, 1);
    dead = false;
    damageDelay = injury = reloadTime = dodgeTime = parryTime = 0;
    hitReadouts = {};
    hitConfirmTime = 0;
    enemies.RemoveIf(
        [&](const Enemy& enemy)
        {
            return Length(enemy.position - player) < 420;
        });
    ClearInput();
    Notify(L"등록된 재출발 지점에서 재정비했습니다. 경험치와 능력치는 유지됩니다.");
}

void LevelOneGame::ClearInput()
{
    for (bool& key : keys)
    {
        key = false;
    }
    firing = moving = false;
}

void LevelOneGame::Aim(Vec2 screen)
{
    aim = screen;
}

void LevelOneGame::Mouse(int button, bool down)
{
    PROFILE_SCOPE("input.mouse");
    if (button == 0)
    {
        firing =
            down && !intro && !paused && !statsOpen && !journalOpen && !shopOpen && !mapOpen && !craftOpen && !dead;
    }
}

void LevelOneGame::Key(unsigned char key, bool down)
{
    PROFILE_SCOPE("input.key");
    key = NormalizeKey(key);
    const bool pressed = down && !keys[key];
    keys[key] = down;
    if (!pressed)
    {
        return;
    }

    if (dead)
    {
        if (key == 'r')
        {
            if (definition.safeVillage)
                Respawn();
            else
                travelRequested = true;
        }
        return;
    }

    if (key == 27)
    {
        if (journalOpen || shopOpen || mapOpen || craftOpen)
        {
            journalOpen = shopOpen = mapOpen = craftOpen = false;
        }
        else if (statsOpen)
        {
            statsOpen = false;
        }
        else
        {
            paused = !paused;
        }
        ClearInput();
        return;
    }

    if ((key == 'm' || key == 'b') && !paused)
    {
        if (key == 'b' && (!definition.linkedVillages || VillageLayout::Find(player) < 0))
        {
            Notify(L"제작과 휴식은 안전 마을 안에서 이용하십시오.");
            return;
        }
        const bool opening = key == 'm' ? !mapOpen : !craftOpen;
        mapOpen = key == 'm' && opening;
        craftOpen = key == 'b' && opening;
        journalOpen = shopOpen = statsOpen = false;
        ClearInput();
        return;
    }

    if (mapOpen && key == 'v')
    {
        localMapOpen = !localMapOpen;
        return;
    }
    if (mapOpen || craftOpen)
    {
        if (key >= '1' && key <= '5')
        {
            if (mapOpen)
                TravelToTown(key - '1');
            else
                CraftSupply(key - '0');
        }
        return;
    }

    if ((key == '\t' || key == 'j') && !paused)
    {
        if (shopOpen)
            shopOpen = false;
        else
            journalOpen = !journalOpen;
        statsOpen = false;
        ClearInput();
        return;
    }

    if (journalOpen || shopOpen)
    {
        if (shopOpen && key >= '1' && key <= '3')
            BuySupply(key - '0');
        return;
    }

    if (key == 'i' && !paused)
    {
        statsOpen = !statsOpen;
        ClearInput();
        return;
    }

    if (statsOpen)
    {
        if (key >= '1' && key <= '3')
        {
            SpendPoint(key - '0');
        }
        return;
    }

    if (paused)
    {
        return;
    }

    if (key == 'f')
    {
        Melee();
    }
    else if (key == 'e')
    {
        Interact();
    }
    else if (key == 't')
    {
        trackedActivity = (trackedActivity + 1) % 4;
        Notify(L"추적 목표 변경 · T로 의뢰/마을 탐험 선택 · Tab에서 세부 목표 확인");
    }
    else if (key == 'g')
    {
        ThrowGrenade();
    }
    else if (key == 'r' && magazine < 24 && reserve > 0 && reloadTime <= 0)
    {
        reloadTime = 1.4f;
    }
    else if (key == 'c' && parryCooldown <= 0)
    {
        parryTime = .45f;
        parryCooldown = 1.1f;
    }
    else if (key == ' ' && dodgeCooldown <= 0)
    {
        dodgeDirection = facing;
        dodgeTime = .22f;
        dodgeCooldown = .9f;
    }
}

Vec2 LevelOneGame::Project(Vec2 world, float height) const
{
    const Vec2 relative = world + scene.DrawingParentOffset() - camera;
    return {640 + (relative.x - relative.y) * .8f, 435 + (relative.x + relative.y) * .4f - height};
}

Vec2 LevelOneGame::AimDirection() const
{
    const Vec2 delta = CameraView::FromScreen(aim) - Project(player, 45);
    const Vec2 direction = Unit({delta.x / .8f + delta.y / .4f, delta.y / .4f - delta.x / .8f});
    return Length(direction) > .01f ? direction : facing;
}

void LevelOneGame::Move(Vec2& position, Vec2 delta)
{
    PROFILE_SCOPE("gameplay.move");
    const Vec2 horizontal = position + Vec2(delta.x, 0);
    if (horizontal.x >= 18 && horizontal.y >= 18 && horizontal.x <= map.Width * map.CellSize - 18 &&
        horizontal.y <= map.Width * map.CellSize - 18 && !scene.Blocked(horizontal, 18))
    {
        position = horizontal;
    }
    const Vec2 vertical = position + Vec2(0, delta.y);
    if (vertical.x >= 18 && vertical.y >= 18 && vertical.x <= map.Width * map.CellSize - 18 &&
        vertical.y <= map.Width * map.CellSize - 18 && !scene.Blocked(vertical, 18))
    {
        position = vertical;
    }
}

void LevelOneGame::SpawnEnemies(int count)
{
    PROFILE_SCOPE("gameplay.spawn");
    if (definition.safeVillage)
        return;
    std::vector<Vec2> floors;
    for (Vec2 position : map.Floors())
    {
        const Vec2 delta = position - player;
        const float squared = delta.x * delta.x + delta.y * delta.y;
        const Vec2 screen = CameraView::ToScreen(Project(position));
        const bool outsideView = screen.x < -100 || screen.x > 1380 || screen.y < -100 || screen.y > 900;
        if (outsideView && squared >= 780 * 780 && squared <= 1700 * 1700 && navigation.Reachable(position))
            floors.push_back(position);
    }
    if (floors.empty())
        return;
    std::uniform_int_distribution<int> choose(0, int(floors.size()) - 1);
    for (int attempt = 0; attempt < 300 && count > 0 && enemies.size() < 56; ++attempt)
    {
        const Vec2 position = floors[choose(random)];
        const float distance = Length(position - player);
        if (distance < 780 || distance > 1700 || scene.Blocked(position, 18))
        {
            continue;
        }

        bool occupied = false;
        for (const Enemy& enemy : enemies)
        {
            occupied = occupied || Length(position - enemy.position) < 48;
        }
        if (occupied)
        {
            continue;
        }

        Enemy enemy;
        enemy.position = position;
        enemy.elite = random() % 5 == 0;
        enemy.health = enemy.maximumHealth = enemy.elite ? 160.f : 65.f;
        enemies.push_back(enemy);
        --count;
    }
}

void LevelOneGame::GainExperience(int amount)
{
    PROFILE_SCOPE("progression.experience");
    totalExperience += amount;
    if (level >= MaximumLevel)
    {
        return;
    }

    experience += amount;
    while (level < MaximumLevel && experience >= RequiredExperience())
    {
        experience -= RequiredExperience();
        ++level;
        ++points;
        health = std::min(MaximumHealth(), health + 15);
        armor = std::min(MaximumArmor(), armor + 10);
        Notify(L"레벨 " + std::to_wstring(level) + L" 달성 · 공격력 +4 / 체력 +15 / 방어구 +10 · I로 성장 포인트 배분");
    }

    if (level == MaximumLevel)
    {
        experience = 0;
    }
}

void LevelOneGame::SpendPoint(int choice)
{
    PROFILE_SCOPE("progression.spend_point");
    if (points <= 0)
    {
        return;
    }

    --points;
    if (choice == 1)
    {
        ++power;
    }
    else if (choice == 2)
    {
        ++vitality;
        health += 20;
    }
    else
    {
        ++protection;
        armor += 20;
    }

    if (level == MaximumLevel && points == 0)
    {
        completed = true;
        Notify(L"성장 포인트 배분 완료 · 의뢰와 자유 탐험은 계속할 수 있습니다.");
    }
}

void LevelOneGame::Hit(Enemy& enemy, float damage)
{
    PROFILE_SCOPE("combat.hit");
    if (enemy.health <= 0)
    {
        return;
    }

    if (!std::isfinite(damage) || damage <= 0)
        return;
    const int dealt = std::max(1, int(std::ceil(std::min(damage, enemy.health))));
    enemy.health -= damage;
    hitReadouts[nextHitReadout] = {enemy.WorldPosition(), .7f, dealt, enemy.health <= 0};
    nextHitReadout = (nextHitReadout + 1) % hitReadouts.size();
    // Keep a lethal confirmation visible when a blast hits several targets at once.
    hitConfirmLethal = (hitConfirmTime > 0 && hitConfirmLethal) || enemy.health <= 0;
    hitConfirmTime = .18f;
    PROFILE_COUNT("combat.confirmed_hit_count", 1);
    enemy.engaged = true;
    enemy.flash = .16f;
    if (enemy.health > 0)
    {
        return;
    }

    ++kills;
    if (definition.linkedVillages)
        respawnTickets.push_back({enemy.position, .75f});
    GainExperience(enemy.elite ? 50 : 20);
    if (items.size() < 100)
    {
        Item& drop = items.push_back({enemy.position, static_cast<ItemKind>(random() % 5)});
        drop.remaining = 120;
    }
}

void LevelOneGame::Damage(float damage)
{
    PROFILE_SCOPE("combat.damage");
    if (dodgeTime > 0 || dead)
    {
        return;
    }

    const float absorbed = std::min(armor, damage);
    armor -= absorbed;
    health -= damage - absorbed;
    damageDelay = 0;
    injury = .75f;
    if (health <= 0)
    {
        health = 0;
        dead = true;
        CancelRelayDefense(false);
        ClearInput();
    }
}

void LevelOneGame::Shoot()
{
    PROFILE_SCOPE("combat.shoot");
    if (shotCooldown > 0 || reloadTime > 0 || dodgeTime > 0)
    {
        return;
    }
    if (magazine <= 0)
    {
        if (reserve > 0)
        {
            reloadTime = 1.4f;
        }
        return;
    }

    --magazine;
    shotCooldown = .16f;
    facing = AimDirection();
    Vec2 end = player;
    for (float distance = 8; distance <= 760; distance += 8)
    {
        const Vec2 sample = player + facing * distance;
        if (scene.Blocked(sample, 2))
        {
            break;
        }
        end = sample;
    }

    float closest = Length(end - player);
    Enemy* hit = nullptr;
    for (Enemy& enemy : enemies)
    {
        if (enemy.health <= 0)
        {
            continue;
        }
        const Vec2 relative = enemy.position - player;
        const float along = relative.x * facing.x + relative.y * facing.y;
        if (along > 0 && along < closest && Length(relative - facing * along) < (enemy.elite ? 30 : 23))
        {
            hit = &enemy;
            closest = along;
        }
    }

    if (hit)
    {
        Hit(*hit, AttackDamage());
        end = player + facing * closest;
    }
    effects.push_back({player, end, .12f, false});
}

void LevelOneGame::Melee()
{
    if (IsSafeLocation(player))
    {
        Notify(L"마을은 안전 지역입니다. 동쪽 수송 관문에서 전장에 출격하십시오.");
        return;
    }
    PROFILE_SCOPE("combat.melee");
    if (meleeCooldown > 0 || dodgeTime > 0)
    {
        return;
    }
    meleeCooldown = .55f;
    facing = AimDirection();
    for (Enemy& enemy : enemies)
    {
        const Vec2 relative = enemy.position - player;
        const Vec2 direction = Unit(relative);
        if (Length(relative) < 125 && direction.x * facing.x + direction.y * facing.y > -.15f &&
            scene.ClearLine(player, enemy.position))
        {
            Hit(enemy, AttackDamage() * 1.8f);
            enemy.stagger = .45f;
        }
    }
    effects.push_back({player, player + facing * 110, .18f, false, true});
}

void LevelOneGame::ThrowGrenade()
{
    if (IsSafeLocation(player))
    {
        Notify(L"마을은 안전 지역입니다. 동쪽 수송 관문에서 전장에 출격하십시오.");
        return;
    }
    PROFILE_SCOPE("combat.grenade");
    if (grenades <= 0)
    {
        Notify(L"수류탄 보급품이 필요합니다.");
        return;
    }

    --grenades;
    const Vec2 direction = AimDirection();
    Vec2 target = player;
    for (float distance = 8; distance <= 300; distance += 8)
    {
        if (scene.Blocked(player + direction * distance, 2))
        {
            break;
        }
        target = player + direction * distance;
    }
    // The delayed effect detonates in Update, and wall visibility limits splash damage.
    effects.push_back({player, target, .65f, true});
}

bool LevelOneGame::CanAcquire(const Item& item) const
{
    switch (item.kind)
    {
    case ItemKind::Health:
        return health < MaximumHealth();
    case ItemKind::Armor:
        return armor < MaximumArmor();
    case ItemKind::Ammo:
        return reserve < 240;
    case ItemKind::Grenade:
        return grenades < 5;
    case ItemKind::Salvage:
        return true;
    }
    return false;
}

void LevelOneGame::Interact()
{
    PROFILE_SCOPE("gameplay.interact");
    if (InteractTransport())
        return;
    for (Enemy& enemy : enemies)
    {
        if (enemy.health > 0 && enemy.health <= enemy.maximumHealth * .3f && Length(enemy.position - player) < 110 &&
            scene.ClearLine(player, enemy.position))
        {
            Hit(enemy, enemy.health);
            armor = std::min(MaximumArmor(), armor + 35);
            Notify(L"처형 · 방어구 35 회복");
            return;
        }
    }

    auto nearest = items.end();
    float distanceSquared = 95 * 95;
    bool fullSupplyNearby = false;
    for (auto item = items.begin(); item != items.end(); ++item)
    {
        const Vec2 delta = item->WorldPosition() - player;
        const float current = delta.x * delta.x + delta.y * delta.y;
        if (current >= 95 * 95)
            continue;
        if (!CanAcquire(*item))
        {
            if (!fullSupplyNearby && scene.ClearLine(player, item->WorldPosition()))
                fullSupplyNearby = true;
            continue;
        }
        if (current < distanceSquared && scene.ClearLine(player, item->WorldPosition()))
        {
            nearest = item;
            distanceSquared = current;
        }
    }
    if (nearest == items.end())
    {
        if (!InteractOutpost() && !InteractNpc())
        {
            Notify(fullSupplyNearby ? L"이미 가득 찬 보급품입니다. 필요한 품목만 회수하며 보급품은 바닥에 남습니다."
                                    : L"보급품, 약해진 적, 통신 거점 또는 NPC에 접근하십시오.");
        }
        return;
    }

    bool acquired = false;
    if (nearest->kind == ItemKind::Health && health < MaximumHealth())
    {
        health = std::min(MaximumHealth(), health + 45);
        acquired = true;
        Notify(L"의료 보급품 획득 · 체력 45 회복");
    }
    else if (nearest->kind == ItemKind::Armor && armor < MaximumArmor())
    {
        armor = std::min(MaximumArmor(), armor + 50);
        acquired = true;
        Notify(L"방어구 보급품 획득 · 방어구 50 회복");
    }
    else if (nearest->kind == ItemKind::Ammo && reserve < 240)
    {
        reserve = std::min(240, reserve + 48);
        acquired = true;
        Notify(L"탄약 획득 · 예비 탄약 48 보충");
    }
    else if (nearest->kind == ItemKind::Grenade && grenades < 5)
    {
        ++grenades;
        acquired = true;
        Notify(L"수류탄 획득");
    }

    if (!acquired && nearest->kind == ItemKind::Salvage)
    {
        ++activities.salvage;
        activities.credits += 5;
        acquired = true;
        Notify(L"폐허 물자 회수 · 물자 +1 / 보급 증서 +5 · 정찰병 의뢰에 전달할 수 있습니다.");
    }

    if (acquired)
    {
        PROFILE_COUNT("economy.pickup_acquired_count", 1);
        if (nearest->cacheIndex >= 0 && nearest->cacheIndex < int(activities.recoveredCaches.size()))
            activities.recoveredCaches[nearest->cacheIndex] = true;
        items.erase(nearest);
    }
    else if (!InteractOutpost() && !InteractNpc())
    {
        Notify(L"이미 가득 차 있습니다. 보급품은 바닥에 남습니다.");
    }
}

void LevelOneGame::UpdateEnemies(float dt)
{
    PROFILE_SCOPE("ai.update");
    navigationTime -= dt;
    const bool safePlayer = definition.linkedVillages && IsSafeLocation(player);

    for (Enemy& enemy : enemies)
    {
        if (enemy.health <= 0 || dead)
        {
            continue;
        }

        enemy.cooldown = std::max(0.f, enemy.cooldown - dt);
        enemy.flash = std::max(0.f, enemy.flash - dt);
        enemy.stagger = std::max(0.f, enemy.stagger - dt);
        if (enemy.stagger > 0)
        {
            continue;
        }

        const float distance = Length(enemy.position - player);
        if (definition.linkedVillages)
        {
            if (safePlayer || distance > 1500 || (!enemy.engaged && distance > 700))
            {
                enemy.windup = 0;
                enemy.engaged = false;
                continue;
            }
            enemy.engaged = true;
        }
        if (enemy.windup > 0)
        {
            enemy.windup -= dt;
            if (enemy.windup <= 0)
            {
                enemy.cooldown = 1.35f;
                if (distance < 95 && scene.ClearLine(enemy.position, player))
                {
                    if (parryTime > 0)
                    {
                        enemy.stagger = 1.4f;
                        Hit(enemy, AttackDamage());
                        armor = std::min(MaximumArmor(), armor + 12);
                        Notify(L"패링 성공 · 적 경직 / 방어구 회복");
                    }
                    else
                    {
                        Damage(enemy.elite ? 32.f : 18.f);
                    }
                }
            }
        }
        else if (distance < 72 && enemy.cooldown <= 0 && scene.ClearLine(enemy.position, player))
        {
            enemy.windup = enemy.elite ? .7f : .55f;
        }
        else if (distance > 52)
        {
            const Vec2 screen = CameraView::ToScreen(Project(enemy.position));
            const bool onScreen = screen.x > -160 && screen.x < 1440 && screen.y > -180 && screen.y < 980;
            enemy.movementTime += dt;
            if (!onScreen && enemy.movementTime < .1f)
                continue;
            const float movementDt = std::min(.12f, enemy.movementTime);
            enemy.movementTime = 0;
            PROFILE_COUNT("ai.enemy_movement_count", 1);
            // Rebuild the shared flow field only when a pursuing enemy needs it.
            // A safe town or an empty combat area needs no player-target search.
            if (navigationTime <= 0)
            {
                navigation.UpdateTarget(player);
                navigationTime = .2f;
                PROFILE_COUNT("ai.navigation_request_count", 1);
            }
            const Vec2 direction = Unit(navigation.Waypoint(enemy.position) - enemy.position);
            Vec2 next = enemy.position;
            Move(next, direction * (enemy.elite ? 95.f : 120.f) * movementDt);
            if (!definition.linkedVillages || !IsSafeLocation(next))
                enemy.position = next;
        }
    }
}

void LevelOneGame::UpdateGameplay(float dt)
{
    PROFILE_SCOPE("gameplay.update");
    PROFILE_COUNT("exploration.secured_count", SecuredOutposts());
    if (intro || paused || statsOpen || journalOpen || shopOpen || mapOpen || craftOpen || dead)
    {
        return;
    }

    hitConfirmTime = std::max(0.f, hitConfirmTime - dt);
    for (HitReadout& readout : hitReadouts)
        readout.remaining = std::max(0.f, readout.remaining - dt);
    time += dt;
    damageDelay += dt;
    for (float* timer :
         {&shotCooldown, &meleeCooldown, &parryTime, &parryCooldown, &dodgeTime, &dodgeCooldown, &toastTime, &injury})
    {
        *timer = std::max(0.f, *timer - dt);
    }

    if (damageDelay > 5)
    {
        armor = std::min(MaximumArmor(), armor + dt * 12);
    }
    if (reloadTime > 0)
    {
        reloadTime -= dt;
        if (reloadTime <= 0)
        {
            const int transferred = std::min(24 - magazine, reserve);
            magazine += transferred;
            reserve -= transferred;
        }
    }

    const float horizontal = float(keys['d']) - float(keys['a']);
    const float vertical = float(keys['s']) - float(keys['w']);
    const Vec2 direction = Unit({horizontal + vertical, vertical - horizontal});
    moving = Length(direction) > .01f;
    if (moving)
    {
        facing = direction;
    }
    Move(player, dodgeTime > 0 ? dodgeDirection * (730.f * dt) : direction * (240.f * dt));
    if (definition.linkedVillages)
    {
        const int town = VillageLayout::Find(player);
        if (town >= 0)
        {
            checkpoint = VillageLayout::Center(town);
            if (activities.Discover(town))
            {
                GainExperience(40);
                PROFILE_COUNT("exploration.town_discovered_count", 1);
                Notify(std::wstring(VillageLayout::Name(town)) + L" 발견 · 경험치 40 / 증서 20 · M 빠른 이동 개방");
            }
        }
    }
    camera = camera + (player - camera) * std::min(1.f, dt * 8);
    if (firing && !IsSafeLocation(player))
    {
        Shoot();
    }

    for (Effect& effect : effects)
    {
        const float previous = effect.life;
        effect.life -= dt;
        if (effect.explosion && previous > .25f && effect.life <= .25f)
        {
            for (Enemy& enemy : enemies)
            {
                if (Length(enemy.position - (effect.to + effect.position - effect.from)) < 180 &&
                    scene.ClearLine((effect.to + effect.position - effect.from), enemy.position))
                {
                    Hit(enemy, AttackDamage() * 4);
                }
            }
        }
    }
    effects.RemoveIf(
        [](const Effect& effect)
        {
            return effect.life <= 0;
        });

    UpdateEnemies(dt);
    UpdateRelayDefense(dt);
    UpdateNpcs(dt);
    for (Item& item : items)
    {
        if (item.remaining >= 0)
            item.remaining = std::max(0.f, item.remaining - dt);
    }
    items.RemoveIf(
        [](const Item& item)
        {
            if (item.remaining != 0)
                return false;
            PROFILE_COUNT("economy.expired_drop_count", 1);
            return true;
        });
    enemies.RemoveIf(
        [](const Enemy& enemy)
        {
            return enemy.health <= 0;
        });
    spawnTime -= dt;
    if (definition.linkedVillages)
        UpdateWildernessPopulation(dt);
    if (!definition.safeVillage && spawnTime <= 0)
    {
        PROFILE_SCOPE("battle.wave");
        SpawnEnemies(10);
        ++wave;
        PROFILE_COUNT("battle.wave_index", wave);
        PROFILE_COUNT("battle.active_enemy_count", enemies.size());
        spawnTime = 4;
    }
}

void LevelOneGame::DrawWorld()
{
    PROFILE_SCOPE("render.world");
    scene.Draw(ActorLayer::Background, ActorLayer::Atmosphere);
}

void LevelOneGame::DrawActor(const Actor& entry, int kind)
{
    PROFILE_SCOPE("render.gameplay_actor");
    const int variant = (kind == 0 || kind == 4) ? static_cast<const Placement&>(entry).variant : 0;

    const Vec2 screen = Project(entry.position);
    if (screen.x < -180 || screen.x > 1460 || screen.y < -100 || screen.y > 1020)
    {
        return;
    }

    if (kind == 0)
    {
        const Vec2 playerScreen = Project(player - scene.DrawingParentOffset());
        const bool obscuresPlayer =
            std::abs(screen.x - playerScreen.x) < 95 && screen.y > playerScreen.y && screen.y < playerScreen.y + 95;
        const float opacity = obscuresPlayer ? .32f : 1.f;
        const char* obstacles[] = {"Ruin_Wall", "Rock_Large", "Jungle_Tree_A", "Rock_Medium", "Jungle_Tree_C"};
        ResourcePose pose;
        pose.units = variant % 5 == 2 || variant % 5 == 4 ? 36.f : 48.f;
        pose.yaw = float(variant % 4) * 1.5707963f;
        pose.tint.a = opacity;
        pose.seconds = time;
        pose.wind = variant % 5 == 2 || variant % 5 == 4 ? 1.f : 0.f;
        renderer.Mesh(obstacles[variant % 5], screen, pose);
        if (variant % 5 == 0)
        {
            const Vec2 a = screen + Vec2(-26, -130);
            const Vec2 b = a + Vec2(52, 0);
            const Vec2 c = b + Vec2(0, 85);
            const Vec2 d = a + Vec2(0, 85);
            renderer.MaterialQuad(a, b, c, d, {0, 0}, {1, 0}, {1, 1}, {0, 1}, 7, Color(1, 1, 1, opacity));
            const Vec2 smoke = screen + Vec2(-55, -265);
            renderer.MaterialQuad(smoke, smoke + Vec2(130, 0), smoke + Vec2(130, 220), smoke + Vec2(0, 220), {0, 0},
                                  {1, 0}, {1, 1}, {0, 1}, 10, Color(1, 1, 1, opacity));
        }
    }
    else if (kind == 1)
    {
        const Item& item = static_cast<const Item&>(entry);
        const Color colors[] = {Color(.4f, 1, .5f), Color(1, .8f, .3f), Color(.4f, .7f, 1), Color(1, .4f, .2f),
                                Color(.85f, .5f, 1)};
        const wchar_t* names[] = {L"의료품", L"탄약", L"방어구", L"수류탄", L"회수 물자"};
        const int kind = static_cast<int>(item.kind);
        renderer.SoftEllipse(screen, 28, 13, colors[kind].Shade(.6f));
        const char* supplies[] = {"Crate_Medical", "Crate_Wood", "Locker", "Barrel", "Crate_Wood"};
        ResourcePose pose;
        pose.units = kind == 2 ? 27.f : 44.f;
        renderer.Mesh(supplies[kind], screen, pose);
        if (Length(item.position - player) < 95 && scene.ClearLine(player, item.position))
        {
            const bool available = CanAcquire(item);
            renderer.Text(screen.x - 34, screen.y - 48,
                          available ? std::wstring(L"E · ") + names[kind] : std::wstring(names[kind]) + L" · 가득 참",
                          available ? White : Muted, .65f);
        }
    }
    else if (kind == 2)
    {
        const Enemy& enemy = static_cast<const Enemy&>(entry);
        renderer.SoftEllipse(screen, enemy.elite ? 38.f : 27.f, 13, Color(0, 0, 0, .55f));
        renderer.SoftEllipse(screen + Vec2(20, 13), 42, 16, Color(0, 0, 0, .24f));
        const Color tint = enemy.flash > 0 ? Color(2, 2, 2) : (enemy.elite ? Color(1.3f, .8f, .9f) : Color());
        ResourcePose pose;
        pose.units = 46;
        const Vec2 direction = player - enemy.position;
        pose.yaw = std::atan2(direction.x, direction.y);
        pose.tint = tint;
        pose.seconds = time + float(enemy.Id() % 17) * .11f;
        const bool idle = enemy.stagger > 0 || (definition.linkedVillages && !enemy.engaged);
        pose.clip = idle ? "Q_Idle" : "Q_Run";
        if (enemy.windup > 0 && enemy.stagger <= 0)
        {
            pose.clip = "Q_Attack_Scythe_Bite";
            const float duration = enemy.elite ? .7f : .55f;
            pose.seconds = std::max(0.f, (duration - enemy.windup) / duration * .6f);
            pose.loop = false;
        }
        renderer.Mesh(enemy.elite ? "Quad_Siege" : (enemy.Id() % 3 == 0 ? "Quad_Scavenger" : "Quad_Stalker"), screen,
                      pose);
        renderer.Rect(screen.x - 25, screen.y - 86, 50, 4, Color(.15f, .1f, .1f));
        renderer.Rect(screen.x - 25, screen.y - 86, 50 * enemy.health / enemy.maximumHealth, 4, Color(.7f, .2f, .12f));
        if (enemy.windup > 0 && enemy.stagger <= 0)
        {
            PROFILE_SCOPE("render.attack_telegraph");
            static const std::array<Vec2, 25> ring = []
            {
                std::array<Vec2, 25> points{};
                for (int segment = 0; segment <= 24; ++segment)
                {
                    const float angle = segment * 6.2831853f / 24 - 1.5707963f;
                    points[segment] = {std::cos(angle) * 37, std::sin(angle) * 17};
                }
                return points;
            }();
            const float duration = enemy.elite ? .7f : .55f;
            const float progress = std::max(0.f, std::min(1.f, 1.f - enemy.windup / duration));
            const Color active = progress > .75f ? Color(1.5f, .3f, .12f, .95f) : Color(1.2f, .78f, .18f, .9f);
            for (int segment = 0; segment < 24; ++segment)
            {
                const Vec2 from = screen + ring[segment], to = screen + ring[segment + 1];
                renderer.Line(from, to, 1.5f, Color(.6f, .24f, .12f, .45f));
                const float fill = std::min(1.f, progress * 24 - segment);
                if (fill > 0)
                    renderer.Line(from, from + (to - from) * fill, 3, active);
            }
            renderer.Text(screen.x - 30, screen.y - 113, progress > .75f ? L"공격 임박" : L"공격 준비", active, .65f);
        }
        else if (enemy.health <= enemy.maximumHealth * .3f)
        {
            renderer.Text(screen.x - 29, screen.y - 110, L"E 처형", Gold, .7f);
        }
        else if (enemy.stagger > 0)
        {
            renderer.Text(screen.x - 20, screen.y - 110, L"경직", Color(.45f, .8f, 1), .65f);
        }
    }
    else if (kind == 4)
    {
        const char* dressing[] = {"Fern_Wide", "Rock_Small", "Fern_Small", "Fallen_Log", "Alien_Spore_Cluster"};
        ResourcePose pose;
        pose.units = 38;
        pose.yaw = variant * .7f;
        pose.seconds = time;
        pose.wind = variant % 5 == 0 || variant % 5 == 2 ? 1.f : 0.f;
        pose.shadow = false;
        renderer.Mesh(dressing[variant % 5], screen, pose);
    }
    else if (kind == 5)
    {
        renderer.SoftEllipse(screen, 53, 24, Color(.1f, .65f, .6f, .16f));
        renderer.Mesh("Relay", screen);
        renderer.SoftEllipse(screen + Vec2(7, -100), 13, 9, Color(.1f, 1.7f, 1.5f, .5f));
    }
    else
    {
        renderer.SoftEllipse(screen, 33, 15, Color(0, 0, 0, .65f));
        renderer.SoftEllipse(screen + Vec2(28, 17), 49, 19, Color(0, 0, 0, .28f));
        ResourcePose pose;
        pose.units = 60;
        pose.yaw = std::atan2(facing.x, facing.y);
        pose.clip = moving || dodgeTime > 0 ? "H_Run" : "H_Idle";
        pose.seconds = time;
        pose.tint = dodgeTime > 0 ? Color(.7f, .9f, 1, .75f) : Color(1.12f, 1.12f, 1.08f);
        if (meleeCooldown > 0)
        {
            pose.clip = "H_Attack_Melee";
            pose.seconds = (.55f - meleeCooldown) / .55f;
            pose.loop = false;
        }
        renderer.Mesh(definition.marineModel, screen, pose);
        if (parryTime > 0)
        {
            renderer.SoftEllipse(screen + Vec2(0, -40), 47, 52, Color(.2f, .55f, 1.f, .25f));
        }
    }
}

void LevelOneGame::DrawEffect(const Effect& effect)
{
    PROFILE_SCOPE("render.combat_effect");

    if (effect.melee)
    {
        const Vec2 direction = Unit((effect.to + effect.position - effect.from) - effect.position);
        const float angle = std::atan2(direction.y, direction.x);
        for (int segment = 0; segment < 12; ++segment)
        {
            const float a = angle - 1.15f + segment * .19f;
            const float b = a + .19f;
            renderer.Line(Project(effect.position + Vec2(std::cos(a), std::sin(a)) * 100, 35),
                          Project(effect.position + Vec2(std::cos(b), std::sin(b)) * 100, 35), 4,
                          Color(1.5f, 1.3f, .75f, effect.life * 4));
        }
    }
    else if (!effect.explosion)
    {
        renderer.Line(Project(effect.position, 43), Project((effect.to + effect.position - effect.from), 30), 7,
                      Color(2, .7f, .15f, .12f));
        renderer.Line(Project(effect.position, 43), Project((effect.to + effect.position - effect.from), 30), 3,
                      Color(2.5f, 1.4f, .4f));
        renderer.SoftEllipse(Project(effect.position, 43), 24, 14, Color(3, 1.6f, .35f, effect.life * 3));
        renderer.SoftEllipse(Project((effect.to + effect.position - effect.from), 30), 15, 12,
                             Color(2, .55f, .1f, effect.life * 3));
    }
    else if (effect.life > .25f)
    {
        const float fraction = std::min(1.f, (.65f - effect.life) / .4f);
        const Vec2 position =
            effect.position + ((effect.to + effect.position - effect.from) - effect.position) * fraction;
        renderer.Ellipse(Project(position, 25 + std::sin(fraction * 3.14159f) * 100), 5, 5, Gold);
    }
    else
    {
        renderer.SoftEllipse(Project((effect.to + effect.position - effect.from)), 180, 80,
                             Color(3, 1.1f, .1f, effect.life * 3));
        const Vec2 flame = Project((effect.to + effect.position - effect.from)) + Vec2(-60, -130);
        renderer.MaterialQuad(flame, flame + Vec2(120, 0), flame + Vec2(120, 150), flame + Vec2(0, 150), {0, 0}, {1, 0},
                              {1, 1}, {0, 1}, 7, Color(1, 1, 1, effect.life * 4));
    }
}

void LevelOneGame::DrawAtmosphere()
{
    PROFILE_SCOPE("render.atmosphere");
    renderer.SetWorldView(false);
    // Undo the quarter-view projection for a continuous world-space fog overlay.
    const auto worldAt = [&](float x, float y)
    {
        const Vec2 p = CameraView::FromScreen({x, y});
        const float sx = (p.x - 640) / .8f;
        const float sy = (p.y - 435) / .4f;
        return camera + Vec2((sx + sy) * .5f, (sy - sx) * .5f);
    };
    renderer.MaterialQuad({0, 0}, {1280, 0}, {1280, 800}, {0, 800}, worldAt(0, 0), worldAt(1280, 0), worldAt(1280, 800),
                          worldAt(0, 800), 9, Color());

    // Deterministic rain does not consume the gameplay random generator.
    for (int drop = 0; drop < 90; ++drop)
    {
        const float x = std::fmod(drop * 137.f + time * 74 - camera.x * .08f, 1400.f);
        const float y = std::fmod(drop * 83.f + time * 390 - camera.y * .08f, 920.f);
        const Vec2 start(x < 0 ? x + 1400 : x, y < 0 ? y + 920 : y);
        renderer.Line(start, start + Vec2(-7, 20), .7f, Color(.52f, .65f, .66f, .13f));
    }
    renderer.SetWorldView(true);
}

void LevelOneGame::DrawHud()
{
    PROFILE_SCOPE("render.hud");
    renderer.Rect(20, 18, 800, 92, Color(.025f, .045f, .05f, .94f));
    renderer.Rect(20, 18, 800, 2, Gold.Shade(.7f));
    renderer.Rect(20, 18, 3, 92, Gold.Shade(.7f));
    const int currentTown = definition.linkedVillages ? VillageLayout::Find(player) : -1;
    renderer.Text(
        38, 28, currentTown >= 0 ? std::wstring(VillageLayout::Name(currentTown)) + L" · 안전 마을" : definition.title,
        Gold, 1);
    renderer.Text(38, 63,
                  IsSafeLocation(player)      ? L"마을 안전 구역 · NPC 20명 / 인접 마을까지 길을 따라 약 20초"
                  : definition.linkedVillages ? L"마을 사이 황야 · 티라니드 사냥 / 처치 후 다른 장소에서 재생성"
                  : activities.Finished()     ? L"변경 작전 완료 · 수송 관문으로 마을에 귀환할 수 있습니다."
                                              : L"군체의 공세 · 수송 관문 E 귀환 / 전장 물자와 통신 거점 확보",
                  White, .8f);

    renderer.Rect(20, 116, 800, 39, Color(.025f, .045f, .05f, .94f));
    renderer.Text(38, 124,
                  IsSafeLocation(player) ? L"M 마을 지도·빠른 이동 / B 제작·휴식 / E 주민 대화 / Tab 의뢰"
                  : definition.linkedVillages
                      ? L"사냥터 몬스터 " + std::to_wstring(enemies.size()) + L" / 100 · 재생성 대기 " +
                            std::to_wstring(respawnTickets.size())
                      : L"공세 " + std::to_wstring(wave) + L" · 적 " + std::to_wstring(enemies.size()) + L" · 통신망 " +
                            std::to_wstring(SecuredOutposts()) + L" / " + std::to_wstring(outposts.size()),
                  Gold, .7f);

    DrawObjectiveGuide();
    DrawCombatFeedback();

    DrawMinimap();

    renderer.Rect(20, 639, 1240, 144, Color(.025f, .045f, .05f, .95f));
    renderer.Rect(20, 639, 1240, 2, Gold.Shade(.5f));
    renderer.Rect(535, 653, 1, 42, Color(.25f, .31f, .28f));
    renderer.Rect(970, 653, 1, 42, Color(.25f, .31f, .28f));
    renderer.Text(990, 653, L"타이투스", Gold, .9f);
    renderer.Text(990, 684, L"마을 F5 기록 · F9 복원", Muted, .62f);
    renderer.Text(38, 653, L"체력 " + std::to_wstring(int(health)) + L" / " + std::to_wstring(int(MaximumHealth())),
                  White, .8f);
    renderer.Rect(38, 685, 230, 7, Color(.18f, .12f, .12f));
    renderer.Rect(38, 685, 230 * health / MaximumHealth(), 7, Color(.75f, .23f, .18f));
    renderer.Text(290, 653, L"방어구 " + std::to_wstring(int(armor)) + L" / " + std::to_wstring(int(MaximumArmor())),
                  White, .8f);
    renderer.Rect(290, 685, 230, 7, Color(.1f, .16f, .2f));
    renderer.Rect(290, 685, 230 * armor / MaximumArmor(), 7, Color(.3f, .6f, .85f));
    renderer.Text(550, 653,
                  L"탄약 " + std::to_wstring(magazine) + L" / " + std::to_wstring(reserve) + L"   수류탄 " +
                      std::to_wstring(grenades) + (reloadTime > 0 ? L"   재장전 중" : L""),
                  White, .8f);
    renderer.Text(38, 703,
                  L"성장 레벨 " + std::to_wstring(level) + L"   경험치 " +
                      (level == MaximumLevel
                           ? std::wstring(L"최대 레벨")
                           : std::to_wstring(experience) + L" / " + std::to_wstring(RequiredExperience())) +
                      L"   처치 " + std::to_wstring(kills) + L"   성장 포인트 " + std::to_wstring(points),
                  Gold, .8f);
    renderer.Rect(38, 735, 1180, 5, Color(.15f, .18f, .17f));
    const float progress = level == MaximumLevel ? 1.f : float(experience) / RequiredExperience();
    renderer.Rect(38, 735, 1180 * progress, 5, Gold);
    for (int division = 1; division < 10; ++division)
    {
        renderer.Rect(38 + division * 118, 735, 1, 5, Color(.025f, .045f, .05f));
    }
    renderer.Text(38, 750,
                  L"WASD 이동 · 마우스 사격 · F 근접 · C 패링 · Space 회피 · E 상호작용 · G 수류탄 · R 재장전 · I "
                  L"능력치 · Tab 수첩 · T 목표",
                  Muted, .65f);

    if (toastTime > 0)
    {
        renderer.Rect(25, 578, 1200, 43, Color(.02f, .035f, .04f, .9f));
        renderer.Text(40, 587, toast, Gold, .73f);
    }

    if (statsOpen || paused || dead)
    {
        renderer.Rect(0, 0, 1280, 800, Color(0, 0, 0, .72f));
        renderer.Rect(210, 155, 860, 460, Color(.035f, .055f, .06f, .98f));
        renderer.Rect(210, 155, 860, 3, Gold);
        renderer.Rect(230, 175, 1, 420, Gold.Shade(.3f));
        if (statsOpen)
        {
            renderer.Text(250, 185, L"능력치 · 성장 포인트 " + std::to_wstring(points), Gold, 1.2f);
            renderer.Text(250, 242,
                          L"성장 레벨 " + std::to_wstring(level) + L" / 5   누적 경험치 " +
                              std::to_wstring(totalExperience),
                          White, .9f);
            renderer.Text(250, 287, L"레벨마다 공격력 +4 / 최대 체력 +15 / 최대 방어구 +10 자동 적용", Muted, .8f);
            renderer.Text(250, 337, L"1 · 화력 +5       현재 공격력 " + std::to_wstring(int(AttackDamage())), White, 1);
            renderer.Text(250, 387, L"2 · 생존 +20     현재 최대 체력 " + std::to_wstring(int(MaximumHealth())), White,
                          1);
            renderer.Text(250, 437, L"3 · 방호 +20     현재 최대 방어구 " + std::to_wstring(int(MaximumArmor())), White,
                          1);
            renderer.Text(250, 496, L"번호 키로 포인트 1 사용 · 선택 즉시 전투 수치에 반영됩니다.", Muted, .8f);
            renderer.Text(250, 548, L"I 또는 Esc · 돌아가기", Gold, .9f);
        }
        else
        {
            renderer.Text(250, 250, dead ? L"타이투스가 쓰러졌습니다" : L"일시 정지", Gold, 1.3f);
            renderer.Text(250, 340, dead ? L"R · 마을로 후송 (경험치와 능력치 유지)" : L"Esc · 계속하기", White, .95f);
            renderer.Text(250, 405, L"F5 거점 기록 · F9 복원 · 안전 마을에서 사용 / 귀환 시 자동 기록", Muted, .85f);
        }
    }
    if (journalOpen || shopOpen || craftOpen)
        DrawActivityPanel();
    if (mapOpen)
        DrawTravelPanel();
    if (!intro && !paused && !statsOpen && !journalOpen && !shopOpen && !mapOpen && !craftOpen && !dead)
    {
        const float spread = 5 + shotCooldown * 24;
        renderer.Line(aim + Vec2(-spread - 6, 0), aim + Vec2(-spread, 0), 1.5f, Gold);
        renderer.Line(aim + Vec2(spread, 0), aim + Vec2(spread + 6, 0), 1.5f, Gold);
        renderer.Line(aim + Vec2(0, -spread - 6), aim + Vec2(0, -spread), 1.5f, Gold);
        renderer.Line(aim + Vec2(0, spread), aim + Vec2(0, spread + 6), 1.5f, Gold);
    }
}

void LevelOneGame::Draw()
{
    PROFILE_SCOPE("level.draw");
    renderer.Begin();
    renderer.SetTime(time);
    renderer.SetWorldView(true);
    DrawWorld();
    renderer.SetWorldView(false);
    renderer.Composite(time, injury);
    scene.Draw(ActorLayer::UserInterface, ActorLayer::Overlay);

    renderer.End();
}

void LevelOneGame::Update(float dt)
{
    Profiler::Get().Context(definition.id, seed,
                            intro         ? "intro"
                            : paused      ? "paused"
                            : statsOpen   ? "stats"
                            : journalOpen ? "journal"
                            : shopOpen    ? "shop"
                            : mapOpen     ? "map"
                            : craftOpen   ? "craft"
                            : dead        ? "dead"
                                          : "playing");
    PROFILE_SCOPE("level.update");
    PROFILE_COUNT("gameplay.enemy_count", enemies.size());
    PROFILE_COUNT("gameplay.item_count", items.size());
    PROFILE_COUNT("gameplay.effect_count", effects.size());
    PROFILE_COUNT("simulation.dt_ms", dt * 1000);
    scene.Update(dt);
}

void LevelOneGame::BuildScene()
{
    PROFILE_SCOPE("level.build_scene");
    scene.DestroyChildren(sceneryRoot.Id());
    // One cached 5x5 terrain mesh per chunk, rather than one GPU submission per cell.
    for (int y = 0; y < map.Width; y += 5)
    {
        for (int x = 0; x < map.Width; x += 5)
        {
            const Vec2 center((x + 2.5f) * map.CellSize, (y + 2.5f) * map.CellSize);
            Actor& ground = scene.Create("Battlefield.TerrainChunk", ActorLayer::Ground, center, sceneryRoot.Id());
            ground.renderHalfSize = {400, 230};
            const int variety = (x * 13 + y * 7 + seed % 97) % 3;
            ground.draw = [this, variety](const Actor& actor)
            {
                const char* materials[] = {"Terrain_Mud", "Terrain_Moss", "Terrain_AshSoil"};
                ResourcePose pose;
                pose.shadow = false;
                pose.seconds = time;
                renderer.Mesh(materials[variety], Project(actor.position), pose);
            };
        }
    }
    for (int y = 0; y < map.Width; ++y)
    {
        for (int x = 0; x < map.Width; ++x)
        {
            const Vec2 center = map.Center(x, y);
            const int variant = (x * 13 + y * 7 + int(seed % 97)) % 19;
            Actor& tile = scene.Create("GroundTile", ActorLayer::Ground, center, sceneryRoot.Id());
            tile.renderHalfSize = {180, 220};
            if (map.IsWall(x, y))
            {
                std::unique_ptr<Placement> wall(new Placement({}, variant));
                wall->name = "Ruin";
                wall->collidable = true;
                wall->collisionHalfSize = {48, 48};
                wall->draw = [this](const Actor& actor)
                {
                    DrawActor(actor, 0);
                };
                Actor& ruin = scene.Add(std::move(wall), tile.Id());
                scene.SetCollider(ruin.Id(), {48, 48}, true);
                Actor& shadow = scene.Create("Ruin.Shadow", ActorLayer::Shadows, {}, ruin.Id());
                shadow.draw = [this, variant](const Actor& actor)
                {
                    const Vec2 screen = Project(actor.position);
                    if (screen.x < -250 || screen.x > 1530 || screen.y < -180 || screen.y > 1020)
                    {
                        return;
                    }
                    renderer.SoftEllipse(screen + Vec2(45, 26), 104, 34, Color(0, 0, 0, .28f));
                    renderer.SoftEllipse(screen + Vec2(8, 10), 76, 29, Color(0, 0, 0, .48f));
                    if (variant % 5 == 0)
                    {
                        renderer.SoftEllipse(screen, 135, 60, Color(1.6f, .5f, .06f, .13f));
                    }
                };
            }
            else if (Length(center - map.Spawn()) > 260 && variant % 3 == 0)
            {
                std::unique_ptr<Placement> dressing(new Placement({-30, 28}, variant));
                dressing->name = "FoliageOrRubble";
                dressing->draw = [this](const Actor& actor)
                {
                    DrawActor(actor, 4);
                };
                scene.Add(std::move(dressing), tile.Id());
            }
        }
    }
    Actor& camp = scene.Create("Camp", ActorLayer::GroundDetail, map.Spawn(), sceneryRoot.Id());
    camp.draw = [this](const Actor& actor)
    {
        renderer.SoftEllipse(Project(actor.position), 170, 72, Color(.12f, .35f, .30f, .3f));
    };
    scene.Create("Beacon", ActorLayer::World, {-96, -96}, camp.Id()).draw = [this](const Actor& actor)
    {
        DrawActor(actor, 5);
    };
    scene.Create("Weather", ActorLayer::Atmosphere, {}, sceneryRoot.Id()).draw = [this](const Actor&)
    {
        DrawAtmosphere();
    };
    scene.CollectGarbage();
}

void LevelOneGame::RebuildNavigation()
{
    PROFILE_SCOPE("navigation.build");
    navigation.Reset(map.Width, map.CellSize, 18);
    for (ActorId id : scene.Colliders())
    {
        const Actor* actor = scene.Find(id);
        if (!actor || !actor->IsActive() || !actor->collidable ||
            (actor->collisionEnabled && !actor->collisionEnabled()))
        {
            continue;
        }
        const Vec2 center = actor->WorldPosition();
        if (actor->collisionRadius > 0)
        {
            navigation.BlockCircle(center, actor->collisionRadius + 18);
            continue;
        }
        const Vec2 half = environment ? actor->collisionHalfSize + Vec2(18, 18) : actor->collisionHalfSize - Vec2(1, 1);
        navigation.BlockRectangle(center - half, center + half);
    }
}

void LevelOneGame::BuildMinimap()
{
    PROFILE_SCOPE("map.build_minimap");
    minimapWalls.clear();
    for (int y = 0; y < map.Width; ++y)
    {
        for (int x = 0; x < map.Width;)
        {
            if (!map.IsWall(x, y))
            {
                ++x;
                continue;
            }
            const int begin = x;
            while (x < map.Width && map.IsWall(x, y))
                ++x;
            minimapWalls.push_back({begin, y, x - begin});
        }
    }
}

std::string LevelOneGame::MonitorSnapshot(bool active) const
{
    PROFILE_SCOPE("monitor.world_snapshot");
    std::ostringstream out;
    out.imbue(std::locale::classic());
    const char* state = !active && !definition.safeVillage ? "suspended"
                        : intro                            ? "intro"
                        : paused                           ? "paused"
                        : statsOpen                        ? "stats"
                        : journalOpen                      ? "journal"
                        : shopOpen                         ? "shop"
                        : mapOpen                          ? "map"
                        : craftOpen                        ? "craft"
                        : dead                             ? "dead"
                                                           : "playing";
    out << "{\"world_id\":" << MonitorJson::String(definition.id)
        << ",\"name\":" << MonitorJson::String(MonitorJson::Utf8(definition.title))
        << ",\"loaded\":true,\"active\":" << (active ? "true" : "false") << ",\"state\":" << MonitorJson::String(state)
        << ",\"world_kind\":" << MonitorJson::String(definition.safeVillage ? "village" : "battlefield")
        << ",\"residents_simulating\":" << (definition.safeVillage ? "true" : "false")
        << ",\"wave\":" << (definition.safeVillage ? 0 : wave) << ",\"seed\":" << seed
        << ",\"exploration\":{\"outpost_count\":" << outposts.size() << ",\"secured_count\":" << SecuredOutposts()
        << ",\"relay_defense\":{\"active\":" << (relayDefense.Active() ? "true" : "false")
        << ",\"slot\":" << relayDefense.slot << ",\"held_seconds\":" << relayDefense.heldSeconds
        << ",\"remaining_seconds\":" << (relayDefense.Active() ? relayDefense.remainingSeconds : 0)
        << ",\"kill_count\":" << RelayDefenseKills() << ",\"completed_count\":" << activities.DefenseCount() << "}"
        << ",\"checkpoint\":{\"x\":" << checkpoint.x << ",\"y\":" << checkpoint.y
        << "}},\"activities\":{\"credits\":" << activities.credits << ",\"salvage\":" << activities.salvage
        << ",\"finished\":" << (activities.Finished() ? "true" : "false") << ",\"contracts\":[";
    for (int index = 0; index < 3; ++index)
    {
        const auto& contract = activities.contracts[index];
        const char* status = contract.claimed                                              ? "claimed"
                             : !contract.accepted                                          ? "available"
                             : activities.Ready(index, kills, activities.securedRelays, 3) ? "ready"
                                                                                           : "active";
        if (index)
            out << ',';
        out << "{\"id\":" << index
            << ",\"name\":" << MonitorJson::String(MonitorJson::Utf8(WorldActivities::Title(index)))
            << ",\"state\":" << MonitorJson::String(status) << ",\"progress\":"
            << (contract.accepted ? activities.Progress(index, kills, activities.securedRelays, 3) : 0)
            << ",\"required\":" << activities.Required(index, 3) << "}";
    }
    out << "]},\"towns\":[{\"town_id\":\"field\",\"name\":\"미분할 구역\"}";
    for (const auto& region : definition.monitorRegions)
    {
        out << ",{\"town_id\":" << MonitorJson::String(region.id)
            << ",\"name\":" << MonitorJson::String(MonitorJson::Utf8(region.name));
        if (definition.linkedVillages)
            out << ",\"atmosphere\":" << VillageAtmosphere(region.id);
        out << "}";
    }
    for (const auto& region : npcRegions)
    {
        if (definition.safeVillage)
            continue;
        out << ",{\"town_id\":" << MonitorJson::String(region.id)
            << ",\"name\":" << MonitorJson::String(MonitorJson::Utf8(region.name)) << "}";
    }
    out << "],\"entities\":[";
    auto entity = [&](const Actor& actor, const char* kind, const std::string& name, const char* status, float hp,
                      float maximum, const NpcActor* npc = nullptr)
    {
        const Vec2 position = actor.WorldPosition();
        std::string town = "field";
        for (const auto& region : definition.monitorRegions)
        {
            if (position.x >= region.minimum.x && position.y >= region.minimum.y && position.x < region.maximum.x &&
                position.y < region.maximum.y)
            {
                town = region.id;
                break;
            }
        }
        if (town == "field")
        {
            for (const auto& region : npcRegions)
            {
                if (position.x >= region.minimum.x && position.y >= region.minimum.y && position.x < region.maximum.x &&
                    position.y < region.maximum.y)
                {
                    town = region.id;
                    break;
                }
            }
        }
        out << "{\"entity_id\":" << MonitorJson::String(std::to_string(actor.Id()))
            << ",\"town_id\":" << MonitorJson::String(town) << ",\"kind\":" << MonitorJson::String(kind)
            << ",\"name\":" << MonitorJson::String(name) << ",\"state\":" << MonitorJson::String(status)
            << ",\"health\":" << hp << ",\"max_health\":" << maximum << ",\"position\":{\"x\":" << position.x
            << ",\"y\":" << position.y << "}";
        if (npc)
        {
            out << ",\"role\":" << MonitorJson::String(npc->RoleId())
                << ",\"workplace\":" << MonitorJson::String(MonitorJson::Utf8(npc->workplace))
                << ",\"home_town_id\":" << MonitorJson::String(npc->homeTown)
                << ",\"ai_tier\":" << MonitorJson::String(npc->nearby ? "active" : "distant")
                << ",\"threatened\":" << (npc->threatened ? "true" : "false")
                << ",\"service_ready_in_seconds\":" << npc->serviceCooldown;
        }
        out << "}";
    };
    entity(playerActor, "player", "타이투스", dead ? "dead" : moving ? "moving" : "idle", health, MaximumHealth());
    for (const Enemy& enemy : enemies)
    {
        out << ',';
        entity(enemy, "monster", enemy.elite ? "정예 티라니드" : "티라니드",
               enemy.health <= 0                             ? "dead"
               : enemy.stagger > 0                           ? "staggered"
               : enemy.windup > 0                            ? "attacking"
               : definition.linkedVillages && !enemy.engaged ? "idle"
                                                             : "tracking",
               std::max(0.f, enemy.health), enemy.maximumHealth);
    }
    for (const NpcActor& npc : npcs)
    {
        out << ',';
        entity(npc, "npc", MonitorJson::Utf8(npc.displayName), npc.state.c_str(), npc.health, 100, &npc);
    }
    for (const auto& entry : monitoredNpcs)
    {
        const Actor* actor = scene.Find(entry.first);
        if (!actor || !entry.second)
            continue;
        const auto status = entry.second(*actor);
        out << ',';
        entity(*actor, "npc", status.name, status.state.c_str(), status.health, status.maximumHealth);
    }
    out << "]}";
    return out.str();
}

void LevelOneGame::RegisterNpcMonitor(ActorId actor, std::function<NpcMonitorState(const Actor&)> readState)
{
    if (readState)
        monitoredNpcs[actor] = std::move(readState);
    else
        monitoredNpcs.erase(actor);
}
