// User-run CPU regression tests. The command places all test saves beside its dedicated executable.
#include "SaveGame.h"
#include "RuntimeFiles.h"
#include <Windows.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include <string>
#include <iterator>
#pragma warning(push, 0)
#include "Dependencies/nlohmann/json.hpp"
#pragma warning(pop)

namespace
{
    using Json = nlohmann::json;

    std::string Read(const std::wstring& path)
    {
        std::ifstream file(path.c_str(), std::ios::binary);
        assert(file);
        return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    }

    void Write(const std::wstring& path, const std::string& bytes)
    {
        std::ofstream file(path.c_str(), std::ios::binary | std::ios::trunc);
        file << bytes;
        file.close();
        assert(file);
    }

    SaveGame::Result Complete(SaveGame& saves)
    {
        saves.Wait();
        SaveGame::Result result;
        assert(saves.Poll(result));
        assert(!saves.Busy());
        return result;
    }

    void Reject(SaveGame& saves, const std::wstring& path, const Json& json)
    {
        Write(path, json.dump());
        SaveGame::Snapshot unused;
        std::wstring error;
        assert(!saves.Load(2, unused, error));
        assert(!error.empty());
    }
} // namespace

int main()
{
    // RuntimeFiles uses the executable's directory, never the user's gameplay Saves folder.
    const auto directory = RuntimeFiles::Directory(L"Saves");
    assert(!directory.empty());
    const auto first = directory + L"slot1.json";
    const auto second = directory + L"slot2.json";
    const auto third = directory + L"slot3.json";
    SaveGame saves;
    saves.Initialize();
    SaveGame::Snapshot captured;
    captured.society.Reset(713);
    // Exercise post, population and economy before serializing rather than only testing initial state.
    for (int i = 0; i < 5000; ++i)
    {
        captured.society.Update(.1f);
    }
    captured.society.TogglePK();
    captured.society.SelectNext();
    for (const auto& person : captured.society.People())
    {
        if (person.job == WorldSociety::Job::Machine)
        {
            assert(captured.society.LockTarget(person.id));
            const_cast<WorldSociety::Person&>(person).selfDefense = 7.5f;
            break;
        }
    }
    assert(captured.society.LockedTarget());
    captured.stats.health = captured.society.Player().health;
    captured.stats.weapon = captured.society.Player().weapon;
    captured.seed = 0xFEDCBA9876543210ull; // Preserve all uint64 bits, not JSON/double-rounded values.
    captured.town = L"새벽 정비촌";
    captured.savedAt = L"2026/10/22 14:20";
    captured.timestamp = 1792646400000ll;
    captured.visualTime = 500;
    captured.attackCooldown = .35f;
    auto expected = captured;
    const auto gold = captured.society.Player().gold;
    assert(!saves.Request(-1, captured));
    assert(!saves.Request(3, captured));
    assert(saves.Request(0, captured));
    // Gameplay can mutate immediately; the saved snapshot must retain the confirmed values.
    captured.society.Player().gold += 50000;
    captured.society.Update(.1f);
    assert(Complete(saves).success);
    SaveGame::Snapshot loaded;
    std::wstring error;
    assert(saves.Load(0, loaded, error));
    assert(loaded.seed == expected.seed);
    assert(loaded.society.Player().gold == gold);
    assert(loaded.society.PK() == expected.society.PK());
    assert(!loaded.society.LockedTarget()); // Combat selection is transient, even on a copied snapshot.
    const auto savedTarget = expected.society.LockedTarget();
    assert(savedTarget && loaded.society.FindPerson(savedTarget->id)->selfDefense == 7.5f);
    assert(loaded.society.People().size() == 281 && loaded.society.Houses().size() == 280);
    assert(loaded.town == expected.town && loaded.savedAt == expected.savedAt);
    assert(loaded.attackCooldown == expected.attackCooldown);
    assert(saves.Slots()[0].valid && saves.Slots()[0].savedAt == expected.savedAt);

    // Matching future simulation checks RNG, timers, mail, migration, identity and economy restoration.
    for (int i = 0; i < 2000; ++i)
    {
        expected.society.Update(.1f);
        loaded.society.Update(.1f);
    }
    expected.timestamp = loaded.timestamp = captured.timestamp + 1000;
    assert(saves.Request(1, expected));
    assert(Complete(saves).success);
    assert(saves.Request(2, loaded));
    assert(Complete(saves).success);
    assert(Json::parse(Read(second)) == Json::parse(Read(third)));

    // A blocked temporary-file path must not truncate or replace the last good save.
    const auto prior = Read(first);
    const auto blocked = first + L".tmp";
    assert(CreateDirectoryW(blocked.c_str(), nullptr));
    assert(saves.Request(0, expected));
    assert(!Complete(saves).success);
    assert(Read(first) == prior);
    assert(RemoveDirectoryW(blocked.c_str()));

    const Json valid = Json::parse(Read(third));
    Json legacy = valid;
    for (auto& person : legacy["society"]["people"])
    {
        person.erase("selfDefense");
    }
    Write(third, legacy.dump());
    SaveGame::Snapshot oldVersionOne;
    assert(saves.Load(2, oldVersionOne, error));
    for (const auto& person : oldVersionOne.society.People())
    {
        assert(person.selfDefense == 0);
    }
    Json broken = valid;
    broken["society"]["people"][1]["selfDefense"] = 21;
    Reject(saves, third, broken);
    broken = valid;
    broken["version"] = 999;
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["id"] = broken["society"]["people"][0]["id"];
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["job"] = 999;
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["home"] = -1;
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["position"][0] = nullptr;
    Reject(saves, third, broken);
    Write(third, "{truncated");
    assert(!saves.Load(2, loaded, error));
    saves.Initialize();
    assert(saves.Slots()[2].exists && !saves.Slots()[2].valid);
    assert(saves.LatestSlot() == 1);
    assert(saves.Request(2, expected));
    assert(Complete(saves).success);
    saves.Initialize();
    for (const auto& slot : saves.Slots())
    {
        assert(slot.exists && slot.valid);
    }
    std::cout << "Save snapshot, continuation, failure preservation and corruption checks passed\n";
}
