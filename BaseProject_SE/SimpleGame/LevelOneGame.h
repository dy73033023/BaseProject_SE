#pragma once
#include "LevelMap.h"
#include "LevelDefinition.h"
#include "ModelCache.h"
#include "ActorCollection.h"
#include <random>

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
        bool elite = false;
    };

    enum class ItemKind
    {
        Health,
        Ammo,
        Armor,
        Grenade
    };

    struct Item : Actor
    {
        ItemKind kind;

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

    LevelDefinition definition;
    Renderer& renderer;
    SceneGraph scene;
    Actor& worldRoot = scene.Create("LevelOne.World", ActorLayer::World);
    Actor& sceneryRoot = scene.Create("LevelOne.Scenery", ActorLayer::World, {}, worldRoot.Id());
    Actor& playerActor = scene.Create("Titus", ActorLayer::World, {}, worldRoot.Id());
    ModelCache models;
    GLuint marineAtlas = 0, enemyAtlas = 0, environmentAtlas = 0;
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
    bool keys[256] = {};
    bool firing = false, moving = false, intro = true, paused = false, statsOpen = false;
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
    void Respawn();
    void Notify(const std::wstring& text);
    void Move(Vec2& position, Vec2 delta);
    void SpawnEnemies(int count);
    void Shoot();
    void Melee();
    void ThrowGrenade();
    void Interact();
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
