#pragma once
#include "WorldSociety.h"
#include "PlayerStats.h"
#include "QuestJournal.h"
#include "InteriorStage.h"
#include <array>
#include <atomic>
#include <mutex>
#include <thread>
#include <string>

class PrototypeWorld;

// A snapshot owns only CPU values. The worker never touches the live world or OpenGL.
class SaveGame
{
public:
    static constexpr int SlotCount = 3;

    struct Slot
    {
        bool exists = false, valid = false;
        std::wstring town, savedAt;
        std::int64_t timestamp = 0;
        bool endingComplete = false;
    };

    struct Snapshot
    {
        WorldSociety society;
        PlayerStats stats;
        QuestJournal quests;
        Interior::Area area = Interior::Area::Outside;
        WorldSociety::Position interiorPosition;
        std::uint64_t seed = 0;
        double visualTime = 0, cityCycleMinutes = 0;
        bool homecomingSeen = false;
        float zoom = 1.15f, attackCooldown = 0;
        std::wstring town, savedAt;
        std::int64_t timestamp = 0;
    };

    struct Result
    {
        bool success = false;
        int slot = -1;
        Slot info;
        std::wstring message;
    };

    ~SaveGame();
    void Initialize();
    const std::array<Slot, SlotCount>& Slots() const;
    int LatestSlot() const;
    static Snapshot Capture(const PrototypeWorld& world);
    static void Restore(const Snapshot& snapshot, PrototypeWorld& world, int width, int height);
    bool Load(int slot, Snapshot& snapshot, std::wstring& error) const;
    bool Request(int slot, Snapshot snapshot);
    bool Poll(Result& result);
    bool Busy() const;
    void Wait();

private:
    static bool ValidStage(const Snapshot& snapshot);
    static std::string Encode(const Snapshot& snapshot);
    static Snapshot Decode(const std::string& bytes);
    std::wstring Path(int slot) const;
    void Write(int slot, Snapshot snapshot);
    std::wstring directory;
    std::array<Slot, SlotCount> slots;
    std::thread worker;
    std::atomic<bool> busy{false};
    std::mutex mutex;
    Result completed;
    bool ready = false;
};
