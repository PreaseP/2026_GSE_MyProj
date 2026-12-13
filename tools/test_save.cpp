// User-run CPU regression tests. The command places all test saves beside its dedicated executable.
#include "SaveGame.h"
#include "RuntimeFiles.h"
#include <Windows.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include <string>
#include <iterator>
#include <limits>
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

    SaveGame::Snapshot RoundTrip(SaveGame& saves, const SaveGame::Snapshot& snapshot)
    {
        assert(saves.Request(0, snapshot));
        const auto result = Complete(saves);
        assert(result.success && result.info.endingComplete == snapshot.quests.EndingComplete());
        assert(saves.Slots()[0].endingComplete == snapshot.quests.EndingComplete());
        SaveGame::Snapshot loaded;
        std::wstring error;
        assert(saves.Load(0, loaded, error));
        assert(loaded.quests.Data().phase == snapshot.quests.Data().phase);
        assert(loaded.quests.Data().escrow == snapshot.quests.Data().escrow);
        assert(loaded.quests.Data().rewardGranted == snapshot.quests.Data().rewardGranted);
        assert(loaded.quests.Data().client == snapshot.quests.Data().client);
        assert(loaded.quests.Data().house == snapshot.quests.Data().house);
        assert(loaded.quests.Data().story == snapshot.quests.Data().story);
        assert(loaded.quests.Data().mayorHealth == snapshot.quests.Data().mayorHealth);
        assert(loaded.cityCycleMinutes == snapshot.cityCycleMinutes);
        assert(loaded.homecomingSeen == snapshot.homecomingSeen);
        assert(loaded.area == snapshot.area);
        if (snapshot.area != Interior::Area::Outside)
        {
            assert(WorldSociety::Distance(loaded.interiorPosition, snapshot.interiorPosition) == 0);
            assert(WorldSociety::Distance(loaded.society.Player().position,
                                          snapshot.society.Player().position) == 0);
        }
        for (size_t i = 0; i < snapshot.society.People().size(); ++i)
        {
            const auto& person = snapshot.society.People()[i];
            const auto& restoredPerson = loaded.society.People()[i];
            if (person.job == WorldSociety::Job::Machine)
            {
                assert(person.monsterKind == restoredPerson.monsterKind &&
                       person.name == restoredPerson.name);
                assert(WorldSociety::Distance(person.destination, restoredPerson.destination) == 0);
                const auto& combat = person.monsterCombat;
                const auto& restoredCombat = restoredPerson.monsterCombat;
                assert(combat.target == restoredCombat.target &&
                       combat.incarnation == restoredCombat.incarnation &&
                       combat.windup == restoredCombat.windup &&
                       WorldSociety::Distance(combat.aim, restoredCombat.aim) == 0);
            }
            const auto& before = snapshot.society.People()[i].behavior;
            const auto& after = loaded.society.People()[i].behavior;
            assert(before.waiting == after.waiting && before.remaining == after.remaining &&
                   before.cycle == after.cycle && before.settleTime == after.settleTime);
            assert(before.crowdMoving == after.crowdMoving && before.crowdX == after.crowdX &&
                   before.crowdY == after.crowdY && before.crowdCooldown == after.crowdCooldown);
            assert((before.active == NpcBehavior::Decision::Separate) ==
                   (after.active == NpcBehavior::Decision::Separate));
            const auto& route = snapshot.society.People()[i].movement;
            const auto& restored = loaded.society.People()[i].movement;
            assert(route.initialized == restored.initialized && route.task == restored.task &&
                   route.horizontalFirst == restored.horizontalFirst && route.stage == restored.stage &&
                   route.stalled == restored.stalled && route.recoveries == restored.recoveries);
            assert(WorldSociety::Distance(route.origin, restored.origin) == 0 &&
                   WorldSociety::Distance(route.target, restored.target) == 0 &&
                   WorldSociety::Distance(route.progress, restored.progress) == 0);
        }
        return loaded;
    }

    void CheckWorkshop(SaveGame& saves, const std::wstring& first, const std::wstring& third)
    {
        SaveGame::Snapshot game;
        game.society.Reset(123);
        game.quests.Reset(game.society);
        game.seed = 123;
        game.town = L"새벽 정비촌 · 드론 정비소 실내";
        game.savedAt = L"2026/11/06 14:20";
        game.timestamp = 1793942400000ll;
        game.area = Interior::Area::Workshop;
        game.interiorPosition = {128, 112};
        const auto entrance = Interior::Workshop().entrance;
        game.society.Player().position = entrance;
        auto& hostile = const_cast<WorldSociety::Person&>(*game.society.FindPerson(2));
        hostile.position = hostile.destination = {entrance.x + 12, entrance.y};
        hostile.hostile = 20;
        hostile.actionTime = 100;
        auto outside = game.society;
        outside.Update(.1f);
        assert(outside.Player().health < game.stats.health);
        game.society.Update(.1f, false);
        assert(game.society.Time() > 0 && game.society.Player().health == game.stats.health);
        const auto loaded = RoundTrip(saves, game);
        assert(loaded.area == Interior::Area::Workshop && loaded.society.Time() == game.society.Time());
        assert(WorldSociety::Distance(loaded.interiorPosition, game.interiorPosition) == 0);
        assert(Interior::Workshop().ValidReturn(loaded.society.Player().position));

        const Json valid = Json::parse(Read(first));
        Json invalid = valid;
        invalid["stage"]["position"] = {40, 40}; // Workbench collision.
        Reject(saves, third, invalid);
        invalid = valid;
        invalid["stage"]["returnPosition"] = {284, 91}; // Building wall.
        Reject(saves, third, invalid);
        invalid = valid;
        invalid["stage"]["id"] = "unknown";
        Reject(saves, third, invalid);
        invalid = valid;
        invalid.erase("stage");
        Reject(saves, third, invalid);
    }

    void CheckQuest(SaveGame& saves, const std::wstring& first, const std::wstring& third)
    {
        using Phase = QuestJournal::Phase;
        using Story = QuestJournal::StoryPhase;
        using Object = QuestJournal::Object;
        using Area = Interior::Area;
        SaveGame::Snapshot game;
        game.society.Reset(321);
        game.quests.Reset(game.society);
        game.quests.PinClient(game.society);
        game.seed = 321;
        game.town = L"새벽 정비촌";
        game.savedAt = L"2026/10/23 14:20";
        game.timestamp = 1792732800000ll;
        assert(game.quests.Data().phase == Phase::Available);
        assert(!game.quests.ClientMarker(game.quests.Data().client));
        assert(!game.quests.ObjectVisible(Object::Girl) && !game.quests.ObjectVisible(Object::Wreck));
        assert(!game.quests.ClientMarker(0) && !game.quests.DroneInteractable());
        WorldSociety::Position guide;
        const auto initialClient = game.quests.Data().client;
        assert(game.society.FindPerson(initialClient)->home == 1);
        assert(game.quests.GuideTarget(game.society, guide));
        assert(game.society.TownAt(guide) == 1 &&
               WorldSociety::Distance(guide, game.society.Player().position) > 2000);
        const auto anchor = guide;
        for (int i = 0; i < 35; ++i)
        {
            game.society.Update(.1f);
        }
        assert(WorldSociety::Distance(game.society.FindPerson(initialClient)->position, anchor) == 0);
        game = RoundTrip(saves, game);
        game.quests.PinClient(
            game.society); // Restoring a live world derives the anchor from the saved client ID.
        const auto clientId = game.quests.Data().client;
        const auto idle = game.quests.Data();
        game.society.Player().position = game.quests.DronePosition(game.society);
        game.quests.Update(game.society);
        assert(game.quests.Data().phase == idle.phase); // Visiting before acceptance never starts the quest.
        assert(!game.quests.RepairDrone(game.society, true));
        auto& client = const_cast<WorldSociety::Person&>(*game.society.FindPerson(clientId));
        auto& player = game.society.Player();
        player.position = client.position;
        const auto initial = client.gold;
        assert(!game.quests.Accept(game.society, clientId, true));
        assert(game.quests.AdvanceOpening() && game.quests.Data().story == Story::ReadRecord);
        assert(!game.quests.Accept(game.society, clientId, true));
        assert(game.quests.AdvanceOpening() && game.quests.Data().story == Story::Work);
        {
            auto opening = game;
            opening.quests.BeginOrientation();
            opening.quests.TickOrientation(6);
            opening = RoundTrip(saves, opening);
            assert(opening.quests.Data().orientation == 6);
            assert(!opening.quests.GuideTarget(opening.society, guide));
            assert(!opening.quests.ClientMarker(clientId));
            assert(!opening.quests.Accept(opening.society, clientId, true));
            opening.quests.TickOrientation(30);
            assert(opening.quests.Orienting() && opening.quests.AdvanceOpening());
            assert(opening.quests.ClientMarker(clientId));
            assert(opening.quests.GuideTarget(opening.society, guide));
        }
        assert(game.quests.ClientMarker(clientId));
        assert(game.quests.GuideTarget(game.society, guide) && WorldSociety::Distance(guide, anchor) == 0);
        assert(!game.quests.Accept(game.society, 0, true));
        assert(!game.quests.Accept(game.society, clientId, false));
        client.gold = 0;
        assert(!game.quests.Accept(game.society, clientId, true));
        client.gold = initial;
        assert(game.quests.Accept(game.society, clientId, true));
        assert(client.gold == initial - 20 && game.quests.Data().escrow == 20);
        assert(!game.quests.ClientMarker(clientId) && game.quests.DroneInteractable());
        assert(!game.quests.Accept(game.society, clientId, true));
        assert(!game.quests.RepairDrone(game.society, true));
        game = RoundTrip(saves, game); // Re-resolve all references after assigning a restored world.
        auto position = game.quests.DronePosition(game.society);
        assert(game.quests.GuideTarget(game.society, guide));
        assert(WorldSociety::Distance(guide, position) == 0);
        game.society.Player().position = position;
        game.quests.Update(game.society);
        assert(game.quests.Data().phase == Phase::Repair);
        assert(!game.quests.ClientMarker(clientId) && game.quests.DroneInteractable());
        game = RoundTrip(saves, game);
        assert(!game.quests.RepairDrone(game.society, false));
        assert(game.quests.RepairDrone(game.society, true));
        assert(game.quests.ClientMarker(clientId) && !game.quests.DroneInteractable());
        assert(!game.quests.RepairDrone(game.society, true));
        assert(!game.quests.Report(game.society, game.stats, clientId, true));
        game = RoundTrip(saves, game);
        // The NPC may move or immediately respawn; the prototype retains its ID and the original work site.
        auto& returnedClient = const_cast<WorldSociety::Person&>(*game.society.FindPerson(clientId));
        ++returnedClient.incarnation;
        returnedClient.position = {32, 32};
        returnedClient.previousPosition = returnedClient.position;
        assert(game.quests.GuideTarget(game.society, guide));
        assert(WorldSociety::Distance(guide, returnedClient.position) == 0);
        game.society.Player().position = returnedClient.position;
        assert(WorldSociety::Distance(position, game.quests.DronePosition(game.society)) == 0);
        assert(!game.quests.Report(game.society, game.stats, clientId, false));
        returnedClient.hostile = 20;
        assert(!game.quests.Report(game.society, game.stats, clientId, true));
        returnedClient.hostile = 0;
        const auto money = game.society.Player().gold;
        game.society.Player().gold = (std::numeric_limits<int>::max)();
        assert(!game.quests.Report(game.society, game.stats, clientId, true));
        assert(game.quests.Data().escrow == 20 && !game.quests.Data().rewardGranted);
        game.society.Player().gold = money;
        assert(game.quests.Report(game.society, game.stats, clientId, true));
        assert(game.society.Player().gold == money + 20 && game.stats.experience == 8);
        assert(game.quests.Data().phase == Phase::Completed && !game.quests.DroneInteractable());
        assert(!game.quests.ClientMarker(clientId));
        assert(game.quests.Data().story == Story::ReturnHome && game.quests.GuideTarget(game.society, guide));
        assert(game.quests.Data().combatLesson && game.quests.LessonTarget(game.society));
        assert(!Interior::Workshop().ValidReturn(guide) && !game.quests.ObjectVisible(Object::Girl));
        assert(!game.quests.Report(game.society, game.stats, clientId, true));
        game = RoundTrip(saves, game);
        assert(!game.quests.Report(game.society, game.stats, clientId, true));
        assert(game.society.Player().gold == money + 20 && game.stats.experience == 8);
        game.quests.Update(game.society);
        assert(game.quests.Data().story == Story::ReturnHome);
        assert(!game.quests.AdvanceStory(game.society, Object::Wreck, true));
        game.society.Player().position = Interior::Workshop().entrance;
        game.quests.Update(game.society);
        game.quests.RecordImpact({guide, 10, false, true, 1});
        game.quests.RecordImpact({guide, 10, false, false, 0});
        assert(game.quests.Data().combatLesson && game.quests.Data().story == Story::ReturnHome);
        game.quests.RecordImpact({guide, 10, false, true, 0});
        assert(!game.quests.Data().combatLesson && game.quests.GuideTarget(game.society, guide));
        assert(Interior::Workshop().ValidReturn(guide));
        game.quests.Update(game.society);
        assert(game.quests.Data().story == Story::FollowSound && !game.quests.ObjectVisible(Object::Girl));
        game = RoundTrip(saves, game);
        assert(!game.quests.AdvanceStory(game.society, Object::Wreck, true));
        game.society.Player().position = game.quests.ObjectPosition(game.society, Object::Wreck);
        assert(!game.quests.AdvanceStory(game.society, Object::Girl, true));
        assert(!game.quests.AdvanceStory(game.society, Object::Wreck, false));
        assert(!game.quests.ObjectVisible(Object::Relay));
        assert(game.quests.AdvanceStory(game.society, Object::Wreck, true));
        assert(game.quests.Data().story == Story::MeetGirl && game.quests.ObjectVisible(Object::Girl));
        game = RoundTrip(saves, game);
        assert(game.quests.AdvanceStory(game.society, Object::Girl, true));
        assert(game.quests.Data().story == Story::Joined && game.quests.GuideTarget(game.society, guide));
        assert(WorldSociety::Distance(guide, game.quests.ObjectPosition(game.society, Object::Relay)) == 0);
        assert(!game.quests.AdvanceStory(game.society, Object::Girl, true));
        assert(!game.quests.AdvanceStory(game.society, Object::Relay, true));
        game = RoundTrip(saves, game);
        game.society.Player().position = game.quests.ObjectPosition(game.society, Object::Relay);
        assert(!game.quests.AdvanceStory(game.society, Object::Relay, false));
        assert(game.quests.AdvanceStory(game.society, Object::Relay, true));
        assert(game.quests.Data().story == Story::ReportTrace &&
               game.quests.GuideTarget(game.society, guide));
        assert(WorldSociety::Distance(guide, game.quests.ObjectPosition(game.society, Object::Girl)) == 0);
        assert(!game.quests.AdvanceStory(game.society, Object::Relay, true));
        assert(!game.quests.AdvanceStory(game.society, Object::Girl, true));
        game = RoundTrip(saves, game);
        game.society.Player().position = game.quests.ObjectPosition(game.society, Object::Girl);
        assert(game.quests.AdvanceStory(game.society, Object::Girl, true));
        assert(game.quests.Data().story == Story::FirstLead && game.quests.GuideTarget(game.society, guide));
        const auto receiver = game.quests.ObjectPosition(game.society, Object::Receiver);
        assert(WorldSociety::Distance(guide, receiver) == 0 && !game.quests.ObjectVisible(Object::Receiver));
        assert(!game.quests.AdvanceStory(game.society, Object::Girl, true));
        game = RoundTrip(saves, game);
        game.quests.Update(game.society);
        assert(game.quests.Data().story == Story::FirstLead);
        game.society.Player().position = receiver;
        assert(!game.quests.AdvanceStory(game.society, Object::Receiver, true));
        game.quests.Update(game.society);
        assert(game.quests.Data().story == Story::ResearchInspect &&
               game.quests.ObjectVisible(Object::Receiver));
        game = RoundTrip(saves, game);
        assert(!game.quests.AdvanceStory(game.society, Object::Receiver, false));
        assert(game.quests.AdvanceStory(game.society, Object::Receiver, true));
        assert(game.quests.Data().story == Story::ResearchReport &&
               game.quests.GuideTarget(game.society, guide));
        assert(!game.quests.CanEnter(Area::Inspection) && !game.quests.CanEnter(Area::Passage));
        game.quests.Enter(Area::Inspection);
        assert(game.quests.Data().story == Story::ResearchReport);
        assert(WorldSociety::Distance(guide, game.quests.ObjectPosition(game.society, Object::Girl)) == 0);
        assert(!game.quests.AdvanceStory(game.society, Object::Receiver, true));
        assert(!game.quests.AdvanceStory(game.society, Object::Girl, true));
        game = RoundTrip(saves, game);
        game.society.Player().position = game.quests.ObjectPosition(game.society, Object::Girl);
        assert(game.quests.AdvanceStory(game.society, Object::Girl, true));
        assert(game.quests.Data().story == Story::ResearchComplete &&
               game.quests.GuideTarget(game.society, guide) && game.quests.CanEnter(Area::Inspection));
        assert(!game.quests.CanEnter(Area::Passage));
        const auto& inspection = Interior::Inspection();
        assert(inspection.ValidReturn(guide));
        assert(!game.quests.ObjectInteractable(Object::InspectionConsole));
        assert(!game.quests.AdvanceStory(game.society, Object::Girl, true));
        assert(game.society.Player().gold == money + 20 && game.stats.experience == 8);
        game = RoundTrip(saves, game);
        game.quests.Enter(Area::Inspection);
        game.area = Area::Inspection;
        game.society.Player().position = inspection.entrance;
        game.interiorPosition = inspection.spawn;
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::InspectionSearch &&
               game.quests.ObjectInteractable(Object::InspectionConsole));
        const auto inspect = [&](bool clear)
        {
            return game.quests.UseInteriorObject(game.society, game.area, Object::InspectionConsole,
                                                 game.interiorPosition, clear);
        };
        assert(!inspect(true));
        const auto valid = Json::parse(Read(first));
        auto bad = valid;
        bad["quests"][0]["storyPhase"] = static_cast<int>(Story::ResearchComplete);
        Reject(saves, third, bad);
        bad = valid;
        bad["stage"]["returnPosition"] = {284, 70};
        Reject(saves, third, bad);
        game.interiorPosition = {132, 54};
        assert(!inspect(false));
        assert(inspect(true));
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::InspectionComplete);
        assert(!game.quests.ObjectInteractable(Object::InspectionConsole));
        assert(!inspect(true));
        game.area = Area::Outside;
        game = RoundTrip(saves, game);
        assert(inspection.ValidReturn(game.society.Player().position));
        game.quests.Enter(Area::Inspection);
        assert(game.quests.Data().story == Story::InspectionComplete);

        const auto& passage = Interior::Passage();
        assert(game.quests.CanEnter(Area::Passage) && game.quests.GuideTarget(game.society, guide));
        assert(passage.ValidReturn(guide));
        game.quests.Enter(Area::Passage);
        game.area = Area::Passage;
        game.society.Player().position = passage.entrance;
        game.interiorPosition = passage.spawn;
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::PassageSearch && !game.quests.PassageOpen());
        assert(!game.quests.ReachFacility(Interior::FacilityApproach()));
        const auto locked = Json::parse(Read(first));
        bad = locked;
        bad["stage"]["position"] = {132, 82};
        Reject(saves, third, bad); // The facility side cannot be reached with the gate locked.
        bad = locked;
        bad["quests"][0]["storyPhase"] = static_cast<int>(Story::InspectionComplete);
        Reject(saves, third, bad);
        const auto open = [&](bool clear)
        {
            return game.quests.UseInteriorObject(game.society, game.area, Object::PassagePanel,
                                                 game.interiorPosition, clear);
        };
        assert(!open(true));
        game.interiorPosition = {190, 212};
        assert(!open(false) && open(true) && !open(true));
        game = RoundTrip(saves, game);
        assert(game.quests.PassageOpen() && game.quests.GuideTarget(game.society, guide, game.area));
        assert(!game.quests.CanEnter(Area::Facility));
        assert(WorldSociety::Distance(guide, Interior::FacilityApproach()) == 0);
        assert(!game.quests.ReachFacility(game.interiorPosition));
        game.area = Area::Outside;
        game = RoundTrip(saves, game);
        assert(passage.ValidReturn(game.society.Player().position));
        game.quests.Enter(Area::Passage);
        game.area = Area::Passage;
        game.interiorPosition = Interior::FacilityApproach();
        assert(game.quests.ReachFacility(game.interiorPosition));
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::FacilityArrived && game.quests.PassageOpen());
        assert(!game.quests.ReachFacility(game.interiorPosition));
        assert(game.quests.CanEnter(Area::Facility) &&
               game.quests.GuideTarget(game.society, guide, game.area));
        assert(WorldSociety::Distance(guide, Interior::FacilityApproach()) == 0);
        assert(!game.quests.ObjectInteractable(Object::Mayor));

        const auto& facility = Interior::Facility();
        game.quests.Enter(Area::Facility);
        game.area = Area::Facility;
        game.interiorPosition = facility.spawn;
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::FacilityEntered);
        assert(facility.ValidReturn(game.society.Player().position) &&
               passage.ValidReturn(game.society.Player().position));
        assert(game.quests.GuideTarget(game.society, guide, game.area) &&
               WorldSociety::Distance(guide, Interior::Mayor()) == 0);
        const auto entered = Json::parse(Read(first));
        bad = entered;
        bad["quests"][0]["storyPhase"] = static_cast<int>(Story::FacilityArrived);
        Reject(saves, third, bad);
        bad = entered;
        bad["stage"]["returnPosition"] = {132, 82}; // Passage-local portal is never a world anchor.
        Reject(saves, third, bad);
        const auto confront = [&](Area area, bool clear)
        {
            return game.quests.UseInteriorObject(game.society, area, Object::Mayor, game.interiorPosition,
                                                 clear);
        };
        assert(!confront(Area::Facility, true));
        assert(!game.quests.DamageMayor(14));
        game.interiorPosition = {160, 158};
        assert(!confront(Area::Passage, true));
        assert(!confront(Area::Facility, false));
        assert(confront(Area::Facility, true));
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::MayorConfronted &&
               game.quests.ObjectVisible(Object::Mayor));
        assert(!game.quests.ObjectInteractable(Object::CoreTerminal));
        assert(game.quests.Data().mayorHealth == QuestJournal::MayorMaxHealth);
        auto legacyEncounter = Json::parse(Read(first));
        legacyEncounter["quests"][0].erase("mayorHealth");
        Write(third, legacyEncounter.dump());
        SaveGame::Snapshot legacy;
        std::wstring error;
        assert(saves.Load(2, legacy, error) &&
               legacy.quests.Data().mayorHealth == QuestJournal::MayorMaxHealth);
        assert(!confront(Area::Facility, true));
        assert(!game.quests.DamageMayor(-14));
        assert(game.quests.DamageMayor(14));
        game = RoundTrip(saves, game);
        assert(game.quests.Data().mayorHealth == QuestJournal::MayorMaxHealth - 14);
        bad = Json::parse(Read(first));
        bad["quests"][0]["mayorHealth"] = 0;
        Reject(saves, third, bad);
        bad["quests"][0]["mayorHealth"] = 211;
        Reject(saves, third, bad);

        auto defeatedPlayer = game.society;
        const auto incarnation = defeatedPlayer.Player().incarnation;
        defeatedPlayer.Player().health = 0;
        defeatedPlayer.RevivePlayer();
        assert(defeatedPlayer.Player().health == defeatedPlayer.Player().maxHealth &&
               defeatedPlayer.Player().incarnation == incarnation + 1);
        assert(WorldSociety::Distance(defeatedPlayer.Player().position,
                                      defeatedPlayer.HomePosition(defeatedPlayer.Player())) == 0);
        game.area = Area::Passage;
        game.interiorPosition = Interior::FacilityApproach();
        game = RoundTrip(saves, game);
        assert(game.quests.PassageOpen() && game.quests.CanEnter(Area::Facility));
        game.quests.Enter(Area::Facility);
        assert(game.quests.Data().story == Story::MayorConfronted);
        assert(game.quests.Data().mayorHealth == QuestJournal::MayorMaxHealth - 14);
        game.area = Area::Facility;
        game.interiorPosition = facility.spawn;
        assert(game.quests.DamageMayor(QuestJournal::MayorMaxHealth));
        assert(!game.quests.DamageMayor(14));
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::MayorDefeated && game.quests.Data().mayorHealth == 0);
        assert(!game.quests.ObjectVisible(Object::Mayor) && game.quests.GuideTarget(game.society, guide));
        assert(passage.ValidReturn(guide));
        assert(game.quests.InteriorObject(game.area) == Object::CoreTerminal &&
               game.quests.GuideTarget(game.society, guide, game.area));
        assert(WorldSociety::Distance(guide, Interior::CoreTerminal()) == 0);
        const auto inspectCore = [&](bool clear)
        {
            return game.quests.UseInteriorObject(game.society, game.area, Object::CoreTerminal,
                                                 game.interiorPosition, clear);
        };
        assert(!inspectCore(true));
        game.interiorPosition = {209, 132};
        assert(!confront(Area::Facility, true) && !inspectCore(false));
        assert(inspectCore(true));
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::MayorReturned && !inspectCore(true));
        assert(game.quests.ObjectVisible(Object::Mayor) && game.quests.ObjectInteractable(Object::Mayor));
        assert(game.quests.GuideTarget(game.society, guide, game.area) &&
               WorldSociety::Distance(guide, Interior::ReturnedMayor()) == 0);
        game.area = Area::Passage;
        game.interiorPosition = Interior::FacilityApproach();
        game = RoundTrip(saves, game);
        assert(game.quests.GuideTarget(game.society, guide, game.area));
        assert(WorldSociety::Distance(guide, Interior::FacilityApproach()) == 0);
        game.quests.Enter(Area::Facility);
        game.area = Area::Facility;
        game.interiorPosition = {154, 248};
        assert(confront(game.area, true));
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::GirlRevealed && game.quests.Data().mayorHealth == 0);
        assert(game.quests.ObjectVisible(Object::Mayor) && !game.quests.ObjectInteractable(Object::Mayor));
        assert(!confront(game.area, true) && !game.quests.DamageMayor(14));
        assert(game.quests.GuideTarget(game.society, guide, game.area));
        assert(WorldSociety::Distance(guide, Interior::SealedChamber()) == 0);
        const auto inspectChamber = [&](bool clear)
        {
            return game.quests.UseInteriorObject(game.society, game.area, Object::SealedChamber,
                                                 game.interiorPosition, clear);
        };
        assert(!inspectChamber(true));
        game.interiorPosition = {46, 198};
        assert(!inspectChamber(false));
        assert(inspectChamber(true));
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::ChamberExamined && !inspectChamber(true));
        assert(!confront(game.area, true));
        assert(game.quests.GuideTarget(game.society, guide, game.area));
        assert(WorldSociety::Distance(guide, Interior::ReturnedMayor()) == 0);
        game.area = Area::Outside;
        game = RoundTrip(saves, game);
        assert(game.quests.GuideTarget(game.society, guide) && passage.ValidReturn(guide));
        game.quests.Enter(Area::Facility);
        game.area = Area::Facility;
        game.interiorPosition = {154, 248};
        assert(!confront(game.area, false));
        assert(confront(game.area, true));
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::ShutdownDecided && game.quests.Data().mayorHealth == 0);
        assert(game.quests.ObjectVisible(Object::Mayor) && !game.quests.ObjectInteractable(Object::Mayor));
        assert(!confront(game.area, true) && !inspectCore(true) && !inspectChamber(true));
        assert(game.quests.ObjectVisible(Object::FarewellGirl) && game.quests.ObjectVisible(Object::Girl));
        assert(game.quests.GuideTarget(game.society, guide, game.area));
        assert(WorldSociety::Distance(guide, Interior::FacilityCompanion()) == 0);
        const auto farewell = [&](bool clear)
        {
            return game.quests.UseInteriorObject(game.society, game.area, Object::FarewellGirl,
                                                 game.interiorPosition, clear);
        };
        assert(!farewell(true));
        game.interiorPosition = {108, 200};
        assert(!farewell(false));
        assert(farewell(true));
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::ReadyForShutdown);
        assert(game.quests.ObjectVisible(Object::FarewellGirl) && !farewell(true));
        assert(game.quests.GuideTarget(game.society, guide, game.area));
        assert(WorldSociety::Distance(guide, Interior::CoreTerminal()) == 0);
        game.area = Area::Passage;
        game.interiorPosition = Interior::FacilityApproach();
        game = RoundTrip(saves, game);
        assert(game.quests.CanEnter(Area::Facility) && !inspectCore(true));
        game.quests.Enter(Area::Facility);
        game.area = Area::Facility;
        game.interiorPosition = {209, 132};
        assert(!inspectCore(false));
        const auto worldTime = game.society.Time();
        const auto population = game.society.People().size();
        assert(inspectCore(true));
        game.cityCycleMinutes = 973.5;
        game = RoundTrip(saves, game);
        assert(game.quests.Data().story == Story::ProjectEnded && game.quests.Data().mayorHealth == 0);
        assert(game.quests.ObjectVisible(Object::Mayor));
        assert(!game.quests.ObjectVisible(Object::FarewellGirl) && !game.quests.ObjectVisible(Object::Girl));
        assert(!farewell(true) && !inspectCore(true) && !game.quests.DamageMayor(14));
        assert(!game.quests.GuideTarget(game.society, guide, game.area));
        game.area = Area::Outside;
        game.homecomingSeen = true;
        game = RoundTrip(saves, game);
        assert(passage.ValidReturn(game.society.Player().position));
        assert(game.society.Time() == worldTime && game.society.People().size() == population);
        assert(game.quests.CanEnter(Area::Facility) && !game.quests.GuideTarget(game.society, guide));
        saves.Initialize();
        assert(saves.Slots()[0].endingComplete);
        auto ended = Json::parse(Read(first));
        auto legacyEnded = ended;
        legacyEnded.erase("cityCycleMinutes");
        legacyEnded.erase("homecomingSeen");
        legacyEnded["society"].erase("arrivalTime");
        Write(third, legacyEnded.dump());
        SaveGame::Snapshot oldEnding;
        assert(saves.Load(2, oldEnding, error) && oldEnding.quests.EndingComplete() &&
               oldEnding.cityCycleMinutes == 0 && !oldEnding.homecomingSeen);
        ended["cityCycleMinutes"] = 1440;
        Reject(saves, third, ended);

        auto hospital = game;
        hospital.area = Area::Hospital;
        hospital.interiorPosition = Interior::Hospital().spawn;
        hospital.society.RecoverAtHospital(Interior::Hospital().entrance);
        hospital.stats.health = hospital.society.Player().health;
        hospital = RoundTrip(saves, hospital);
        assert(hospital.quests.CanEnter(Area::Hospital) && hospital.homecomingSeen);
        assert(Interior::Hospital().ValidReturn(hospital.society.Player().position));

        QuestJournal invalid;
        auto state = game.quests.Data();
        state.escrow = 20;
        assert(!invalid.Restore(state, game.society));
        state = game.quests.Data();
        state.rewardGranted = false;
        assert(!invalid.Restore(state, game.society));
        state = game.quests.Data();
        state.house = 999;
        assert(!invalid.Restore(state, game.society));
        state = game.quests.Data();
        state.phase = static_cast<Phase>(999);
        assert(!invalid.Restore(state, game.society));
        state = game.quests.Data();
        state.phase = Phase::Available;
        state.rewardGranted = false;
        assert(!invalid.Restore(state, game.society));
        state = game.quests.Data();
        state.story = Story::Awakening; // A legacy completed quest never grants story facts by itself.
        assert(invalid.Restore(state, game.society));
        assert(!invalid.ObjectVisible(Object::Girl) && invalid.AdvanceOpening() && invalid.AdvanceOpening());
        assert(invalid.Data().story == Story::ReturnHome);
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
    captured.quests.Reset(captured.society);
    // Exercise post, population and economy before serializing rather than only testing initial state.
    for (int i = 0; i < 5000; ++i)
    {
        captured.society.Update(.1f);
    }
    captured.society.TogglePK();
    auto& settling = const_cast<WorldSociety::Person&>(*captured.society.FindPerson(2)).behavior;
    settling.waiting = true;
    settling.remaining = 3;
    settling.settleTime = 1.5f;
    settling.crowdMoving = true;
    settling.crowdX = 1;
    settling.crowdY = 0;
    settling.crowdCooldown = .75f;
    settling.active = NpcBehavior::Decision::Separate;
    const auto savedPosition = captured.society.Player().position;
    const auto& machine = captured.society.People()[31];
    const auto harvestedKind = machine.monsterKind;
    int harvestedQuantity = 0;
    const auto clearShot = [](WorldSociety::Position, WorldSociety::Position)
    {
        return true;
    };
    for (int kill = 0; kill < 2; ++kill)
    {
        captured.society.Player().position = machine.position;
        captured.society.Player().cooldown = 0;
        assert(captured.society.LockTarget(machine.id) && captured.society.Fire(60, 999, clearShot));
        if (kill == 0)
        {
            const auto& drops = captured.society.MaterialDrops();
            assert(drops.size() == 1);
            harvestedQuantity = drops.front().quantity;
            assert(captured.society.CollectMaterial(drops.front().id, captured.society.Player().position));
        }
    }
    captured.society.Player().position = savedPosition;
    captured.stats.AddExperience(captured.society.TakeHuntExperience());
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
    captured.society.Player().weapon = captured.stats.weapon = 8;
    captured.stats.attackSpeed = 2;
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
    assert(loaded.society.FindPerson(2)->behavior.active == NpcBehavior::Decision::Separate);
    assert(loaded.society.FindPerson(2)->behavior.settleTime == 1.5f);
    for (size_t i = 0; i < expected.society.People().size(); ++i)
    {
        const auto& before = expected.society.People()[i].movement;
        const auto& after = loaded.society.People()[i].movement;
        assert(before.initialized == after.initialized && before.task == after.task &&
               before.stage == after.stage && before.horizontalFirst == after.horizontalFirst &&
               before.stalled == after.stalled && before.recoveries == after.recoveries);
        assert(WorldSociety::Distance(before.origin, after.origin) == 0 &&
               WorldSociety::Distance(before.target, after.target) == 0 &&
               WorldSociety::Distance(before.progress, after.progress) == 0);
    }
    const auto savedTarget = expected.society.LockedTarget();
    assert(savedTarget && loaded.society.FindPerson(savedTarget->id)->selfDefense == 7.5f);
    assert(loaded.society.People().size() == 281 && loaded.society.Houses().size() == 280);
    assert(loaded.town == expected.town && loaded.savedAt == expected.savedAt);
    assert(loaded.attackCooldown == expected.attackCooldown);
    assert(loaded.stats.weapon == 8 && loaded.stats.attackSpeed == 2);
    assert(loaded.stats.experience == expected.stats.experience);
    assert(loaded.society.MaterialCount(harvestedKind) == harvestedQuantity);
    assert(loaded.society.MaterialDrops().size() == 1 && expected.society.MaterialDrops().size() == 1);
    const auto savedDrop = expected.society.MaterialDrops().front();
    const auto restoredDrop = loaded.society.FindMaterial(savedDrop.id);
    assert(restoredDrop && restoredDrop->kind == savedDrop.kind &&
           restoredDrop->quantity == savedDrop.quantity &&
           WorldSociety::Distance(restoredDrop->position, savedDrop.position) == 0);
    assert(loaded.stats.Damage() == expected.stats.Damage() &&
           loaded.stats.Cooldown() == expected.stats.Cooldown());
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
    Json centerLine = valid;
    for (auto& person : centerLine["society"]["people"])
    {
        person["movement"].erase("routeVersion");
    }
    Write(third, centerLine.dump());
    SaveGame::Snapshot oldCenterLine;
    assert(saves.Load(2, oldCenterLine, error));
    for (size_t i = 0; i < oldCenterLine.society.People().size(); ++i)
    {
        const auto& person = oldCenterLine.society.People()[i];
        assert(!person.movement.initialized && person.movement.stage == 0 && person.movement.stalled == 0);
        assert(person.movement.task == loaded.society.People()[i].movement.task);
        assert(WorldSociety::Distance(person.destination, loaded.society.People()[i].destination) == 0);
    }
    Json priorMovement = valid;
    for (auto& person : priorMovement["society"]["people"])
    {
        person.erase("movement");
    }
    Write(third, priorMovement.dump());
    SaveGame::Snapshot oldMovement;
    assert(saves.Load(2, oldMovement, error));
    for (size_t i = 0; i < oldMovement.society.People().size(); ++i)
    {
        const auto& person = oldMovement.society.People()[i];
        assert(!person.movement.initialized && person.movement.stalled == 0);
        assert(WorldSociety::Distance(person.destination, loaded.society.People()[i].destination) == 0);
    }
    Json priorBehavior = valid;
    priorBehavior["version"] = 2;
    priorBehavior.erase("stage");
    priorBehavior["quests"][0].erase("storyPhase");
    for (auto& person : priorBehavior["society"]["people"])
    {
        person["behavior"].erase("separating");
        person["behavior"].erase("settleTime");
    }
    Write(third, priorBehavior.dump());
    SaveGame::Snapshot priorVersionTwo;
    assert(saves.Load(2, priorVersionTwo, error));
    assert(priorVersionTwo.area == Interior::Area::Outside);
    assert(priorVersionTwo.quests.Data().story == QuestJournal::StoryPhase::Awakening);
    for (const auto& person : priorVersionTwo.society.People())
    {
        assert(person.behavior.active != NpcBehavior::Decision::Separate);
        assert(person.behavior.settleTime == 0);
    }
    Json legacy = valid;
    Json priorSpacing = valid;
    for (auto& person : priorSpacing["society"]["people"])
    {
        for (const auto key : {"crowdMove", "crowdX", "crowdY", "crowdCooldown"})
        {
            person["behavior"].erase(key);
        }
    }
    priorSpacing["society"]["people"][1]["behavior"]["separating"] = true;
    priorSpacing["society"]["people"][1]["behavior"]["settleTime"] = 2;
    Write(third, priorSpacing.dump());
    SaveGame::Snapshot oldSpacing;
    assert(saves.Load(2, oldSpacing, error));
    assert(oldSpacing.society.People()[1].behavior.settleTime == 0);
    assert(oldSpacing.society.People()[1].behavior.active != NpcBehavior::Decision::Separate);
    legacy["version"] = 1;
    legacy.erase("stage");
    legacy.erase("quests");
    legacy["player"].erase("attackSpeed");
    for (const auto key : {"materials", "materialDrops", "nextMaterial", "huntExperience"})
    {
        legacy["society"].erase(key);
    }
    for (auto& person : legacy["society"]["people"])
    {
        person.erase("monsterKind");
        person.erase("monsterCombat");
        person.erase("selfDefense");
        person.erase("behavior");
        person.erase("movement");
    }
    Write(third, legacy.dump());
    SaveGame::Snapshot oldVersionOne;
    assert(saves.Load(2, oldVersionOne, error));
    assert(oldVersionOne.area == Interior::Area::Outside);
    assert(oldVersionOne.stats.weapon == 8 && oldVersionOne.stats.attackSpeed == 0);
    assert(oldVersionOne.society.MaterialDrops().empty());
    assert(oldVersionOne.quests.Data().phase == QuestJournal::Phase::Available);
    assert(!oldVersionOne.quests.Data().rewardGranted && oldVersionOne.quests.Data().escrow == 0);
    for (const auto& person : oldVersionOne.society.People())
    {
        if (person.job == WorldSociety::Job::Machine)
        {
            assert(oldVersionOne.society.TownAt(person.position) < 0);
            assert(WorldSociety::Distance(person.destination, person.position) == 0);
            for (const auto& other : oldVersionOne.society.People())
            {
                if (other.job == person.job && other.id != person.id)
                {
                    assert(WorldSociety::Distance(other.position, person.position) >= 136);
                }
            }
        }
        assert(person.selfDefense == 0);
        assert(person.behavior.remaining == -1 && person.behavior.cycle == 0);
    }
    Json broken = valid;
    broken["society"]["people"][1]["movement"]["routeVersion"] = 3;
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["movement"]["stage"] = 5;
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["movement"]["stalled"] = 3;
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["movement"]["task"] = 1;
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["behavior"]["settleTime"] = 6;
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["behavior"]["crowdX"] = 2;
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["behavior"]["crowdCooldown"] = 4;
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["behavior"]["separating"] = "invalid";
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["behavior"]["remaining"] = -2;
    Reject(saves, third, broken);
    broken = valid;
    broken["society"]["people"][1]["behavior"]["cycle"] = -1;
    Reject(saves, third, broken);
    broken = valid;
    broken["quests"][0]["rewardGranted"] = true;
    Reject(saves, third, broken);
    broken = valid;
    broken["quests"][0]["escrow"] = 20;
    Reject(saves, third, broken);
    broken = valid;
    broken["quests"][0]["client"] = 0;
    Reject(saves, third, broken);
    broken = valid;
    broken["quests"][0]["phase"] = 999;
    Reject(saves, third, broken);
    broken = valid;
    broken["quests"][0]["storyPhase"] = 999;
    Reject(saves, third, broken);
    broken = valid;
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
    CheckQuest(saves, first, third);
    CheckWorkshop(saves, first, third);
    std::cout
        << "Save snapshot, quest progression, continuation, compatibility and corruption checks passed\n";
}
