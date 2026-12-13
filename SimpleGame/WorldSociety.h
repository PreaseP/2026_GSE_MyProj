#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <random>
#include <string>
#include <vector>
#include <functional>
#include "NpcBehavior.h"

// Session-owned simulation data. No Actor, OpenGL or loaded-chunk dependency.
class WorldSociety
{
public:
    struct Position
    {
        double x = 32, y = 32;
    };

    using CollisionTrace = std::function<bool(Position, Position, double)>;
    enum class Job
    {
        Hunter,
        Merchant,
        Raider,
        Seeker,
        Machine,
        Player,
        Courier
    };
    enum class Activity
    {
        Travel,
        Hunt,
        Raid,
        Trade,
        Rest,
        Reflect,
        Dead,
        Home,
        Deliver,
        ReturnHome,
        Migrate
    };
    enum class MonsterKind
    {
        Winged,
        Legged,
        Armored
    };

    struct MaterialDrop
    {
        std::uint64_t id;
        Position position;
        MonsterKind kind;
        int quantity = 1;
    };

    static constexpr double MaterialRange = 56;
    static constexpr size_t MaxMaterialDrops = 256;

    static constexpr int ResidentsPerTown = 30;
    static constexpr int HousesPerTown = 40;
    static constexpr int MonstersPerTown = 10;
    static constexpr size_t StartingPopulation = 1 + 7 * (ResidentsPerTown + MonstersPerTown);
    static constexpr size_t FirstArrivalCount = 3;
    static constexpr double TownHalfExtent = 768;
    static constexpr double TownSpacing = 2688;
    static constexpr int MovementRouteVersion = 2;
    static constexpr float MonsterWindup = .6f;
    static constexpr double MonsterBeamRadius = 12;
    static bool IsRangedMonster(MonsterKind kind);
    static double MonsterAttackRange(MonsterKind kind);

    struct News
    {
        int town = 0, residents = 0, gold = 0, stock = 0, price = 0;
        float safety = 1, learning = 0;
        double observedAt = 0;
    };

    struct Person
    {
        struct Movement
        {
            bool initialized = false, horizontalFirst = false, task = false;
            Position origin, target, progress;
            int stage = 0;
            float stalled = 0;
            std::uint32_t recoveries = 0;
        };

        struct MonsterCombat
        {
            std::uint64_t target = 0, incarnation = 0;
            float windup = 0;
            Position aim;
        };

        std::uint64_t id = 0;
        std::uint64_t incarnation = 0; // Render animation reset token; identity remains unchanged.
        std::wstring name;
        Job job = Job::Hunter;
        MonsterKind monsterKind = MonsterKind::Winged;
        Activity activity = Activity::Travel;
        Position position, destination, shotEnd;
        // Display history only; gameplay and monitoring use position.
        Position previousPosition;
        int home = 0, market = 0, gold = 40, cargo = 0, insight = 0, kills = 0, weapon = 0;
        float health = 100, maxHealth = 100;
        float greed = .5f, violence = .1f, wisdom = .2f;
        float cooldown = 0, actionTime = 0, deadTime = 0, shotTime = 0, hostile = 0;
        float selfDefense = 0; // Time remaining to retaliate against this NPC after it hits the player.
        bool alive = true;
        int house = -1, migrationTarget = -1, reservedHouse = -1, postalRoute = 0, postalLeg = 0;
        float migrationCooldown = 30, homeTimer = 0;
        std::uint64_t mailId = 0;
        std::vector<News> news;
        NpcBehavior::State behavior;
        Movement movement;
        MonsterCombat monsterCombat;
    };

    struct Town
    {
        std::wstring name;
        Position position;
        int gold = 1500, stock = 20, price = 8;
        float safety = 1, learning = .3f;
        std::vector<News> news;
    };

    struct House
    {
        int id = 0, town = 0;
        Position position, entrance;
        std::uint64_t owner = 0, reservedBy = 0;
    };

    struct Letter
    {
        std::uint64_t id = 0, courier = 0;
        int origin = 0, destination = 0;
        double sentAt = 0, deliveredAt = -1;
        std::vector<News> reports;
    };

    // Snapshot before instant respawn. Only local combat produces feedback.
    struct Impact
    {
        Position position;
        float damage;
        bool incoming, destroyed;
        int machineHome = -1;
    };

    bool PopImpact(Impact& hit)
    {
        if (!impactCount)
        {
            return false;
        }
        hit = impacts[--impactCount];
        return true;
    }

    void Reset(unsigned seed);
    void Update(float dt, bool playerOutside = true, float playerDefense = 0,
                const CollisionTrace& trace = {});
    void RevivePlayer();
    void SetProjectEnded(bool ended);
    bool ProjectEnded() const;
    bool IsExternalArrival(const Person& person) const;
    void RecoverAtHospital(Position entrance);
    Position RenderPosition(const Person& person) const;
    bool Fire(double range, float damage, const std::function<bool(Position, Position)>& clearShot);
    bool CanAttack(std::uint64_t id) const;
    bool CanTalk(std::uint64_t id) const;
    bool LockTarget(std::uint64_t id);
    void ClearLock();
    const Person* LockedTarget() const;
    void Interact(char action);

    struct TradeQuote
    {
        bool available = false;
        int town = -1, price = 0;
        std::wstring reason;
    };
    enum class GrowthOffer
    {
        Experience,
        Damage,
        Speed
    };

    struct GrowthQuote
    {
        TradeQuote trade;
        int level = 0, stage = 0, quantity = 0, experience = 0;
        MonsterKind material = MonsterKind::Winged;
        int sourceTown = -1;
    };

    GrowthQuote InspectGrowth(std::uint64_t merchant, GrowthOffer offer, int level, int speed) const;
    GrowthQuote BuyGrowth(std::uint64_t merchant, GrowthOffer offer, int level, int& speed);
    TradeQuote InspectMaterialExchange(std::uint64_t merchant, MonsterKind give, MonsterKind receive) const;
    TradeQuote ExchangeMaterials(std::uint64_t merchant, MonsterKind give, MonsterKind receive);
    static constexpr int MaterialExchangeCost = 3;
    const std::deque<MaterialDrop>& MaterialDrops() const;
    const MaterialDrop* FindMaterial(std::uint64_t id) const;
    bool CollectMaterial(std::uint64_t id, Position origin);
    int MaterialCount(MonsterKind kind) const;
    int TakeHuntExperience();
    static const wchar_t* MonsterName(MonsterKind kind);
    static const wchar_t* MaterialName(MonsterKind kind);

    const Person* FindPerson(std::uint64_t id) const;
    TradeQuote InspectTrade(std::uint64_t merchant, bool buyParts) const;
    bool Trade(std::uint64_t merchant, bool buyParts);
    void HoldTrader(std::uint64_t merchant);
    void HoldConversation(std::uint64_t person);
    static constexpr double TradeRange = 72;
    void TogglePK();
    void SelectNext();
    int TownAt(Position position) const;
    int NearestTown(Position position) const;
    const Person* Selected() const;
    const std::vector<Person>& People() const;
    const std::vector<Town>& Towns() const;
    const std::vector<House>& Houses() const;
    const std::vector<Letter>& Letters() const;
    int DeliveredLetters() const;
    int Migrations() const;
    int Residents(int town) const;
    int DistrictAt(std::int64_t chunkX, std::int64_t chunkY) const;
    Position HomePosition(const Person& person) const;
    Position HuntingGround(int home) const;
    const std::deque<std::wstring>& Events() const;

    const std::wstring* PlayerNotice() const
    {
        return time < noticeUntil ? &playerNotice : nullptr;
    }
    Person& Player();
    const Person& Player() const;
    bool PK() const;
    double Time() const;
    int Trades() const;
    int Respawns() const;
    static const wchar_t* JobName(Job job);
    static const wchar_t* ActivityName(Activity activity);
    static double Distance(Position a, Position b);

private:
    std::array<Impact, 32> impacts{};
    unsigned impactCount = 0;
    friend class SaveGame;
    friend class QuestJournal;
    static constexpr float StepSeconds = .1f;
    void Step(float dt, bool playerOutside, float playerDefense, const CollisionTrace& trace);
    TradeQuote InspectMerchant(std::uint64_t merchant) const;
    void PlaceMonster(Person& monster, int preferredPreset = -1);
    void Decide(Person& person);
    void Move(Person& person, Position target, float dt, bool trackProgress = true, double monsterSpeed = 42);
    void UpdateMonster(Person& monster, Person* target, float dt, float playerDefense,
                       const CollisionTrace& trace);
    static Position CombatStreetTarget(Position target);
    void GatherWalkingNeighbors();
    Position WalkingStep(const Person& person, Position toward, double budget) const;
    bool CrowdDirection(const Person& person, double angle, Position& direction) const;
    void ConsiderCrowd(Person& person, float dt);
    void MoveCrowd(Person& person, float dt);
    Position WorkPosition(const Person& person, Position center, bool patrol) const;
    void Hit(Person& attacker, Person& target, float damage);
    void Die(Person& victim, Person& killer);
    void Revive(Person& person, bool hospital = false);
    void WelcomeArrivals(float dt);
    void PinQuestClient(std::uint64_t id, int reserve);
    Position QuestClientPosition(int town) const;
    bool IsHostile(const Person& person) const;
    void Log(const std::wstring& text);
    void LogPlayer(const std::wstring& text);
    std::wstring playerNotice;
    double noticeUntil = 0;
    bool Sell(Person& person, Town& town);
    bool Buy(Person& person, Town& town);
    void RefreshNews();
    News Observe(int town) const;
    void ShareNews(Person& person, int town);
    static void MergeNews(std::vector<News>& reports, const News& report);
    bool TryMigration(Person& person);
    void CancelMigration(Person& person);
    void CompleteMigration(Person& person);
    void PostalStep(Person& person, float dt);
    double TownScore(const Person& person, const News& report) const;
    std::vector<Person> people;

    struct WalkingNeighbor
    {
        Position position;
        size_t index;
        std::uint64_t incarnation;
    };

    std::vector<WalkingNeighbor> walkingNeighbors; // Reused start-of-step scratch, not saved.
    std::vector<Town> towns;
    std::vector<House> houses;
    std::vector<Letter> letters;
    std::deque<std::wstring> events;
    std::deque<MaterialDrop> materialDrops;
    std::array<int, 3> materials{};
    std::uint64_t nextMaterial = 1;
    int huntExperience = 0;
    std::mt19937 random;
    std::uint64_t nextId = 1, selected = 0;
    std::uint64_t nextLetter = 1;
    float accumulator = 0, economyTimer = 0;
    double time = 0;
    double arrivalTime = 0;
    bool projectEnded = false;
    int trades = 0, respawns = 0;
    int deliveredLetters = 0, migrations = 0;
    bool pk = false;
    std::uint64_t questClient = 0; // Reconstructed from the quest journal on load.
    int questClientReserve = 0;
    std::uint64_t tradingTarget = 0;      // Temporary UI hold, deliberately excluded from save files.
    std::uint64_t conversationTarget = 0; // Temporary dialogue hold, deliberately excluded from saves.
    std::uint64_t lockedTarget = 0, lockedIncarnation = 0; // Transient combat selection, never saved.
};
