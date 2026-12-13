#include "stdafx.h"
#include "SaveGame.h"
#include "RuntimeFiles.h"
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <utility>
#pragma warning(push, 0)
#include "Dependencies/nlohmann/json.hpp"
#pragma warning(pop)

namespace
{
    using Json = nlohmann::json;
    using Society = WorldSociety;
    constexpr DWORD MaxSaveBytes = 16 * 1024 * 1024;

    void Require(bool condition)
    {
        if (!condition)
        {
            throw std::runtime_error("Invalid or incompatible save data");
        }
    }

    std::wstring Wide(const Json& value)
    {
        const auto bytes = value.get<std::string>();
        Require(bytes.size() <= 4096);
        if (bytes.empty())
        {
            return {};
        }
        const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(),
                                              static_cast<int>(bytes.size()), nullptr, 0);
        Require(count > 0);
        std::wstring text(count, 0);
        Require(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(),
                                    static_cast<int>(bytes.size()), &text[0], count) == count);
        return text;
    }

    template <typename T> void Scalar(const Json& value, T& target)
    {
        if (std::is_same<T, bool>::value)
        {
            Require(value.is_boolean());
        }
        else
        {
            Require(std::is_integral<T>::value ? value.is_number_integer() : value.is_number());
            const long double number = value.get<long double>();
            Require(std::isfinite(number) && number >= (std::numeric_limits<T>::lowest)() &&
                    number <= (std::numeric_limits<T>::max)());
        }
        target = value.get<T>();
    }

    template <typename T, typename Visit> void PersonFields(T& p, Visit visit)
    {
#define FIELD(name) visit(#name, p.name)
        FIELD(id);
        FIELD(incarnation);
        FIELD(home);
        FIELD(market);
        FIELD(gold);
        FIELD(cargo);
        FIELD(insight);
        FIELD(kills);
        FIELD(weapon);
        FIELD(health);
        FIELD(maxHealth);
        FIELD(greed);
        FIELD(violence);
        FIELD(wisdom);
        FIELD(cooldown);
        FIELD(actionTime);
        FIELD(deadTime);
        FIELD(shotTime);
        FIELD(hostile);
        FIELD(alive);
        FIELD(house);
        FIELD(migrationTarget);
        FIELD(reservedHouse);
        FIELD(postalRoute);
        FIELD(postalLeg);
        FIELD(migrationCooldown);
        FIELD(homeTimer);
        FIELD(mailId);
#undef FIELD
    }

    Json Position(const Society::Position& p)
    {
        return Json::array({p.x, p.y});
    }

    Society::Position ReadPosition(const Json& j)
    {
        Require(j.is_array() && j.size() == 2);
        Society::Position p;
        Scalar(j[0], p.x);
        Scalar(j[1], p.y);
        Require(std::abs(p.x) < 1e9 && std::abs(p.y) < 1e9);
        return p;
    }

    Json News(const std::vector<Society::News>& reports)
    {
        Json rows = Json::array();
        for (const auto& n : reports)
        {
            rows.push_back({{"town", n.town},
                            {"residents", n.residents},
                            {"gold", n.gold},
                            {"stock", n.stock},
                            {"price", n.price},
                            {"safety", n.safety},
                            {"learning", n.learning},
                            {"observedAt", n.observedAt}});
        }
        return rows;
    }

    std::vector<Society::News> ReadNews(const Json& rows)
    {
        Require(rows.is_array() && rows.size() <= 7);
        std::vector<Society::News> reports;
        std::set<int> seen;
        for (const auto& j : rows)
        {
            Society::News n;
#define FIELD(name) Scalar(j.at(#name), n.name)
            FIELD(town);
            FIELD(residents);
            FIELD(gold);
            FIELD(stock);
            FIELD(price);
            FIELD(safety);
            FIELD(learning);
            FIELD(observedAt);
#undef FIELD
            Require(n.town >= 0 && n.town < 7 && seen.insert(n.town).second && n.residents >= 0 &&
                    n.gold >= 0 && n.stock >= 0 && n.price > 0 && n.observedAt >= 0 && n.safety >= 0 &&
                    n.safety <= 1 && n.learning >= 0);
            reports.push_back(n);
        }
        return reports;
    }

    std::string ReadFile(const std::wstring& path)
    {
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                                        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            throw std::runtime_error("Cannot open save file");
        }
        LARGE_INTEGER size = {};
        if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || size.QuadPart > MaxSaveBytes)
        {
            CloseHandle(file);
            throw std::runtime_error("Invalid save file size");
        }
        std::string bytes(static_cast<size_t>(size.QuadPart), 0);
        DWORD read = 0;
        const bool ok =
            ::ReadFile(file, &bytes[0], static_cast<DWORD>(bytes.size()), &read, nullptr) != FALSE;
        CloseHandle(file);
        Require(ok && read == bytes.size());
        return bytes;
    }

    void CommitFile(const std::wstring& path, const std::string& bytes)
    {
        Require(!bytes.empty() && bytes.size() <= MaxSaveBytes);
        const std::wstring temporary = path + L".tmp";
        const HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
        {
            throw std::runtime_error("Cannot create temporary save file");
        }
        DWORD written = 0;
        const bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) &&
                        written == bytes.size() && FlushFileBuffers(file);
        CloseHandle(file);
        if (!ok ||
            !MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            DeleteFileW(temporary.c_str());
            throw std::runtime_error("Cannot commit save file");
        }
    }
} // namespace

SaveGame::~SaveGame()
{
    Wait();
}

void SaveGame::Initialize()
{
    directory = RuntimeFiles::Directory(L"Saves");
    for (int i = 0; i < SlotCount; ++i)
    {
        slots[i] = {};
        slots[i].exists =
            !directory.empty() && GetFileAttributesW(Path(i).c_str()) != INVALID_FILE_ATTRIBUTES;
        if (slots[i].exists)
        {
            Snapshot snapshot;
            std::wstring error;
            if (Load(i, snapshot, error))
            {
                slots[i] = {true,
                            true,
                            snapshot.town,
                            snapshot.savedAt,
                            snapshot.timestamp,
                            snapshot.quests.EndingComplete()};
            }
        }
    }
}

const std::array<SaveGame::Slot, SaveGame::SlotCount>& SaveGame::Slots() const
{
    return slots;
}

int SaveGame::LatestSlot() const
{
    int newest = -1;
    for (int i = 0; i < SlotCount; ++i)
    {
        if (slots[i].valid && (newest < 0 || slots[i].timestamp > slots[newest].timestamp))
        {
            newest = i;
        }
    }
    return newest;
}

std::wstring SaveGame::Path(int slot) const
{
    Require(slot >= 0 && slot < SlotCount && !directory.empty());
    return directory + L"slot" + std::to_wstring(slot + 1) + L".json";
}

std::string SaveGame::Encode(const Snapshot& snapshot)
{
    const auto& s = snapshot.society;
    Json people = Json::array(), towns = Json::array(), houses = Json::array(), letters = Json::array();
    for (const auto& p : s.people)
    {
        Json j;
        PersonFields(p,
                     [&](const char* key, const auto& value)
                     {
                         j[key] = value;
                     });
        j["name"] = RuntimeFiles::Utf8(p.name);
        j["job"] = static_cast<int>(p.job);
        if (p.job == Society::Job::Machine)
        {
            j["monsterKind"] = static_cast<int>(p.monsterKind);
            const auto& combat = p.monsterCombat;
            j["monsterCombat"] = {{"target", combat.target},
                                  {"incarnation", combat.incarnation},
                                  {"windup", combat.windup},
                                  {"aim", Position(combat.aim)}};
        }
        j["activity"] = static_cast<int>(p.activity);
        j["position"] = Position(p.position);
        j["previousPosition"] = Position(p.previousPosition);
        j["destination"] = Position(p.destination);
        j["shotEnd"] = Position(p.shotEnd);
        j["news"] = News(p.news);
        j["selfDefense"] = p.selfDefense;
        j["behavior"] = {{"waiting", p.behavior.waiting},
                         {"remaining", p.behavior.remaining},
                         {"cycle", p.behavior.cycle},
                         {"settleTime", p.behavior.settleTime},
                         {"crowdMove", p.behavior.crowdMoving},
                         {"crowdX", p.behavior.crowdX},
                         {"crowdY", p.behavior.crowdY},
                         {"crowdCooldown", p.behavior.crowdCooldown},
                         {"separating", p.behavior.active == NpcBehavior::Decision::Separate}};
        j["movement"] = {{"routeVersion", static_cast<int>(Society::MovementRouteVersion)},
                         {"initialized", p.movement.initialized},
                         {"horizontalFirst", p.movement.horizontalFirst},
                         {"task", p.movement.task},
                         {"origin", Position(p.movement.origin)},
                         {"target", Position(p.movement.target)},
                         {"progress", Position(p.movement.progress)},
                         {"stage", p.movement.stage},
                         {"stalled", p.movement.stalled},
                         {"recoveries", p.movement.recoveries}};
        people.push_back(std::move(j));
    }
    for (const auto& t : s.towns)
    {
        towns.push_back({{"name", RuntimeFiles::Utf8(t.name)},
                         {"position", Position(t.position)},
                         {"gold", t.gold},
                         {"stock", t.stock},
                         {"price", t.price},
                         {"safety", t.safety},
                         {"learning", t.learning},
                         {"news", News(t.news)}});
    }
    for (const auto& h : s.houses)
    {
        houses.push_back({{"id", h.id},
                          {"town", h.town},
                          {"position", Position(h.position)},
                          {"entrance", Position(h.entrance)},
                          {"owner", h.owner},
                          {"reservedBy", h.reservedBy}});
    }
    for (const auto& l : s.letters)
    {
        letters.push_back({{"id", l.id},
                           {"courier", l.courier},
                           {"origin", l.origin},
                           {"destination", l.destination},
                           {"sentAt", l.sentAt},
                           {"deliveredAt", l.deliveredAt},
                           {"reports", News(l.reports)}});
    }
    Json events = Json::array();
    for (const auto& text : s.events)
    {
        events.push_back(RuntimeFiles::Utf8(text));
    }
    std::ostringstream random;
    random << s.random;
    const auto& p = snapshot.stats;
    Json drops = Json::array();
    for (const auto& drop : s.materialDrops)
    {
        drops.push_back({{"id", drop.id},
                         {"position", Position(drop.position)},
                         {"kind", static_cast<int>(drop.kind)},
                         {"quantity", drop.quantity}});
    }
    Json data = {{"format", "BaseProjectSE.Save"},
                 {"version", 3},
                 {"town", RuntimeFiles::Utf8(snapshot.town)},
                 {"savedAt", RuntimeFiles::Utf8(snapshot.savedAt)},
                 {"timestamp", snapshot.timestamp},
                 {"seed", snapshot.seed},
                 {"zoom", snapshot.zoom},
                 {"visualTime", snapshot.visualTime},
                 {"attackCooldown", snapshot.attackCooldown},
                 {"player",
                  {{"level", p.level},
                   {"experience", p.experience},
                   {"weapon", p.weapon},
                   {"attackSpeed", p.attackSpeed},
                   {"health", p.health},
                   {"invulnerability", p.invulnerability},
                   {"magnetTimer", p.magnetTimer}}},
                 {"society",
                  {{"people", people},
                   {"towns", towns},
                   {"houses", houses},
                   {"letters", letters},
                   {"events", events},
                   {"materials", s.materials},
                   {"materialDrops", std::move(drops)},
                   {"nextMaterial", s.nextMaterial},
                   {"huntExperience", s.huntExperience},
                   {"random", random.str()},
                   {"nextId", s.nextId},
                   {"selected", s.selected},
                   {"nextLetter", s.nextLetter},
                   {"accumulator", s.accumulator},
                   {"economyTimer", s.economyTimer},
                   {"time", s.time},
                   {"trades", s.trades},
                   {"respawns", s.respawns},
                   {"deliveredLetters", s.deliveredLetters},
                   {"migrations", s.migrations},
                   {"pk", s.pk}}}};
    const auto& quest = snapshot.quests.Data();
    data["quests"] = Json::array({{{"id", QuestJournal::Id()},
                                   {"phase", static_cast<int>(quest.phase)},
                                   {"client", quest.client},
                                   {"house", quest.house},
                                   {"escrow", quest.escrow},
                                   {"rewardGranted", quest.rewardGranted},
                                   {"storyPhase", static_cast<int>(quest.story)}}});
    if (quest.combatLesson)
    {
        data["quests"][0]["combatLesson"] = true;
    }
    if (snapshot.quests.Orienting())
    {
        data["quests"][0]["orientationSeconds"] = quest.orientation;
    }
    if (quest.story == QuestJournal::StoryPhase::MayorConfronted)
    {
        data["quests"][0]["mayorHealth"] = quest.mayorHealth;
    }
    if (snapshot.quests.EndingComplete())
    {
        Require(snapshot.cityCycleMinutes >= 0 && snapshot.cityCycleMinutes < 1440);
        data["cityCycleMinutes"] = snapshot.cityCycleMinutes;
        data["homecomingSeen"] = snapshot.homecomingSeen;
        data["society"]["arrivalTime"] = s.arrivalTime;
    }
    Require(ValidStage(snapshot));
    const auto room = Interior::Find(snapshot.area);
    data["stage"] = {{"id", room ? room->id : "open_world"}};
    if (room)
    {
        data["stage"]["position"] = Position(snapshot.interiorPosition);
        data["stage"]["returnPosition"] = Position(s.Player().position);
    }
    return data.dump();
}

SaveGame::Snapshot SaveGame::Decode(const std::string& bytes)
{
    // Limit both input bytes and nesting before constructing the full JSON tree.
    Json j = Json::parse(bytes,
                         [](int depth, Json::parse_event_t, Json&)
                         {
                             Require(depth < 32);
                             return true;
                         });
    int version = 0;
    Scalar(j.at("version"), version);
    Require(j.at("format") == "BaseProjectSE.Save" && version >= 1 && version <= 3);
    Snapshot snapshot;
    snapshot.town = Wide(j.at("town"));
    snapshot.savedAt = Wide(j.at("savedAt"));
#define FIELD(name) Scalar(j.at(#name), snapshot.name)
    FIELD(timestamp);
    FIELD(seed);
    FIELD(zoom);
    FIELD(visualTime);
    FIELD(attackCooldown);
#undef FIELD
    Require(snapshot.timestamp > 0 && snapshot.zoom >= .65f && snapshot.zoom <= 1.8f &&
            snapshot.visualTime >= 0 && snapshot.attackCooldown >= 0 && !snapshot.town.empty() &&
            snapshot.town.size() <= 80 && snapshot.savedAt.size() == 16);
    const auto& player = j.at("player");
    auto& stats = snapshot.stats;
#define FIELD(name) Scalar(player.at(#name), stats.name)
    FIELD(level);
    FIELD(experience);
    FIELD(weapon);
    if (player.contains("attackSpeed"))
    {
        FIELD(attackSpeed);
    }
    FIELD(health);
    FIELD(invulnerability);
    FIELD(magnetTimer);
#undef FIELD
    Require(stats.level >= 1 && stats.level <= 20 && stats.experience >= 0 && stats.weapon >= 0 &&
            stats.weapon <= 8 && stats.attackSpeed >= 0 && stats.attackSpeed <= 3 && stats.health >= 0 &&
            stats.health <= stats.MaxHealth() && stats.invulnerability >= 0 && stats.magnetTimer >= 0);
    auto& s = snapshot.society;
    const auto& state = j.at("society");
    if (state.contains("materials"))
    {
        const auto& counts = state.at("materials");
        Require(counts.is_array() && counts.size() == s.materials.size());
        for (size_t index = 0; index < s.materials.size(); ++index)
        {
            Scalar(counts[index], s.materials[index]);
            Require(s.materials[index] >= 0);
        }
        const auto& drops = state.at("materialDrops");
        Require(drops.is_array() && drops.size() <= Society::MaxMaterialDrops);
        std::uint64_t previous = 0;
        for (const auto& row : drops)
        {
            Society::MaterialDrop drop{};
            int kind = 0;
            Scalar(row.at("id"), drop.id);
            Scalar(row.at("kind"), kind);
            Require(drop.id > previous && kind >= 0 &&
                    kind <= static_cast<int>(Society::MonsterKind::Armored));
            previous = drop.id;
            drop.kind = static_cast<Society::MonsterKind>(kind);
            drop.position = ReadPosition(row.at("position"));
            if (row.contains("quantity"))
            {
                Scalar(row.at("quantity"), drop.quantity);
                Require(drop.quantity == 1 || drop.quantity == 2);
            }
            s.materialDrops.push_back(drop);
        }
        Scalar(state.at("nextMaterial"), s.nextMaterial);
        Scalar(state.at("huntExperience"), s.huntExperience);
        Require(s.nextMaterial > previous && s.nextMaterial < (std::numeric_limits<std::uint64_t>::max)() &&
                s.huntExperience >= 0 && s.huntExperience <= 2400);
    }
    const auto population = state.at("people").size();
    Require(state.at("people").is_array() && population >= Society::StartingPopulation &&
            population <= Society::StartingPopulation + Society::FirstArrivalCount &&
            state.at("towns").is_array() && state.at("towns").size() == 7 && state.at("houses").is_array() &&
            state.at("houses").size() == 280 && state.at("letters").is_array() &&
            state.at("letters").size() <= 512 && state.at("events").is_array() &&
            state.at("events").size() <= 4);
    std::set<std::uint64_t> ids;
    int players = 0, monsters = 0;
    std::vector<size_t> legacyMonsters;
    for (const auto& row : state.at("people"))
    {
        Society::Person p;
        PersonFields(p,
                     [&](const char* key, auto& value)
                     {
                         Scalar(row.at(key), value);
                     });
        int job = 0, activity = 0;
        Scalar(row.at("job"), job);
        Scalar(row.at("activity"), activity);
        Require(job >= 0 && job <= 6 && activity >= 0 && activity <= 10);
        p.job = static_cast<Society::Job>(job);
        if (p.job == Society::Job::Machine)
        {
            if (row.contains("monsterKind"))
            {
                int kind = 0;
                Scalar(row.at("monsterKind"), kind);
                Require(kind >= 0 && kind <= static_cast<int>(Society::MonsterKind::Armored));
                p.monsterKind = static_cast<Society::MonsterKind>(kind);
            }
            else
            {
                legacyMonsters.push_back(s.people.size());
            }
            if (row.contains("monsterCombat"))
            {
                const auto& saved = row.at("monsterCombat");
                auto& combat = p.monsterCombat;
                Scalar(saved.at("target"), combat.target);
                Scalar(saved.at("incarnation"), combat.incarnation);
                Scalar(saved.at("windup"), combat.windup);
                combat.aim = ReadPosition(saved.at("aim"));
                Require(combat.windup >= 0 && combat.windup <= Society::MonsterWindup &&
                        (combat.target != 0 || combat.windup == 0));
            }
        }
        p.activity = static_cast<Society::Activity>(activity);
        p.name = Wide(row.at("name"));
        p.position = ReadPosition(row.at("position"));
        p.previousPosition = ReadPosition(row.at("previousPosition"));
        p.destination = ReadPosition(row.at("destination"));
        p.shotEnd = ReadPosition(row.at("shotEnd"));
        p.news = ReadNews(row.at("news"));
        // Optional addition to version 1: older saves have no self-defense window.
        if (row.contains("selfDefense"))
        {
            Scalar(row.at("selfDefense"), p.selfDefense);
        }
        Require(p.selfDefense >= 0 && p.selfDefense <= 20);
        // Optional blackboard extension: both older versions start a fresh wander/idle cycle.
        if (row.contains("behavior"))
        {
            const auto& behavior = row.at("behavior");
            Scalar(behavior.at("waiting"), p.behavior.waiting);
            Scalar(behavior.at("remaining"), p.behavior.remaining);
            Scalar(behavior.at("cycle"), p.behavior.cycle);
            Require(p.behavior.remaining == -1 || (p.behavior.remaining >= 0 && p.behavior.remaining <= 7));
            p.behavior.active =
                p.behavior.waiting ? NpcBehavior::Decision::Idle : NpcBehavior::Decision::Wander;
            if (behavior.contains("separating"))
            {
                bool separating = false;
                Scalar(behavior.at("separating"), separating);
                if (separating)
                {
                    p.behavior.active = NpcBehavior::Decision::Separate;
                    p.behavior.settleTime = 2; // Older separation saves become a bounded pre-stop adjustment.
                }
            }
            if (behavior.contains("settleTime"))
            {
                Scalar(behavior.at("settleTime"), p.behavior.settleTime);
                Require(p.behavior.settleTime >= 0 && p.behavior.settleTime <= 5);
            }
            if (behavior.contains("crowdMove"))
            {
                Scalar(behavior.at("crowdMove"), p.behavior.crowdMoving);
                Scalar(behavior.at("crowdX"), p.behavior.crowdX);
                Scalar(behavior.at("crowdY"), p.behavior.crowdY);
                Scalar(behavior.at("crowdCooldown"), p.behavior.crowdCooldown);
                Require(p.behavior.crowdCooldown >= 0 && p.behavior.crowdCooldown <= 3 &&
                        std::abs(p.behavior.crowdX) <= 1.001f && std::abs(p.behavior.crowdY) <= 1.001f);
                if (p.behavior.settleTime > 0 && p.behavior.crowdMoving)
                {
                    Require(std::abs(std::hypot(p.behavior.crowdX, p.behavior.crowdY) - 1) < .001f);
                }
            }
            else
            {
                // Old spacing state has no held direction: restart normal behavior, never pin old clusters.
                p.behavior.settleTime = 0;
                p.behavior.active =
                    p.behavior.waiting ? NpcBehavior::Decision::Idle : NpcBehavior::Decision::Wander;
            }
        }
        if (row.contains("movement"))
        {
            const auto& movement = row.at("movement");
            Scalar(movement.at("initialized"), p.movement.initialized);
            Scalar(movement.at("horizontalFirst"), p.movement.horizontalFirst);
            Scalar(movement.at("task"), p.movement.task);
            p.movement.origin = ReadPosition(movement.at("origin"));
            p.movement.target = ReadPosition(movement.at("target"));
            p.movement.progress = ReadPosition(movement.at("progress"));
            Scalar(movement.at("stage"), p.movement.stage);
            Scalar(movement.at("stalled"), p.movement.stalled);
            Scalar(movement.at("recoveries"), p.movement.recoveries);
            Require(p.movement.stage >= 0 && p.movement.stage <= 4 && p.movement.stalled >= 0 &&
                    p.movement.stalled < 3);
            int routeVersion = 1;
            if (movement.contains("routeVersion"))
            {
                Scalar(movement.at("routeVersion"), routeVersion);
                Require(routeVersion >= 1 && routeVersion <= Society::MovementRouteVersion);
            }
            if (routeVersion < Society::MovementRouteVersion)
            {
                // Old center-line segments cannot be resumed as newly offset walking lanes.
                p.movement.initialized = false;
                p.movement.stage = 0;
                p.movement.stalled = 0;
            }
        }
        else
        {
            // Older saves retain their work destination and build a route on the first movement tick.
            p.movement.task = p.activity == Society::Activity::Trade ||
                              p.activity == Society::Activity::Hunt || p.activity == Society::Activity::Raid;
        }
        Require(p.id > 0 && ids.insert(p.id).second && !p.name.empty() && p.name.size() <= 80 &&
                p.home >= 0 && p.home < 7 && p.market >= 0 && p.market < 7 && p.gold >= 0 && p.cargo >= 0 &&
                p.insight >= 0 && p.kills >= 0 && p.weapon >= 0 && p.weapon <= 8 && p.maxHealth > 0 &&
                p.health >= 0 && p.health <= p.maxHealth && p.greed >= 0 && p.greed <= 1 && p.violence >= 0 &&
                p.violence <= 1 && p.wisdom >= 0 && p.wisdom <= 1 && p.house >= -1 && p.house < 280 &&
                p.reservedHouse >= -1 && p.reservedHouse < 280 && p.migrationTarget >= -1 &&
                p.migrationTarget < 7 && p.postalRoute >= 0 && p.postalLeg >= 0 && p.postalLeg <= 2);
        players += p.job == Society::Job::Player;
        monsters += p.job == Society::Job::Machine;
        s.people.push_back(std::move(p));
    }
    Require(players == 1 && monsters == 70 && s.people.front().job == Society::Job::Player);
    // Town geometry is part of this schema. Reject changes that would invalidate house/chunk mapping.
    Society baseline;
    baseline.Reset(0);
    for (const auto& row : state.at("towns"))
    {
        Society::Town t;
        t.name = Wide(row.at("name"));
        t.position = ReadPosition(row.at("position"));
#define FIELD(name) Scalar(row.at(#name), t.name)
        FIELD(gold);
        FIELD(stock);
        FIELD(price);
        FIELD(safety);
        FIELD(learning);
#undef FIELD
        t.news = ReadNews(row.at("news"));
        const auto& expected = baseline.towns[s.towns.size()];
        Require(t.position.x == expected.position.x && t.position.y == expected.position.y &&
                t.name == expected.name && t.gold >= 0 && t.stock >= 0 && t.price > 0 && t.safety >= 0 &&
                t.safety <= 1 && t.learning >= 0);
        s.towns.push_back(std::move(t));
    }
    for (const auto& row : state.at("houses"))
    {
        Society::House h;
#define FIELD(name) Scalar(row.at(#name), h.name)
        FIELD(id);
        FIELD(town);
        FIELD(owner);
        FIELD(reservedBy);
#undef FIELD
        h.position = ReadPosition(row.at("position"));
        h.entrance = ReadPosition(row.at("entrance"));
        const auto& expected = baseline.houses[s.houses.size()];
        Require(h.id == expected.id && h.town == expected.town && h.position.x == expected.position.x &&
                h.position.y == expected.position.y && h.entrance.x == expected.entrance.x &&
                h.entrance.y == expected.entrance.y && (h.owner == 0 || ids.count(h.owner)) &&
                (h.reservedBy == 0 || ids.count(h.reservedBy)));
        s.houses.push_back(h);
    }
    std::set<std::uint64_t> letterIds;
    for (const auto& row : state.at("letters"))
    {
        Society::Letter l;
#define FIELD(name) Scalar(row.at(#name), l.name)
        FIELD(id);
        FIELD(courier);
        FIELD(origin);
        FIELD(destination);
        FIELD(sentAt);
        FIELD(deliveredAt);
#undef FIELD
        l.reports = ReadNews(row.at("reports"));
        Require(l.id > 0 && letterIds.insert(l.id).second && ids.count(l.courier) && l.origin >= 0 &&
                l.origin < 7 && l.destination >= 0 && l.destination < 7 && l.sentAt >= 0 &&
                l.deliveredAt >= -1);
        s.letters.push_back(std::move(l));
    }
    for (const auto& row : state.at("events"))
    {
        s.events.push_back(Wide(row));
    }
#define FIELD(name) Scalar(state.at(#name), s.name)
    FIELD(nextId);
    FIELD(selected);
    FIELD(nextLetter);
    FIELD(accumulator);
    FIELD(economyTimer);
    FIELD(time);
    FIELD(trades);
    FIELD(respawns);
    FIELD(deliveredLetters);
    FIELD(migrations);
    FIELD(pk);
#undef FIELD
    Require(s.nextId > *ids.rbegin() && s.nextLetter > 0 &&
            (letterIds.empty() || s.nextLetter > *letterIds.rbegin()) &&
            (s.selected == 0 || ids.count(s.selected)) && s.accumulator >= 0 && s.accumulator < .1001f &&
            s.economyTimer >= 0 && s.economyTimer < 10.01f && s.time >= 0 && s.trades >= 0 &&
            s.respawns >= 0 && s.deliveredLetters >= 0 && s.migrations >= 0);
    for (const auto& p : s.people)
    {
        Require(p.mailId == 0 || letterIds.count(p.mailId));
        Require(p.monsterCombat.target == 0 ||
                (p.monsterCombat.target != p.id && ids.count(p.monsterCombat.target)));
        Require((p.migrationTarget < 0) == (p.reservedHouse < 0));
        if (p.activity == Society::Activity::Migrate)
        {
            Require(p.migrationTarget >= 0 && p.job != Society::Job::Player &&
                    p.job != Society::Job::Machine);
        }
        if (p.job != Society::Job::Player && p.job != Society::Job::Machine)
        {
            const bool departed = !p.alive && p.house == -1 && p.health == 0 &&
                                  p.activity == Society::Activity::Dead && p.reservedHouse == -1;
            Require(departed ||
                    (p.house >= 0 && s.houses[p.house].owner == p.id && s.houses[p.house].town == p.home));
        }
        if (p.reservedHouse >= 0)
        {
            Require(s.houses[p.reservedHouse].reservedBy == p.id &&
                    s.houses[p.reservedHouse].town == p.migrationTarget);
        }
    }
    for (const auto& h : s.houses)
    {
        if (h.owner != 0)
        {
            const auto owner = std::find_if(s.people.begin(), s.people.end(),
                                            [&](const Society::Person& p)
                                            {
                                                return p.id == h.owner;
                                            });
            Require(owner != s.people.end() && owner->house == h.id);
        }
        if (h.reservedBy != 0)
        {
            const auto resident = std::find_if(s.people.begin(), s.people.end(),
                                               [&](const Society::Person& p)
                                               {
                                                   return p.id == h.reservedBy;
                                               });
            Require(h.owner == 0 && resident != s.people.end() && resident->reservedHouse == h.id);
        }
    }
    Require(std::abs(s.Player().health - stats.health) < .01f && s.Player().weapon == stats.weapon);
    const auto random = state.at("random").get<std::string>();
    Require(random.size() < 20000);
    std::istringstream input(random);
    input >> s.random;
    Require(!input.fail());
    for (const auto index : legacyMonsters)
    {
        s.PlaceMonster(s.people[index]);
    }
    if (version == 1)
    {
        snapshot.quests.Reset(s); // Older files have no quest history; never infer acceptance or rewards.
    }
    else
    {
        const auto& quests = j.at("quests");
        Require(quests.is_array() && quests.size() == 1 && quests[0].at("id") == QuestJournal::Id());
        const auto& row = quests[0];
        QuestJournal::State saved;
        int phase = 0;
        Scalar(row.at("phase"), phase);
        saved.phase = static_cast<QuestJournal::Phase>(phase);
        Scalar(row.at("client"), saved.client);
        Scalar(row.at("house"), saved.house);
        Scalar(row.at("escrow"), saved.escrow);
        Scalar(row.at("rewardGranted"), saved.rewardGranted);
        if (row.contains("storyPhase"))
        {
            int storyPhase = 0;
            Scalar(row.at("storyPhase"), storyPhase);
            saved.story = static_cast<QuestJournal::StoryPhase>(storyPhase);
        }
        if (row.contains("combatLesson"))
        {
            Scalar(row.at("combatLesson"), saved.combatLesson);
        }
        if (row.contains("orientationSeconds"))
        {
            Scalar(row.at("orientationSeconds"), saved.orientation);
        }
        if (row.contains("mayorHealth"))
        {
            Scalar(row.at("mayorHealth"), saved.mayorHealth);
        }
        else if (saved.story == QuestJournal::StoryPhase::MayorConfronted)
        {
            saved.mayorHealth = QuestJournal::MayorMaxHealth;
        }
        Require(snapshot.quests.Restore(saved, s));
    }
    if (j.contains("cityCycleMinutes"))
    {
        Scalar(j.at("cityCycleMinutes"), snapshot.cityCycleMinutes);
        Require(snapshot.quests.EndingComplete() && snapshot.cityCycleMinutes >= 0 &&
                snapshot.cityCycleMinutes < 1440);
    }
    if (j.contains("homecomingSeen"))
    {
        Scalar(j.at("homecomingSeen"), snapshot.homecomingSeen);
        Require(snapshot.quests.EndingComplete());
    }
    if (state.contains("arrivalTime"))
    {
        Scalar(state.at("arrivalTime"), s.arrivalTime);
        Require(snapshot.quests.EndingComplete() && s.arrivalTime >= 0 && s.arrivalTime <= 75);
    }
    Require(snapshot.quests.EndingComplete() || population == Society::StartingPopulation);
    if (!snapshot.quests.EndingComplete())
    {
        for (const auto& person : s.people)
        {
            Require(person.job == Society::Job::Machine || person.job == Society::Job::Player ||
                    person.house >= 0);
        }
    }
    s.SetProjectEnded(snapshot.quests.EndingComplete());
    if (version == 3)
    {
        const auto& stage = j.at("stage");
        const auto id = stage.at("id").get<std::string>();
        if (id != "open_world")
        {
            for (const auto candidate : Interior::Rooms)
            {
                if (id == Interior::Find(candidate)->id)
                {
                    snapshot.area = candidate;
                    break;
                }
            }
            const auto room = Interior::Find(snapshot.area);
            Require(room != nullptr);
            snapshot.interiorPosition = ReadPosition(stage.at("position"));
            Require(room->ValidReturn(ReadPosition(stage.at("returnPosition"))) && ValidStage(snapshot));
        }
    }
    return snapshot;
}

bool SaveGame::ValidStage(const Snapshot& snapshot)
{
    if (snapshot.area == Interior::Area::Outside)
    {
        return true;
    }
    const auto room = Interior::Find(snapshot.area);
    const auto& player = snapshot.society.Player();
    if (!room || !room->Walkable(snapshot.interiorPosition) || !room->ValidReturn(player.position) ||
        !player.alive || snapshot.stats.IsDown())
    {
        return false;
    }
    using Story = QuestJournal::StoryPhase;
    const auto story = snapshot.quests.Data().story;
    if (snapshot.area == Interior::Area::Hospital)
    {
        return snapshot.quests.EndingComplete();
    }
    if (snapshot.area == Interior::Area::Facility)
    {
        return story >= Story::FacilityEntered;
    }
    if (snapshot.area == Interior::Area::Passage)
    {
        const auto& gate = Interior::PassageGate;
        return story >= Story::PassageSearch &&
               (snapshot.quests.PassageOpen() ||
                (snapshot.interiorPosition.y >= gate.y + gate.depth &&
                 !gate.Blocks(snapshot.interiorPosition, Interior::PlayerRadius)));
    }
    return snapshot.area != Interior::Area::Inspection || story >= Story::InspectionSearch;
}

bool SaveGame::Load(int slot, Snapshot& snapshot, std::wstring& error) const
{
    try
    {
        snapshot = Decode(ReadFile(Path(slot)));
        return true;
    }
    catch (const std::exception&)
    {
        error = L"불러오기 실패. 파일·버전을 확인해 주세요.";
        return false;
    }
}

bool SaveGame::Request(int slot, Snapshot snapshot)
{
    if (Busy() || slot < 0 || slot >= SlotCount || directory.empty())
    {
        return false;
    }
    Wait();
    busy = true;
    try
    {
        worker = std::thread(&SaveGame::Write, this, slot, std::move(snapshot));
    }
    catch (const std::exception&)
    {
        busy = false;
        return false;
    }
    return true;
}

void SaveGame::Write(int slot, Snapshot snapshot)
{
    Result result;
    result.slot = slot;
    try
    {
        const auto bytes = Encode(snapshot);
        // Validate our own format before replacing an existing save.
        Decode(bytes);
        CommitFile(Path(slot), bytes);
        result.success = true;
        result.info = {true,
                       true,
                       snapshot.town,
                       snapshot.savedAt,
                       snapshot.timestamp,
                       snapshot.quests.EndingComplete()};
        result.message = L"슬롯 " + std::to_wstring(slot + 1) + L" 저장 완료";
    }
    catch (const std::exception&)
    {
        result.message = L"저장 실패. 권한·여유 공간을 확인해 주세요.";
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        completed = std::move(result);
        ready = true;
    }
    busy = false;
}

bool SaveGame::Poll(Result& result)
{
    if (Busy())
    {
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!ready)
        {
            return false;
        }
        result = std::move(completed);
        ready = false;
    }
    Wait();
    if (result.success)
    {
        slots[result.slot] = result.info;
    }
    return true;
}

bool SaveGame::Busy() const
{
    return busy.load();
}

void SaveGame::Wait()
{
    if (worker.joinable())
    {
        worker.join();
    }
}
