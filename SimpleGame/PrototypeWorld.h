#pragma once
#include "SceneGraph.h"
#include "LevelOne.h"
#include "NavigationField.h"
#include "GameEvents.h"
#include "WorldSociety.h"
#include "WorldInteraction.h"
#include "QuestJournal.h"
#include "InteriorStage.h"
#include <map>
#include <utility>
class PlayerActor;
class KoreanText;

class PrototypeWorld
{
public:
    PrototypeWorld();
    void Update(float dt, float horizontal, float vertical, bool running, int width, int height);
    void Draw(Renderer& renderer) const;
    void DrawOverlay(Renderer& renderer, KoreanText& text, bool help, bool paused) const;
    void Reset();
    void Zoom(float delta);
    void DrawCombatOverlay(KoreanText& font, int width, int height) const;
    void ToggleRange();
    void SocietyAction(char action);
    bool UseInteriorDoor();
    Interior::Area DoorInReach() const;
    bool MayorFightActive() const;
    void BeginMayorEntrance();
    void DrawMayorHud(KoreanText& font, int width, int height) const;
    bool MayorLocked() const;
    float MayorExposure() const;
    int DisabledMayorRelays() const;
    const wchar_t* MayorAttackWarning() const;
    void SetMayorLock(bool locked);
    bool FireAtMayor(float range, float damage);
    bool CinematicActive() const;
    void FinishCinematic();
    void StartIntro();

    bool RepairCallActive() const
    {
        return cinematic == Cinematic::RepairCall;
    }

    void AdvanceRepairCall();
    void IntroInput(float dt, bool held, bool click);

    bool IntroActive() const
    {
        return cinematic == Cinematic::Intro;
    }

    float DroneWake() const;
    void DrawCinematic(Renderer& renderer, KoreanText& text) const;

    Interior::Area CurrentArea() const
    {
        return area;
    }

    bool Indoors() const
    {
        return area != Interior::Area::Outside;
    }

    QuestJournal& Quests()
    {
        return quests;
    }

    const QuestJournal& Quests() const
    {
        return quests;
    }

    WorldSociety& Society()
    {
        return society;
    }

    WorldInteraction& Interaction()
    {
        return interaction;
    }

    const WorldInteraction& Interaction() const
    {
        return interaction;
    }

    const WorldSociety& Society() const
    {
        return society;
    }

    bool IsWalkable(double x, double y, double radius = 10) const;
    bool CanTravel(double x, double y, double targetX, double targetY, double radius = 10) const;
    void MoveActor(double& x, double& y, double dx, double dy, double radius = 10) const;
    PlayerActor* Player();
    const PlayerActor* Player() const;
    double PlayerX() const;
    double PlayerY() const;

    SceneGraph& Scene()
    {
        return scene;
    }

    const SceneGraph& Scene() const
    {
        return scene;
    }

    NavigationField& Navigation()
    {
        return navigation;
    }

    const NavigationField& Navigation() const
    {
        return navigation;
    }

    ActorId CombatRoot() const
    {
        return combatRoot;
    }

    LevelOne& Level()
    {
        return levelOne;
    }

    const LevelOne& Level() const
    {
        return levelOne;
    }

    void Emit(GameEvent event)
    {
        events.push_back(event);
    }

    std::vector<GameEvent> TakeEvents()
    {
        auto result = std::move(events);
        events.clear();
        return result;
    }

    void SetDebugHud(bool enabled)
    {
        debugHud = enabled;
    }

    bool DebugHud() const
    {
        return debugHud;
    }

    void ToggleChunks()
    {
        showChunks = !showChunks;
    }

    bool ShowChunkBorders() const
    {
        return debugHud && showChunks;
    }

    double CameraX() const
    {
        return cameraX + shake;
    }

    double CameraY() const
    {
        return cameraY - shake;
    }

    static constexpr double BorderRevealDistance = 150;

    float Scale() const
    {
        return CinematicActive() ? cinematicZoom : zoom;
    }

    double VisualTime() const
    {
        return visualTime;
    }

    double CityMinute() const;
    float Daylight() const;

    std::int64_t ChunkX() const;
    std::int64_t ChunkY() const;

    std::uint64_t Seed() const
    {
        return worldSeed;
    }

    std::uint64_t CollisionRevision() const
    {
        return collisionRevision;
    }

    double CollisionIndexMs() const
    {
        return collisionIndexMs;
    }

    size_t ActiveChunks() const
    {
        return chunks.size();
    }

private:
    friend class SaveGame;
    using Key = std::pair<std::int64_t, std::int64_t>;

    struct Chunk
    {
        ActorId root;
    };

    static const int ChunkSize = 384;
    static std::uint64_t Hash(std::int64_t x, std::int64_t y);
    Chunk Generate(Key key);
    void Stream(int width, int height);
    void RebuildCollisionIndex();
    ActorId BuildInterior(Interior::Area roomArea);
    void SetInterior(Interior::Area roomArea, WorldSociety::Position position);
    bool UpdateMayorFight(float dt);
    void DrawSociety(Renderer& renderer) const;
    void DrawMayorFight(Renderer& renderer) const;
    void ResetMayorFightEffects();
    void UpdateCinematic(float dt);
    void ReturnToOffice(bool revival);
    static constexpr float ReplyAt = 4.5f, CallEnd = 8.5f, RevivalEnd = 4.f;
    bool Blocked(double x, double y, double radius = 8) const;
    SceneGraph scene;
    NavigationField navigation;
    LevelOne levelOne;
    WorldSociety society;
    WorldInteraction interaction;
    QuestJournal quests;
    std::map<Key, Chunk> chunks;

    struct Obstacle
    {
        ActorId id;
        double left, top, right, bottom;

        bool operator==(const Obstacle& other) const
        {
            return id == other.id && left == other.left && top == other.top && right == other.right &&
                   bottom == other.bottom;
        }
    };

    std::vector<Obstacle> obstacles;
    std::map<Key, std::vector<Obstacle>> colliders;
    std::uint64_t collisionRevision = 0;
    double collisionIndexMs = 0;
    std::vector<GameEvent> events;
    ActorId terrainRoot = 0, combatRoot = 0, workshopRoot = 0, inspectionRoot = 0, passageRoot = 0;
    ActorId facilityRoot = 0, hospitalRoot = 0, playerId = 0, rangeId = 0;
    Interior::Area area = Interior::Area::Outside;
    bool mayorLocked = false;
    enum class MayorAttack
    {
        Orbital,
        Beam,
        MoveShock,
        StillShock
    };
    MayorAttack mayorAttack = MayorAttack::Orbital;
    unsigned nextMayorAttack = 0;
    unsigned disabledMayorRelays = 0;
    float mayorExposure = 0, mayorAttackDelay = 0, mayorWarning = 0, mayorWarningDuration = 0;
    float mayorImpactFlash = 0;
    static constexpr float MayorExposureDuration = 6.f;
    Color MayorWarningColor() const;
    double mayorShockMovement = 0;
    WorldSociety::Position mayorAttackTarget, mayorLastPlayer;

    struct Burst
    {
        WorldSociety::Impact hit{};
        Point origin;
        double start = -10;
        bool levelUp = false;
    };

    std::array<Burst, 32> bursts{};
    unsigned nextBurst = 0;
    int observedLevel = 1;
    double shake = 0;
    void AddBurst(WorldSociety::Impact hit, bool levelUp = false);
    void DrawBursts(Renderer& renderer) const;
    void ClearBursts();
    double cameraX = 32, cameraY = 32;
    float zoom = 1.15f;
    float cinematicZoom = 1.15f;
    enum class Cinematic
    {
        None,
        Intro,
        MayorEntrance,
        MayorDefeat,
        Revival,
        RepairCall,
        Homecoming,
        Hospital
    };
    Cinematic cinematic = Cinematic::None;
    float cinematicTime = 0;
    float skipHeld = 0;
    const std::wstring& IntroLine() const;
    size_t IntroVisible() const;
    static constexpr float IntroSpeech = 15, LineDuration = 4, TitleStart = IntroSpeech + 3 * LineDuration,
                           IntroEnd = TitleStart + 6;
    bool homecomingSeen = false;
    bool debugHud = false, showChunks = false;
    std::uint64_t worldSeed = 0;
    double visualTime = 0;
    double cityCycleMinutes = 0;
};
