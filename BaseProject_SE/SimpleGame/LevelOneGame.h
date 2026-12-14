#pragma once
#include "LevelMap.h"
#include "LevelDefinition.h"
#include "ActorCollection.h"
#include "NpcActor.h"
#include "WorldActivities.h"
#include "RelayDefense.h"
#include <random>
#include <map>
#include <deque>

struct MapViewport;

class LevelOneGame
{
  public:
    explicit LevelOneGame(Renderer& renderer, unsigned int fixedSeed = 0, LevelDefinition definition = {});
    void Update(float dt);
    void Draw();
    void Key(unsigned char key, bool down);
    void Mouse(int button, bool down);
    void Aim(Vec2 screen);
    void ClearInput();
    std::string MonitorSnapshot(bool active) const;

    struct NpcMonitorState
    {
        std::string name, state = "idle";
        float health = 100, maximumHealth = 100;
    };

    void RegisterNpcMonitor(ActorId actor, std::function<NpcMonitorState(const Actor&)> readState);

    struct PlayerProgress
    {
        int level, experience, totalExperience, points, kills;
        int power, vitality, protection, magazine, reserve, grenades;
        float health, armor;
        WorldActivities activities;
    };

    PlayerProgress CaptureProgress() const;
    void ApplyProgress(const PlayerProgress& progress, bool arrival);
    void UpdateResidents(float dt);
    bool ConsumeTravelRequest();

    unsigned int MapSeed() const
    {
        return seed;
    }

    int RecordTown() const;
    bool CanRestoreTown(int town) const;
    bool RestoreTown(int town);

    void StatusMessage(const std::wstring& text)
    {
        Notify(text);
    }

  private:
    friend struct GameplayContractTests;

    struct Enemy : Actor
    {
        float health = 65;
        float maximumHealth = 65;
        float cooldown = 0;
        float windup = 0;
        float stagger = 0;
        float flash = 0;
        float movementTime = 0;
        bool elite = false;
        bool engaged = false;
    };

    enum class ItemKind
    {
        Health,
        Ammo,
        Armor,
        Grenade,
        Salvage
    };

    struct Item : Actor
    {
        ItemKind kind;
        int cacheIndex = -1;
        float remaining = -1; // Authored exploration caches persist; combat drops expire.

        Item(Vec2 p, ItemKind kind) : Actor(p), kind(kind)
        {
        }
    };

    struct Effect : Actor
    {
        Vec2 from, to;
        float life;
        bool explosion = false;
        bool melee = false;

        Effect(Vec2 from, Vec2 to, float life, bool explosion = false, bool melee = false)
            : Actor(from), from(from), to(to), life(life), explosion(explosion), melee(melee)
        {
        }
    };

    struct Placement : Actor
    {
        int variant;

        Placement(Vec2 p, int variant) : Actor(p), variant(variant)
        {
        }
    };

    struct Outpost : Actor
    {
        bool secured = false;
        int slot;

        Outpost(Vec2 position, int slot) : Actor(position), slot(slot)
        {
            renderHalfSize = {190, 180};
        }
    };

    std::map<ActorId, std::function<NpcMonitorState(const Actor&)>> monitoredNpcs;
    LevelDefinition definition;
    Renderer& renderer;
    SceneGraph scene;
    Actor& worldRoot = scene.Create("LevelOne.World", ActorLayer::World);
    Actor& sceneryRoot = scene.Create("LevelOne.Scenery", ActorLayer::World, {}, worldRoot.Id());
    Actor& playerActor = scene.Create("Titus", ActorLayer::World, {}, worldRoot.Id());
    LevelMap map;

    struct MinimapSpan
    {
        int x, y, length;
    };

    std::vector<MinimapSpan> minimapWalls;
    void BuildMinimap();
    NavigationGrid navigation;
    std::mt19937 random;
    unsigned int seed = 0;
    unsigned int fixedSeed = 0;
    Vec2& player = playerActor.position;
    Vec2 camera, aim = Vec2(800, 420), facing = Vec2(1, 0), dodgeDirection;
    ActorCollection<Enemy> enemies{scene, worldRoot.Id(), "Tyranid", ActorLayer::World};
    ActorCollection<Item> items{scene, worldRoot.Id(), "Supply", ActorLayer::World};
    ActorCollection<Effect> effects{scene, worldRoot.Id(), "CombatEffect", ActorLayer::Effects};
    ActorCollection<Outpost> outposts{scene, worldRoot.Id(), "Exploration.Outpost", ActorLayer::World};
    ActorCollection<NpcActor> npcs{scene, worldRoot.Id(), "World.Npc", ActorLayer::World};
    std::vector<MonitorRegion> npcRegions;
    Vec2 checkpoint;
    Vec2 transportPosition;
    bool travelRequested = false;
    int wave = 1;
    float residentTime = 0;

    struct RespawnTicket
    {
        Vec2 defeatedAt;
        float remaining;
    };

    std::deque<RespawnTicket> respawnTickets;
    std::vector<Vec2> wildernessSpawns;
    WorldActivities activities;
    RelayDefenseState relayDefense;
    bool StartRelayDefense(Outpost& outpost, int slot);
    void CancelRelayDefense(bool notify);
    void UpdateRelayDefense(float dt);
    int RelayDefenseKills() const;
    void DrawRelayDefenseArea(const Actor& area);
    int trackedActivity = 0;

    struct GuideTarget
    {
        Vec2 position;
        bool located = false;
        std::wstring title, detail;
    };

    GuideTarget CurrentGuide() const;
    void DrawObjectiveGuide();

    // Bounded primitives owned by the scene HUD, not additional world actors.
    struct HitReadout
    {
        Vec2 position;
        float remaining = 0;
        int damage = 0;
        bool lethal = false;
    };

    std::array<HitReadout, 24> hitReadouts{};
    size_t nextHitReadout = 0;
    float hitConfirmTime = 0;
    bool hitConfirmLethal = false;
    void DrawCombatFeedback();
    bool journalOpen = false, shopOpen = false;
    bool mapOpen = false, craftOpen = false;
    ActorId shopkeeper = 0;
    bool keys[256] = {};
    bool firing = false, moving = false, intro = false, paused = false, statsOpen = false;
    bool dead = false, completed = false;
    int level = 1, experience = 0, totalExperience = 0, points = 0, kills = 0;
    int power = 0, vitality = 0, protection = 0;
    int magazine = 24, reserve = 144, grenades = 3;
    float health = 100, armor = 100;
    float time = 0, shotCooldown = 0, meleeCooldown = 0, reloadTime = 0;
    float parryTime = 0, parryCooldown = 0, dodgeTime = 0, dodgeCooldown = 0;
    float damageDelay = 0, injury = 0, spawnTime = 0, navigationTime = 0, toastTime = 0;
    std::wstring toast;
    std::unique_ptr<LevelEnvironment> environment;

    void Reset();
    void BuildOutposts();
    bool InteractOutpost();
    int SecuredOutposts() const;
    void BuildNpcs();
    void UpdateNpcs(float dt);
    void DrawNpc(const NpcActor& npc);
    bool InteractNpc();
    void BuildActivities();
    void DiscussContract(int index);
    void BuySupply(int choice);
    void DrawActivityPanel();
    bool localMapOpen = false;
    MapViewport MapWindow(bool local, Vec2 origin, Vec2 extent) const;
    void DrawMapLayer(const MapViewport& view, bool detailed);
    void DrawMinimap();
    void DrawLocalMapPanel();
    void DrawTravelPanel();
    void TravelToTown(int town);
    void CraftSupply(int choice);
    void BuildTransport();
    bool IsSafeLocation(Vec2 position) const;
    void BuildWildernessPopulation();
    bool SpawnWildernessEnemy(Vec2 avoid, bool initial);
    void UpdateWildernessPopulation(float dt);
    std::string VillageAtmosphere(const std::string& townId) const;
    bool InteractTransport();
    void Respawn();
    void Notify(const std::wstring& text);
    void Move(Vec2& position, Vec2 delta);
    void SpawnEnemies(int count);
    void Shoot();
    void Melee();
    void ThrowGrenade();
    void Interact();
    bool CanAcquire(const Item& item) const;
    void Hit(Enemy& enemy, float damage);
    void Damage(float damage);
    void GainExperience(int amount);
    void SpendPoint(int choice);
    void UpdateEnemies(float dt);
    void DrawWorld();
    void BuildScene();
    void RebuildNavigation();
    void UpdateGameplay(float dt);
    void DrawActor(const Actor& actor, int kind);
    void DrawEffect(const Effect& effect);
    void DrawAtmosphere();
    void DrawHud();
    Vec2 Project(Vec2 world, float height = 0) const;
    Vec2 AimDirection() const;
    float MaximumHealth() const;
    float MaximumArmor() const;
    float AttackDamage() const;
    int RequiredExperience() const;
};
