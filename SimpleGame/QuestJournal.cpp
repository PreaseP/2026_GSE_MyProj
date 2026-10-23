#include "stdafx.h"
#include "QuestJournal.h"
#include "PlayerStats.h"
#include <limits>

void QuestJournal::Reset(const WorldSociety& society)
{
    state = {};
    message.clear();
    const WorldSociety::Person* fallback = nullptr;
    for (const auto& person : society.People())
    {
        if (person.job != WorldSociety::Job::Hunter || person.house < 0)
        {
            continue;
        }
        if (!fallback)
        {
            fallback = &person;
        }
        if (person.home == 0)
        {
            state = {Phase::Available, person.id, person.house, 0, false};
            break;
        }
    }
    if (state.phase == Phase::Unavailable && fallback)
    {
        state = {Phase::Available, fallback->id, fallback->house, 0, false};
    }
}

bool QuestJournal::Restore(State saved, const WorldSociety& society)
{
    const int phase = static_cast<int>(saved.phase);
    if (phase < 0 || phase > static_cast<int>(Phase::Completed))
    {
        return false;
    }
    if (saved.phase == Phase::Unavailable)
    {
        if (saved.client != 0 || saved.house != -1 || saved.escrow != 0 || saved.rewardGranted)
        {
            return false;
        }
    }
    else
    {
        const auto person = society.FindPerson(saved.client);
        if (!person || person->job == WorldSociety::Job::Player ||
            person->job == WorldSociety::Job::Machine || saved.house < 0 ||
            saved.house >= static_cast<int>(society.Houses().size()))
        {
            return false;
        }
        const bool completed = saved.phase == Phase::Completed;
        const bool active = saved.phase >= Phase::Visit && saved.phase <= Phase::Report;
        if (saved.rewardGranted != completed || saved.escrow != (active ? 20 : 0))
        {
            return false;
        }
    }
    state = saved;
    message.clear();
    return true;
}

bool QuestJournal::IsClient(std::uint64_t id) const
{
    return id != 0 && id == state.client && state.phase != Phase::Unavailable;
}

bool QuestJournal::HasSite() const
{
    return state.phase >= Phase::Visit;
}

bool QuestJournal::ClientMarker(std::uint64_t id) const
{
    return IsClient(id) && (state.phase == Phase::Available || state.phase == Phase::Report);
}

bool QuestJournal::DroneInteractable() const
{
    return state.phase == Phase::Visit || state.phase == Phase::Repair;
}

WorldSociety::Position QuestJournal::DronePosition(const WorldSociety& society) const
{
    if (state.house < 0 || state.house >= static_cast<int>(society.Houses().size()))
    {
        return {};
    }
    auto position = society.Houses()[state.house].entrance;
    position.x += 18;
    return position;
}

bool QuestJournal::NearClient(const WorldSociety& society, std::uint64_t client, bool clear) const
{
    const auto person = society.FindPerson(client);
    return IsClient(client) && person && society.CanTalk(client) && clear &&
           WorldSociety::Distance(society.Player().position, person->position) <= 72;
}

bool QuestJournal::Accept(WorldSociety& society, std::uint64_t client, bool clear)
{
    message = L"가까이서 의뢰인과 대화해야 합니다.";
    if (state.phase != Phase::Available || !NearClient(society, client, clear))
    {
        return false;
    }
    for (auto& person : society.people)
    {
        if (person.id != client)
        {
            continue;
        }
        if (person.house < 0 || person.house >= static_cast<int>(society.Houses().size()) ||
            society.Houses()[person.house].owner != person.id || person.gold < 20)
        {
            message = L"의뢰인이 작업 장소나 보상금을 준비하지 못했습니다. 나중에 다시 이야기하세요.";
            return false;
        }
        // Reserve an existing payment; the world never creates new currency for this prototype quest.
        person.gold -= 20;
        state.house = person.house;
        state.escrow = 20;
        state.phase = Phase::Visit;
        message = L"수리 의뢰를 수락했습니다. 표시된 집 앞 드론을 확인하세요.";
        return true;
    }
    return false;
}

void QuestJournal::Update(const WorldSociety& society)
{
    if (state.phase == Phase::Visit && society.Player().alive &&
        WorldSociety::Distance(society.Player().position, society.Houses()[state.house].entrance) <= 100)
    {
        state.phase = Phase::Repair;
    }
}

bool QuestJournal::RepairDrone(WorldSociety& society, bool clear)
{
    message = L"드론 가까이에서 수리해야 합니다.";
    if (!DroneInteractable() || !society.Player().alive || !clear ||
        WorldSociety::Distance(society.Player().position, DronePosition(society)) > 72)
    {
        return false;
    }
    Update(society);
    if (state.phase != Phase::Repair)
    {
        return false;
    }
    state.phase = Phase::Report;
    message = L"드론 수리를 마쳤습니다. 의뢰인에게 돌아가 완료를 보고하세요.";
    return true;
}

bool QuestJournal::Report(WorldSociety& society, PlayerStats& stats, std::uint64_t client, bool clear)
{
    message = L"수리를 마친 뒤 의뢰인 가까이에서 보고해야 합니다.";
    if (state.phase != Phase::Report || state.rewardGranted || !NearClient(society, client, clear))
    {
        return false;
    }
    auto& player = society.Player();
    if (player.gold > (std::numeric_limits<int>::max)() - state.escrow)
    {
        message = L"보유 크레딧이 상한에 도달해 보상을 받을 수 없습니다.";
        return false;
    }
    player.gold += state.escrow;
    state.escrow = 0;
    state.rewardGranted = true;
    state.phase = Phase::Completed;
    stats.AddExperience(8);
    player.maxHealth = stats.MaxHealth();
    player.health = stats.health;
    message = L"의뢰 완료 · 보상 20 Cr / 경험치 8을 받았습니다.";
    return true;
}

bool QuestJournal::GuideTarget(const WorldSociety& society, WorldSociety::Position& target) const
{
    if (state.phase == Phase::Visit || state.phase == Phase::Repair)
    {
        target = DronePosition(society);
        return true;
    }
    if (state.phase == Phase::Report)
    {
        if (const auto client = society.FindPerson(state.client))
        {
            target = society.RenderPosition(*client);
            return true;
        }
    }
    return false;
}

std::wstring QuestJournal::Objective(const WorldSociety& society) const
{
    const auto client = society.FindPerson(state.client);
    const auto name = client ? client->name : L"의뢰인";
    switch (state.phase)
    {
        case Phase::Available:
            return name + L"와 대화하여 수리 의뢰를 확인하세요.";
        case Phase::Visit:
            return L"의뢰인의 집 앞 드론을 방문하세요.";
        case Phase::Repair:
            return L"고장 드론 우클릭 → 수리. 멀면 자동으로 접근합니다.";
        case Phase::Report:
            return name + L"에게 돌아가 완료를 보고하세요.";
        case Phase::Completed:
            return L"드론 수리 의뢰 완료 · 자유 활동을 이어갈 수 있습니다.";
        default:
            return L"현재 받을 수 있는 의뢰가 없습니다.";
    }
}

std::wstring QuestJournal::Details(const WorldSociety& society) const
{
    if (state.phase == Phase::Available)
    {
        return L"집 앞에 고장 난 드론이 있어. 점검하고 다시 작동하게 해 줄 수 있을까? 끝나면 나에게 알려 줘. "
               L"보상은 20 Cr와 경험치 8이야. 필요한 부품은 현장에 준비했어.";
    }
    return Objective(society);
}
