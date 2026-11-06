#pragma once
#include "WorldSociety.h"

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
        InspectionComplete
    };

    enum class Object
    {
        None,
        RepairDrone,
        Wreck,
        Girl,
        Relay,
        Receiver,
        InspectionConsole
    };

    struct State
    {
        Phase phase = Phase::Unavailable;
        std::uint64_t client = 0;
        int house = -1, escrow = 0;
        bool rewardGranted = false;
        StoryPhase story = StoryPhase::Awakening;
    };

    void Reset(const WorldSociety& society);
    void Update(const WorldSociety& society);
    bool Restore(State saved, const WorldSociety& society);

    const State& Data() const
    {
        return state;
    }

    bool IsClient(std::uint64_t id) const;
    bool ClientMarker(std::uint64_t id) const;
    bool HasSite() const;
    bool DroneInteractable() const;
    WorldSociety::Position DronePosition(const WorldSociety& society) const;
    bool GuideTarget(const WorldSociety& society, WorldSociety::Position& target) const;
    bool AdvanceOpening();
    bool ObjectVisible(Object object) const;
    bool ObjectInteractable(Object object) const;
    WorldSociety::Position ObjectPosition(const WorldSociety& society, Object object) const;
    bool AdvanceStory(const WorldSociety& society, Object object, bool clear);
    bool CanEnterInspection() const;
    void BeginInspection();
    bool InspectEquipment(const WorldSociety& society, WorldSociety::Position player, bool clear);
    static const wchar_t* ObjectName(Object object);
    static double ObjectHeight(Object object);
    bool Accept(WorldSociety& society, std::uint64_t client, bool clear);
    bool RepairDrone(WorldSociety& society, bool clear);
    bool Report(WorldSociety& society, PlayerStats& stats, std::uint64_t client, bool clear);
    std::wstring Objective(const WorldSociety& society, bool insideInspection = false) const;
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
    bool NearClient(const WorldSociety& society, std::uint64_t client, bool clear) const;
    State state;
    std::wstring message;
};
