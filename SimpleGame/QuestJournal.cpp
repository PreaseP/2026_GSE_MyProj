#include "stdafx.h"
#include "QuestJournal.h"
#include "PlayerStats.h"
#include "InteriorStage.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
    constexpr int ResearchTown = 2; // Boundary research settlement in the fixed town layout.
    constexpr int RepairTown = 1;   // Glass Market, east of the starting settlement.
} // namespace

void QuestJournal::Reset(const WorldSociety& society)
{
    state = {};
    message.clear();
    const WorldSociety::Person* client = nullptr;
    double nearest = (std::numeric_limits<double>::max)();
    for (const auto& person : society.People())
    {
        if (person.job != WorldSociety::Job::Hunter || person.house < 0)
        {
            continue;
        }
        if (!client)
        {
            client = &person;
        }
        if (person.home == RepairTown)
        {
            const auto distance = WorldSociety::Distance(society.Houses()[person.house].entrance,
                                                         society.Towns()[RepairTown].position);
            if (distance < nearest)
            {
                nearest = distance;
                client = &person;
            }
        }
    }
    if (client)
    {
        state = {Phase::Available, client->id, client->house, 0, false};
    }
}

void QuestJournal::PinClient(WorldSociety& society) const
{
    society.PinQuestClient(state.client, state.phase == Phase::Available ? RepairPayment : 0);
}

bool QuestJournal::Restore(State saved, const WorldSociety& society)
{
    const int phase = static_cast<int>(saved.phase);
    if (phase < 0 || phase > static_cast<int>(Phase::Completed))
    {
        return false;
    }
    if (!std::isfinite(saved.orientation) ||
        (saved.orientation != -1 && (saved.orientation < 0 || saved.orientation > 15 ||
                                     saved.story != StoryPhase::Work || saved.phase != Phase::Available)))
    {
        return false;
    }
    const int story = static_cast<int>(saved.story);
    if ((saved.combatLesson && saved.story != StoryPhase::ReturnHome) || story < 0 ||
        story > static_cast<int>(StoryPhase::ProjectEnded) ||
        (saved.story >= StoryPhase::ReturnHome && saved.phase != Phase::Completed) ||
        (saved.story == StoryPhase::Work && saved.phase == Phase::Completed))
    {
        return false;
    }
    if (!std::isfinite(saved.mayorHealth) ||
        (saved.story == StoryPhase::MayorConfronted
             ? saved.mayorHealth <= 0 || saved.mayorHealth > MayorMaxHealth
             : saved.mayorHealth != 0))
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
        if (saved.rewardGranted != completed || saved.escrow != (active ? RepairPayment : 0))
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
    return !Orienting() && id != 0 && id == state.client && state.phase != Phase::Unavailable;
}

bool QuestJournal::HasSite() const
{
    return state.phase >= Phase::Visit;
}

bool QuestJournal::ClientMarker(std::uint64_t id) const
{
    return IsClient(id) && ((state.phase == Phase::Available && state.story == StoryPhase::Work) ||
                            state.phase == Phase::Report);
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
    if (state.story != StoryPhase::Work)
    {
        message = L"J로 복귀 기록을 확인한 뒤 의뢰를 받을 수 있습니다.";
        return false;
    }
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
            society.Houses()[person.house].owner != person.id || person.gold < RepairPayment)
        {
            message = L"의뢰인이 작업 장소나 보상금을 준비하지 못했습니다. 나중에 다시 이야기하세요.";
            return false;
        }
        // Reserve an existing payment; the world never creates new currency for this prototype quest.
        person.gold -= RepairPayment;
        society.questClientReserve = 0;
        state.house = person.house;
        state.escrow = RepairPayment;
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
    if (!state.combatLesson && state.story == StoryPhase::ReturnHome && society.Player().alive &&
        WorldSociety::Distance(society.Player().position, Interior::Workshop().entrance) <= 105)
    {
        state.story = StoryPhase::FollowSound;
    }
    if (state.story == StoryPhase::FirstLead && society.Player().alive &&
        society.TownAt(society.Player().position) == ResearchTown &&
        WorldSociety::Distance(society.Player().position, ObjectPosition(society, Object::Receiver)) <= 144)
    {
        state.story = StoryPhase::ResearchInspect;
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
    if (state.story == StoryPhase::Work)
    {
        state.story = StoryPhase::ReturnHome;
        state.combatLesson = true;
    }
    stats.AddExperience(8);
    player.maxHealth = stats.MaxHealth();
    player.health = stats.health;
    message = L"의뢰 완료 · 보상 20 Cr / 경험치 8을 받았습니다.";
    if (state.combatLesson)
    {
        message += L"\n“돌아가는 길 조심하세요. 새벽 정비촌 쪽에 고장 난 드론이 사람을 공격한대요.”";
    }
    return true;
}

bool QuestJournal::GuideTarget(const WorldSociety& society, WorldSociety::Position& target,
                               Interior::Area area) const
{
    if (area != Interior::Area::Outside)
    {
        const auto object = InteriorObject(area);
        if (ObjectInteractable(object))
        {
            target = ObjectPosition(society, object);
            return true;
        }
        if (area == Interior::Area::Passage && state.story >= StoryPhase::PassageOpen &&
            state.story < StoryPhase::ProjectEnded)
        {
            target = Interior::FacilityApproach();
            return true;
        }
        return false;
    }
    if (Orienting())
    {
        return false;
    }
    Object objective = Object::None;
    switch (state.story)
    {
        case StoryPhase::ReturnHome:
            if (state.combatLesson)
            {
                const auto machine = LessonTarget(society);
                target = machine ? society.RenderPosition(*machine) : society.HuntingGround(0);
                return true;
            }
            target = Interior::Workshop().entrance;
            return true;
        case StoryPhase::ResearchComplete:
        case StoryPhase::InspectionSearch:
            target = Interior::Inspection().entrance;
            return true;
        case StoryPhase::InspectionComplete:
        case StoryPhase::PassageSearch:
        case StoryPhase::PassageOpen:
        case StoryPhase::FacilityArrived:
        case StoryPhase::FacilityEntered:
        case StoryPhase::MayorConfronted:
        case StoryPhase::MayorDefeated:
        case StoryPhase::MayorReturned:
        case StoryPhase::GirlRevealed:
        case StoryPhase::ChamberExamined:
        case StoryPhase::ShutdownDecided:
        case StoryPhase::ReadyForShutdown:
            target = Interior::Passage().entrance;
            return true;
        case StoryPhase::FollowSound:
            objective = Object::Wreck;
            break;
        case StoryPhase::MeetGirl:
        case StoryPhase::ReportTrace:
        case StoryPhase::ResearchReport:
            objective = Object::Girl;
            break;
        case StoryPhase::Joined:
            objective = Object::Relay;
            break;
        case StoryPhase::FirstLead:
        case StoryPhase::ResearchInspect:
            objective = Object::Receiver;
            break;
        default:
            break;
    }
    if (objective != Object::None)
    {
        target = ObjectPosition(society, objective);
        return true;
    }
    if (state.phase == Phase::Visit || state.phase == Phase::Repair)
    {
        target = DronePosition(society);
        return true;
    }
    if (state.phase == Phase::Available || state.phase == Phase::Report)
    {
        if (const auto client = society.FindPerson(state.client))
        {
            target = society.RenderPosition(*client);
            return true;
        }
    }
    return false;
}

const WorldSociety::Person* QuestJournal::LessonTarget(const WorldSociety& society) const
{
    if (!state.combatLesson)
    {
        return nullptr;
    }
    const auto eligible = [&society](const WorldSociety::Person& person)
    {
        return person.job == WorldSociety::Job::Machine && person.home == 0 && person.alive &&
               society.TownAt(person.position) < 0;
    };
    const auto locked = society.LockedTarget();
    if (locked && eligible(*locked))
    {
        return locked;
    }
    const WorldSociety::Person* nearest = nullptr;
    double distance = (std::numeric_limits<double>::max)();
    for (const auto& person : society.People())
    {
        if (!eligible(person))
        {
            continue;
        }
        const double d = WorldSociety::Distance(society.Player().position, person.position);
        if (d < distance)
        {
            nearest = &person;
            distance = d;
        }
    }
    return nearest;
}

void QuestJournal::RecordImpact(const WorldSociety::Impact& hit)
{
    if (state.combatLesson && hit.destroyed && !hit.incoming && hit.machineHome == 0)
    {
        state.combatLesson = false;
    }
}

void QuestJournal::BeginOrientation()
{
    if (state.story == StoryPhase::Work && state.phase == Phase::Available)
    {
        state.orientation = 0;
    }
}

void QuestJournal::TickOrientation(float dt)
{
    if (Orienting() && dt > 0)
    {
        state.orientation = (std::min)(15.f, state.orientation + dt);
    }
}

const wchar_t* QuestJournal::OrientationTitle() const
{
    return state.orientation < 5    ? L"첫 외출 · 이동"
           : state.orientation < 10 ? L"첫 외출 · 사람들과 대화하기"
           : state.orientation < 15 ? L"첫 외출 · 동행 드론"
                                    : L"개인 단말 · 새 메시지";
}

bool QuestJournal::AdvanceOpening()
{
    if (Orienting())
    {
        state.orientation = state.orientation < 5    ? 5
                            : state.orientation < 10 ? 10
                            : state.orientation < 15 ? 15
                                                     : -1;
        return true;
    }
    if (state.story == StoryPhase::Awakening)
    {
        state.story = StoryPhase::ReadRecord;
        return true;
    }
    if (state.story == StoryPhase::ReadRecord)
    {
        state.story = state.phase == Phase::Completed ? StoryPhase::ReturnHome : StoryPhase::Work;
        return true;
    }
    return false;
}

bool QuestJournal::ObjectVisible(Object object) const
{
    switch (object)
    {
        case Object::RepairDrone:
            return HasSite();
        case Object::Wreck:
            return state.story >= StoryPhase::FollowSound;
        case Object::Girl:
            return state.story >= StoryPhase::MeetGirl && state.story < StoryPhase::ProjectEnded;
        case Object::FarewellGirl:
            return state.story >= StoryPhase::FacilityEntered && state.story < StoryPhase::ProjectEnded;
        case Object::MemorialMayor:
            return EndingComplete();
        case Object::Relay:
            return state.story >= StoryPhase::Joined;
        case Object::Receiver:
            return state.story >= StoryPhase::ResearchInspect;
        case Object::InspectionConsole:
            return state.story >= StoryPhase::InspectionSearch;
        case Object::PassagePanel:
            return state.story >= StoryPhase::PassageSearch;
        case Object::Mayor:
            return state.story == StoryPhase::FacilityEntered || state.story == StoryPhase::MayorConfronted ||
                   state.story >= StoryPhase::MayorReturned;
        case Object::CoreTerminal:
        case Object::SealedChamber:
            return state.story >= StoryPhase::FacilityEntered;
        default:
            return false;
    }
}

bool QuestJournal::ObjectInteractable(Object object) const
{
    switch (object)
    {
        case Object::RepairDrone:
            return DroneInteractable();
        case Object::Wreck:
            return state.story == StoryPhase::FollowSound;
        case Object::Girl:
            return state.story == StoryPhase::MeetGirl || state.story == StoryPhase::ReportTrace ||
                   state.story == StoryPhase::ResearchReport;
        case Object::Relay:
            return state.story == StoryPhase::Joined;
        case Object::Receiver:
            return state.story == StoryPhase::ResearchInspect;
        case Object::InspectionConsole:
            return state.story == StoryPhase::InspectionSearch;
        case Object::PassagePanel:
            return state.story == StoryPhase::PassageSearch;
        case Object::Mayor:
            return state.story == StoryPhase::FacilityEntered || state.story == StoryPhase::MayorReturned ||
                   state.story == StoryPhase::ChamberExamined;
        case Object::CoreTerminal:
            return state.story == StoryPhase::MayorDefeated || state.story == StoryPhase::ReadyForShutdown;
        case Object::SealedChamber:
            return state.story == StoryPhase::GirlRevealed;
        case Object::FarewellGirl:
            return state.story == StoryPhase::ShutdownDecided;
        case Object::MemorialMayor:
            return EndingComplete();
        default:
            return false;
    }
}

WorldSociety::Position QuestJournal::ObjectPosition(const WorldSociety& society, Object object) const
{
    switch (object)
    {
        case Object::RepairDrone:
            return DronePosition(society);
        // The east-side service lane of the plaza has a clear strip beyond the building footprints.
        case Object::Wreck:
            return {366, 159};
        case Object::Girl:
            if (state.story >= StoryPhase::ResearchInspect)
            {
                const auto center = society.Towns()[ResearchTown].position;
                return {center.x, center.y - 28};
            }
            return {366, 192};
        case Object::Relay:
            return {438, 608};
        case Object::Receiver:
        {
            const auto center = society.Towns()[ResearchTown].position;
            return {center.x + 20, center.y - 116};
        }
        case Object::InspectionConsole:
            return Interior::InspectionConsole();
        case Object::PassagePanel:
            return Interior::PassagePanel();
        case Object::Mayor:
            return state.story >= StoryPhase::MayorReturned && state.story < StoryPhase::ReadyForShutdown
                       ? Interior::ReturnedMayor()
                       : Interior::Mayor();
        case Object::CoreTerminal:
            return Interior::CoreTerminal();
        case Object::SealedChamber:
            return Interior::SealedChamber();
        case Object::FarewellGirl:
            return Interior::FacilityCompanion();
        case Object::MemorialMayor:
            return Interior::MemorialMayor;
        default:
            return {};
    }
}

const wchar_t* QuestJournal::ObjectName(Object object)
{
    switch (object)
    {
        case Object::RepairDrone:
            return L"고장 드론 · 수리 의뢰";
        case Object::Wreck:
            return L"골목의 고장 난 드론";
        case Object::Girl:
            return L"낯선 소녀";
        case Object::Relay:
            return L"도로 통신 중계기";
        case Object::Receiver:
            return L"연구촌 수신기";
        case Object::InspectionConsole:
            return L"점검 장비";
        case Object::PassagePanel:
            return L"격벽 제어판";
        case Object::Mayor:
        case Object::MemorialMayor:
            return L"시장";
        case Object::CoreTerminal:
            return L"코어 제어 단말";
        case Object::SealedChamber:
            return L"봉인실 관측창";
        case Object::FarewellGirl:
            return L"소녀";
        default:
            return L"";
    }
}

double QuestJournal::ObjectHeight(Object object)
{
    return object == Object::Girl || object == Object::FarewellGirl || object == Object::Mayor ||
                   object == Object::MemorialMayor || object == Object::SealedChamber
               ? 40
               : 24;
}

bool QuestJournal::AdvanceStory(const WorldSociety& society, Object object, bool clear)
{
    const bool outdoorStory = object == Object::Wreck || object == Object::Girl || object == Object::Relay ||
                              object == Object::Receiver;
    if (!outdoorStory || !ObjectInteractable(object) || !society.Player().alive || !clear ||
        WorldSociety::Distance(society.Player().position, ObjectPosition(society, object)) > 72)
    {
        return false;
    }
    if (object == Object::Wreck)
    {
        state.story = StoryPhase::MeetGirl;
        message = L"드론 곁에 누군가 있다. 소녀에게 말을 걸어 보자.";
    }
    else if (object == Object::Relay)
    {
        state.story = StoryPhase::ReportTrace;
        message = L"중계 기록 확보 · 끊긴 신호의 마지막 경유지는 경계 연구촌이다.";
    }
    else if (object == Object::Receiver)
    {
        state.story = StoryPhase::ResearchReport;
        message = L"수신 기록 확보 · 마지막 패킷이 폐쇄된 점검 구역으로 전달됐다.";
    }
    else if (state.story == StoryPhase::MeetGirl)
    {
        state.story = StoryPhase::Joined;
        message = L"첫 조사 시작 · 골목에서 도로를 따라 중계기를 확인하자.";
    }
    else if (state.story == StoryPhase::ReportTrace)
    {
        state.story = StoryPhase::FirstLead;
        message = L"첫 단서 확보 · 경계 연구촌에서 신호를 더 조사하자.";
    }
    else
    {
        state.story = StoryPhase::ResearchComplete;
        message = L"경계 연구촌 조사 완료 · 폐쇄된 점검 구역을 다음 단서로 확보했다.";
    }
    return true;
}

bool QuestJournal::CanEnter(Interior::Area area) const
{
    switch (area)
    {
        case Interior::Area::Workshop:
            return true;
        case Interior::Area::Inspection:
            return state.story >= StoryPhase::ResearchComplete;
        case Interior::Area::Passage:
            return state.story >= StoryPhase::InspectionComplete;
        case Interior::Area::Facility:
            return state.story >= StoryPhase::FacilityArrived;
        case Interior::Area::Hospital:
            return EndingComplete();
        default:
            return false;
    }
}

void QuestJournal::Enter(Interior::Area area)
{
    if (area == Interior::Area::Inspection && state.story == StoryPhase::ResearchComplete)
    {
        state.story = StoryPhase::InspectionSearch;
    }
    else if (area == Interior::Area::Passage && state.story == StoryPhase::InspectionComplete)
    {
        state.story = StoryPhase::PassageSearch;
    }
    else if (area == Interior::Area::Facility && state.story == StoryPhase::FacilityArrived)
    {
        state.story = StoryPhase::FacilityEntered;
    }
}

QuestJournal::Object QuestJournal::InteriorObject(Interior::Area area) const
{
    switch (area)
    {
        case Interior::Area::Inspection:
            return Object::InspectionConsole;
        case Interior::Area::Passage:
            return Object::PassagePanel;
        case Interior::Area::Facility:
            switch (state.story)
            {
                case StoryPhase::MayorDefeated:
                case StoryPhase::ReadyForShutdown:
                    return Object::CoreTerminal;
                case StoryPhase::GirlRevealed:
                    return Object::SealedChamber;
                case StoryPhase::ShutdownDecided:
                    return Object::FarewellGirl;
                default:
                    return Object::Mayor;
            }
        default:
            return Object::None;
    }
}

bool QuestJournal::UseInteriorObject(const WorldSociety& society, Interior::Area area, Object object,
                                     WorldSociety::Position player, bool clear)
{
    if (object != InteriorObject(area) || !ObjectInteractable(object) || !society.Player().alive || !clear ||
        WorldSociety::Distance(player, ObjectPosition(society, object)) > 72)
    {
        return false;
    }
    if (object == Object::InspectionConsole)
    {
        state.story = StoryPhase::InspectionComplete;
        message = L"점검 기록 확보 · 신호가 중앙 시설로 향하는 정비 통로를 거쳤다.";
    }
    else if (object == Object::PassagePanel)
    {
        state.story = StoryPhase::PassageOpen;
        message = L"격벽을 열었다. 통로 안쪽에서 중앙 시설 입구를 확인하자.";
    }
    else if (object == Object::CoreTerminal)
    {
        if (state.story == StoryPhase::MayorDefeated)
        {
            state.story = StoryPhase::MayorReturned;
            message = L"중단 절차를 찾았다. 출입구 쪽에 시장이 돌아왔다.";
        }
        else
        {
            state.story = StoryPhase::ProjectEnded;
            message = L"시장이 코어를 멈췄다. 소녀와 봉인실의 존재가 사라졌다.";
        }
    }
    else if (object == Object::FarewellGirl)
    {
        state.story = StoryPhase::ReadyForShutdown;
        message = L"작별을 마쳤다. 코어 제어 단말에서 중단 절차를 실행하자.";
    }
    else if (object == Object::SealedChamber)
    {
        state.story = StoryPhase::ChamberExamined;
        message = L"봉인실 안에 소녀와 같은 얼굴이 보인다. 시장에게 돌아가자.";
    }
    else if (state.story == StoryPhase::MayorReturned)
    {
        state.story = StoryPhase::GirlRevealed;
        message = L"소녀는 자신의 정체를 밝히고, 시장에게 자신의 삶을 살라고 말했다.";
    }
    else if (state.story == StoryPhase::ChamberExamined)
    {
        state.story = StoryPhase::ShutdownDecided;
        message = L"시장이 프로젝트를 중단하기로 결정했다.";
    }
    else
    {
        state.story = StoryPhase::MayorConfronted;
        state.mayorHealth = MayorMaxHealth;
        message = L"중앙 시설에서 시장과 대치했다.";
    }
    return true;
}

bool QuestJournal::PassageOpen() const
{
    return state.story >= StoryPhase::PassageOpen;
}

bool QuestJournal::ReachFacility(WorldSociety::Position player)
{
    if (state.story != StoryPhase::PassageOpen ||
        WorldSociety::Distance(player, Interior::FacilityApproach()) > 30)
    {
        return false;
    }
    state.story = StoryPhase::FacilityArrived;
    return true;
}

bool QuestJournal::DamageMayor(float damage)
{
    if (state.story != StoryPhase::MayorConfronted || !std::isfinite(damage) || damage <= 0)
    {
        return false;
    }
    state.mayorHealth = (std::max)(0.0f, state.mayorHealth - damage);
    if (state.mayorHealth == 0)
    {
        state.story = StoryPhase::MayorDefeated;
        message = L"시장이 쓰러졌다. 코어의 진동이 잦아들었다.";
    }
    return true;
}

std::wstring QuestJournal::Objective(const WorldSociety& society, Interior::Area area) const
{
    if (Orienting())
    {
        if (state.orientation < 5)
        {
            return L"잠깐 걸으면서 정신을 좀 차리자.\n[WASD] 이동 · [Space] 누른 채 달리기\n[J] 다음";
        }
        if (state.orientation < 10)
        {
            return L"주민에게 마우스를 올리면 윤곽이 표시됩니다.\n[우클릭] 메뉴 열기 → 대화 선택\n[J] 다음";
        }
        if (state.orientation < 15)
        {
            return L"동행 드론은 주변의 적을 자동 공격합니다.\n[적 좌클릭] 락온 · [X] 해제\n[J] 다음";
        }
        const auto sender = society.FindPerson(state.client);
        const std::wstring from =
            sender ? sender->name + L"  ·  " + society.Towns()[sender->home].name : L"주민";
        return from + L"\n“드론이 멈췄어요. 오늘 좀 봐 주실 수 있나요?”";
    }
    if (area == Interior::Area::Inspection && state.story >= StoryPhase::InspectionComplete &&
        state.story < StoryPhase::ProjectEnded)
    {
        return L"정비 통로의 기록을 확보했다. 출구에서 [E]로 바깥에 나가자.";
    }
    switch (state.story)
    {
        case StoryPhase::Awakening:
            return L"숨이 멎었던 순간이 기억난다. 눈을 뜨자 몸도 기억도 그대로였다. [J] 단말 열기";
        case StoryPhase::ReadRecord:
            return L"도시 프로젝트 복귀 기록 · 본인 사망 확인, 동일 신원 복귀 완료. [J] 기록 닫기";
        case StoryPhase::ReturnHome:
            if (state.combatLesson)
            {
                const auto locked = society.LockedTarget();
                if (locked && locked == LessonTarget(society))
                {
                    return L"락온 완료 · 사거리 안에서 동행 드론이 사격합니다.\n공격 예고를 보고 피하세요. "
                           L"[X] 락온 해제";
                }
                return L"귀갓길의 고장 드론 1기를 처치하세요.\n노란 표시를 따라가 적을 좌클릭하면 동행 "
                       L"드론이 집중 공격합니다. [X] 락온 해제";
            }
            return L"수리 일을 마쳤다. 광장 옆 집 겸 사무실로 돌아가자.";
        case StoryPhase::FollowSound:
            return L"골목에서 금속이 긁히는 소리가 들렸다. 소리를 따라가 드론을 우클릭해 조사하자.";
        case StoryPhase::MeetGirl:
            return L"드론 곁의 소녀에게 우클릭으로 말을 걸자.";
        case StoryPhase::Joined:
            return L"골목에서 이어지는 도로의 통신 중계기를 우클릭해 조사하자.";
        case StoryPhase::ReportTrace:
            return L"중계 기록을 찾았다. 골목으로 돌아가 소녀에게 알려 주자.";
        case StoryPhase::FirstLead:
            return L"경계 연구촌으로 이동하자. 진입 도로에서 신호를 받은 수신기를 찾을 수 있다.";
        case StoryPhase::ResearchInspect:
            return L"경계 연구촌 진입 도로의 수신기를 우클릭해 마지막 수신 기록을 확인하자.";
        case StoryPhase::ResearchReport:
            return L"수신 기록을 찾았다. 연구촌 광장 앞에서 기다리는 소녀와 함께 확인하자.";
        case StoryPhase::ResearchComplete:
        case StoryPhase::InspectionSearch:
            return area == Interior::Area::Inspection
                       ? L"점검 장비를 우클릭해 기록을 조사하자."
                       : L"연구촌 광장 옆 폐쇄된 점검 구역 입구에서 [E]로 들어가자.";
        case StoryPhase::InspectionComplete:
        case StoryPhase::PassageSearch:
            return area == Interior::Area::Passage ? L"격벽 제어판을 우클릭해 조사하고 정비 통로를 열자."
                                                   : L"연구촌 북쪽의 정비 통로 입구에서 [E]로 들어가자.";
        case StoryPhase::PassageOpen:
            return area == Interior::Area::Passage ? L"열린 격벽을 지나 중앙 시설 입구까지 이동하자."
                                                   : L"연구촌 북쪽 정비 통로로 돌아가 중앙 시설 입구를 찾자.";
        case StoryPhase::FacilityArrived:
        case StoryPhase::FacilityEntered:
            return area == Interior::Area::Passage    ? L"보라색 표식에서 [E]를 눌러 중앙 시설로 들어가자."
                   : area == Interior::Area::Facility ? L"코어 앞에 시장이 있다. 우클릭해 말을 걸자."
                                                      : L"연구촌 북쪽 정비 통로를 지나 중앙 시설로 들어가자.";
        case StoryPhase::MayorConfronted:
            return area == Interior::Area::Facility ? L"좌우 중계기에 붉은 폭격을 유도해 보호막을 끊자. "
                                                      L"시장을 좌클릭해 드론 표적으로 지정하자."
                                                    : L"중앙 시설로 돌아가 시장과의 전투를 이어가자.";
        case StoryPhase::MayorDefeated:
            return area == Interior::Area::Facility
                       ? L"코어가 잠시 안정되었다. 코어 제어 단말을 우클릭해 중단 절차를 찾자."
                       : L"코어가 잠시 안정되었다. 중앙 시설로 돌아가 중단 방법을 찾자.";
        case StoryPhase::MayorReturned:
            return area == Interior::Area::Facility
                       ? L"중단 절차를 찾았다. 출입구 쪽으로 돌아온 시장에게 말을 걸자."
                       : L"중앙 시설로 돌아가 부활한 시장과 이야기하자.";
        case StoryPhase::GirlRevealed:
            return area == Interior::Area::Facility
                       ? L"시장이 지켜 온 존재를 확인하자. 봉인실 관측창을 우클릭해 조사할 수 있다."
                       : L"중앙 시설로 돌아가 봉인실을 살펴보자.";
        case StoryPhase::ChamberExamined:
            return area == Interior::Area::Facility
                       ? L"코어의 안정은 일시적이다. 시장에게 돌아가 그의 결정을 듣자."
                       : L"중앙 시설로 돌아가 시장의 결정을 듣자.";
        case StoryPhase::ShutdownDecided:
            return area == Interior::Area::Facility
                       ? L"코어를 멈추기 전에 소녀에게 말을 걸어 작별 인사를 하자."
                       : L"중앙 시설로 돌아가 소녀에게 작별 인사를 하자.";
        case StoryPhase::ReadyForShutdown:
            return area == Interior::Area::Facility ? L"코어 제어 단말을 우클릭해 프로젝트 중단을 실행하자."
                                                    : L"중앙 시설의 코어 제어 단말로 돌아가자.";
        case StoryPhase::ProjectEnded:
            return area == Interior::Area::Facility
                       ? L"코어가 멈췄다. 출구에서 [E]를 눌러 정비 통로로 돌아갈 수 있다."
                   : area == Interior::Area::Hospital
                       ? L"새벽 정비촌 병원에서 회복했다. 출구에서 [E]를 눌러 도시로 돌아갈 수 있다."
                       : L"프로젝트가 종료되었다. 경계 연구촌 광장 남쪽, 집 앞 묘비에서 시장을 만날 수 있다.";
        case StoryPhase::Work:
            break;
    }
    const auto client = society.FindPerson(state.client);
    const auto name = client ? client->name : L"의뢰인";
    switch (state.phase)
    {
        case Phase::Available:
            return client ? society.Towns()[client->home].name + L" 광장의 " + name +
                                L"에게 가서 [우클릭] → 대화로 수리 의뢰를 확인하세요."
                          : L"의뢰인에게 말을 걸어 수리 의뢰를 확인하세요.";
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
