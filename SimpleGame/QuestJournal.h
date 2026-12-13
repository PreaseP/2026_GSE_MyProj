#pragma once
#include "InteriorStage.h"

class PlayerStats;

// CPU-owned progression; scene actors and temporary interaction state are never persisted here.
class QuestJournal
{
public:
    enum class Phase
    {
        Unavailable,
        Available,
        Visit,
        Repair,
        Report,
        Completed
    };

    enum class StoryPhase
    {
        Awakening,
        ReadRecord,
        Work,
        ReturnHome,
        FollowSound,
        MeetGirl,
        Joined,
        ReportTrace,
        FirstLead,
        ResearchInspect,
        ResearchReport,
        ResearchComplete,
        InspectionSearch,
        InspectionComplete,
        PassageSearch,
        PassageOpen,
        FacilityArrived,
        FacilityEntered,
        MayorConfronted,
        MayorDefeated,
        MayorReturned,
        GirlRevealed,
        ChamberExamined,
        ShutdownDecided,
        ReadyForShutdown,
        ProjectEnded
    };

    enum class Object
    {
        None,
        RepairDrone,
        Wreck,
        Girl,
        Relay,
        Receiver,
        InspectionConsole,
        PassagePanel,
        Mayor,
        CoreTerminal,
        SealedChamber,
        FarewellGirl,
        MemorialMayor
    };

    struct State
    {
        Phase phase = Phase::Unavailable;
        std::uint64_t client = 0;
        int house = -1, escrow = 0;
        bool rewardGranted = false;
        StoryPhase story = StoryPhase::Awakening;
        float mayorHealth = 0;
        float orientation = -1; // Outdoor seconds. Older saves have already passed this introduction.
        bool combatLesson = false;
    };

    static constexpr float MayorMaxHealth = 210;

    void Reset(const WorldSociety& society);
    void PinClient(WorldSociety& society) const;
    void Update(const WorldSociety& society);
    bool Restore(State saved, const WorldSociety& society);

    const State& Data() const
    {
        return state;
    }

    bool EndingComplete() const
    {
        return state.story == StoryPhase::ProjectEnded;
    }

    bool IsClient(std::uint64_t id) const;
    bool ClientMarker(std::uint64_t id) const;
    bool HasSite() const;
    bool DroneInteractable() const;
    WorldSociety::Position DronePosition(const WorldSociety& society) const;
    bool GuideTarget(const WorldSociety& society, WorldSociety::Position& target,
                     Interior::Area area = Interior::Area::Outside) const;
    bool AdvanceOpening();
    void BeginOrientation();
    const WorldSociety::Person* LessonTarget(const WorldSociety& society) const;
    void RecordImpact(const WorldSociety::Impact& hit);
    void TickOrientation(float dt);

    bool Orienting() const
    {
        return state.orientation >= 0;
    }

    const wchar_t* OrientationTitle() const;
    bool ObjectVisible(Object object) const;
    bool ObjectInteractable(Object object) const;
    WorldSociety::Position ObjectPosition(const WorldSociety& society, Object object) const;
    bool AdvanceStory(const WorldSociety& society, Object object, bool clear);
    bool CanEnter(Interior::Area area) const;
    void Enter(Interior::Area area);
    bool PassageOpen() const;
    bool ReachFacility(WorldSociety::Position player);
    bool DamageMayor(float damage);
    bool UseInteriorObject(const WorldSociety& society, Interior::Area area, Object object,
                           WorldSociety::Position player, bool clear);
    Object InteriorObject(Interior::Area area) const;
    static const wchar_t* ObjectName(Object object);
    static double ObjectHeight(Object object);
    bool Accept(WorldSociety& society, std::uint64_t client, bool clear);
    bool RepairDrone(WorldSociety& society, bool clear);
    bool Report(WorldSociety& society, PlayerStats& stats, std::uint64_t client, bool clear);
    std::wstring Objective(const WorldSociety& society, Interior::Area area = Interior::Area::Outside) const;
    std::wstring Details(const WorldSociety& society) const;

    const std::wstring& Message() const
    {
        return message;
    }

    static const char* Id()
    {
        return "prototype.drone_repair.01";
    }

private:
    static constexpr int RepairPayment = 20;
    bool NearClient(const WorldSociety& society, std::uint64_t client, bool clear) const;
    State state;
    std::wstring message;
};
