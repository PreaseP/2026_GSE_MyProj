#include "stdafx.h"
#include "WorldInteraction.h"
#include "InteractionGeometry.h"
#include "PrototypeWorld.h"
#include "PlayerActor.h"
#include <algorithm>
#include <cmath>
#include <utility>
#include <cwchar>

namespace
{
    constexpr float DialogueCharactersPerSecond = 38;
}

void WorldInteraction::Reset()
{
    banner = Banner::None;
    bannerAge = 0;
    bannerTown = -1;
    route.Reset();
    hovered = menuTarget = target = incarnation = menuIncarnation = 0;
    hoveredMaterial = targetMaterial = 0;
    openingOffer = 0;
    materialGive = WorldSociety::MonsterKind::Winged;
    materialReceive = WorldSociety::MonsterKind::Legged;
    inside = contextOpen = approaching = trading = talking = false;
    menuActions.clear();
    dialogueText.clear();
    encounterLines.clear();
    dialogueLine = 0;
    dialogueTime = 0;
    topic = 0;
    topicCount = 3;
    hoveredObject = menuObject = targetObject = Object::None;
    questPresented = false;
    action = NpcInteraction::Action::Talk;
    waypoint = 0;
    replan = approachTime = noticeTime = 0;
    offer = 0;
    notice.clear();
}

void WorldInteraction::Pointer(int x, int y, const PrototypeWorld& world, int width, int height)
{
    pointerX = x;
    pointerY = y;
    inside = x >= 0 && y >= 0 && x < width && y < height;
    RefreshHover(world, width, height);
}

void WorldInteraction::Leave()
{
    inside = false;
    hovered = 0;
    hoveredMaterial = 0;
    hoveredObject = Object::None;
    contextOpen = false;
}

WorldInteraction::Panel WorldInteraction::ContextPanel(int x, int y, int width, int height) const
{
    const int w = (std::max)(1, (std::min)(280, width - 16));
    const int h = (std::max)(1, (std::min)(50 + static_cast<int>(menuActions.size()) * 44, height - 16));
    return {(std::max)(8, (std::min)(x, width - w - 8)), (std::max)(8, (std::min)(y, height - h - 8)), w, h};
}

bool WorldInteraction::Contains(const Panel& panel, int x, int y)
{
    return x >= panel.x && y >= panel.y && x < panel.x + panel.width && y < panel.y + panel.height;
}

WorldInteraction::Hit WorldInteraction::Pick(const PrototypeWorld& world, int width, int height) const
{
    if (world.CurrentArea() == Interior::Area::Workshop)
    {
        return {};
    }
    using namespace InteractionGeometry;
    const auto ray =
        GroundRay(pointerX, pointerY, world.CameraX(), world.CameraY(), world.Scale(), width, height);
    const auto& journal = world.Quests();
    if (world.Indoors())
    {
        const auto object = journal.InteriorObject(world.CurrentArea());
        const auto p = journal.ObjectPosition(world.Society(), object);
        double depth = 0;
        return (journal.ObjectInteractable(object) || world.MayorFightActive()) &&
                       RayBox(ray, p.x - 9, p.y - 7, 0, p.x + 9, p.y + 7, QuestJournal::ObjectHeight(object),
                              depth)
                   ? Hit{0, object}
                   : Hit{};
    }
    const WorldSociety::Person* hit = nullptr;
    double nearest = -1;
    // Test the interpolated bodies that are actually displayed, including non-interactable occluders.
    for (const auto& person : world.Society().People())
    {
        if (!person.alive)
        {
            continue;
        }
        const auto p = world.Society().RenderPosition(person);
        double depth = 0;
        if (RayBox(ray, p.x - 10, p.y - 8, 0, p.x + 10, p.y + 8, 40, depth) && depth > nearest)
        {
            nearest = depth;
            hit = &person;
        }
    }
    Object picked = Object::None;
    for (const auto object : {Object::RepairDrone, Object::Wreck, Object::Girl, Object::Relay,
                              Object::Receiver, Object::MemorialMayor})
    {
        if (!journal.ObjectVisible(object))
        {
            continue;
        }
        const auto p = journal.ObjectPosition(world.Society(), object);
        double depth = 0;
        if (RayBox(ray, p.x - 10, p.y - 8, 0, p.x + 10, p.y + 8, QuestJournal::ObjectHeight(object), depth) &&
            depth > nearest)
        {
            nearest = depth;
            picked = object;
        }
    }
    std::uint64_t material = 0;
    for (const auto& drop : world.Society().MaterialDrops())
    {
        const auto p = drop.position;
        double depth = 0;
        if (RayBox(ray, p.x - 9, p.y - 9, 0, p.x + 9, p.y + 9, 14, depth) && depth > nearest)
        {
            nearest = depth;
            material = drop.id;
        }
    }
    if (material)
    {
        return {0, Object::None, material};
    }
    if (picked != Object::None)
    {
        return journal.ObjectInteractable(picked) ? Hit{0, picked} : Hit{};
    }
    // Every tagged building intersecting this pointer ray is revealed by both rendering paths.
    // Actor bodies still occlude other actors; world collision/attack line-of-sight is unchanged.
    return hit && (world.Society().CanTalk(hit->id) || world.Society().CanAttack(hit->id))
               ? Hit{hit->id, Object::None}
               : Hit{};
}

void WorldInteraction::RefreshHover(const PrototypeWorld& world, int width, int height)
{
    const auto hit =
        inside && !Modal() &&
                !(contextOpen && Contains(ContextPanel(menuX, menuY, width, height), pointerX, pointerY))
            ? Pick(world, width, height)
            : Hit{};
    hovered = hit.person;
    hoveredObject = hit.object;
    hoveredMaterial = hit.material;
}

void WorldInteraction::Click(bool right, int x, int y, PrototypeWorld& world, int width, int height)
{
    if (world.CurrentArea() == Interior::Area::Workshop)
    {
        return;
    }
    Pointer(x, y, world, width, height);
    if (talking)
    {
        if (right)
        {
            return;
        }
        if (!encounterLines.empty())
        {
            AdvanceEncounter(world);
            return;
        }
        const auto p = InteractionGeometry::Canvas(width, height).Local(x, y);
        if (InteractionGeometry::DialogueClose.Contains(p.x, p.y))
        {
            ClosePanel(world.Society());
        }
        else if (world.Quests().IsClient(target) && InteractionGeometry::QuestButton.Contains(p.x, p.y))
        {
            QuestAction(world);
        }
        else
        {
            for (int row = 0; row < 3; ++row)
            {
                if (InteractionGeometry::Topic(row).Contains(p.x, p.y))
                {
                    SelectTopic(row, world.Society());
                    break;
                }
            }
        }
        return;
    }
    if (trading)
    {
        if (right)
        {
            return;
        }
        const auto p = InteractionGeometry::Canvas(width, height).Local(x, y);
        if (InteractionGeometry::Close.Contains(p.x, p.y))
        {
            ClosePanel(world.Society());
        }
        else if (InteractionGeometry::Exchange.Contains(p.x, p.y))
        {
            Exchange(world);
        }
        else
        {
            if (offer == MaterialOffer)
            {
                for (int kind = 0; kind < 3; ++kind)
                {
                    if (InteractionGeometry::MaterialChoice(0, kind).Contains(p.x, p.y))
                    {
                        materialGive = static_cast<WorldSociety::MonsterKind>(kind);
                        notice.clear();
                        return;
                    }
                    if (InteractionGeometry::MaterialChoice(1, kind).Contains(p.x, p.y))
                    {
                        materialReceive = static_cast<WorldSociety::MonsterKind>(kind);
                        notice.clear();
                        return;
                    }
                }
            }
            for (int row = 0; row < OfferCount; ++row)
            {
                if (InteractionGeometry::Offer(row).Contains(p.x, p.y))
                {
                    offer = row;
                    notice.clear();
                    break;
                }
            }
        }
        return;
    }
    if (contextOpen)
    {
        const auto panel = ContextPanel(menuX, menuY, width, height);
        if (Contains(panel, x, y))
        {
            for (size_t row = 0; !right && row < menuActions.size(); ++row)
            {
                if (InteractionGeometry::ContextRow(panel.x, panel.y, panel.width, static_cast<int>(row))
                        .Contains(x, y))
                {
                    CancelMovement();
                    target = menuTarget;
                    incarnation = menuIncarnation;
                    action = menuActions[row].action;
                    targetObject = menuObject;
                    contextOpen = false;
                    StartAction(world);
                    break;
                }
            }
            return;
        }
    }
    contextOpen = false;
    if (!right && hoveredMaterial)
    {
        const auto id = hoveredMaterial;
        CancelMovement();
        targetMaterial = id;
        StartAction(world);
        return;
    }
    if (hoveredObject == Object::Mayor && world.MayorFightActive())
    {
        if (!right)
        {
            CancelMovement();
            world.SetMayorLock(true);
            Notice(world.MayorExposure() > 0 ? L"시장 · 드론 공격 대상 지정 (X 해제)"
                                             : L"시장 락온 · 중계기에 폭격을 유도해 보호막을 해제하세요.");
        }
        return;
    }
    if (right && hoveredObject != Object::None)
    {
        menuObject = hoveredObject;
        menuTarget = 0;
        const bool speaker = menuObject == Object::Girl || menuObject == Object::Mayor ||
                             menuObject == Object::FarewellGirl || menuObject == Object::MemorialMayor;
        const auto objectAction = menuObject == Object::RepairDrone ? NpcInteraction::Action::Repair
                                  : speaker                         ? NpcInteraction::Action::Talk
                                                                    : NpcInteraction::Action::Inspect;
        menuActions = {NpcInteraction::Describe(objectAction)};
        if (menuObject == Object::CoreTerminal &&
            world.Quests().Data().story == QuestJournal::StoryPhase::ReadyForShutdown)
        {
            menuActions.front().label = L"프로젝트 중단";
        }
        menuX = x;
        menuY = y;
        contextOpen = true;
        return;
    }
    const auto person = world.Society().FindPerson(hovered);
    if (!right && person && world.Society().CanAttack(person->id))
    {
        CancelMovement();
        if (world.Society().LockTarget(person->id))
        {
            Notice(person->name + L" · 드론 공격 대상 지정 (X 해제)");
        }
        return;
    }
    if (right && person)
    {
        menuObject = Object::None;
        menuActions = NpcInteraction::Actions(world.Society(), person->id);
        if (menuActions.empty())
        {
            return;
        }
        menuTarget = hovered;
        menuIncarnation = person->incarnation;
        menuX = x;
        menuY = y;
        contextOpen = true;
    }
}

const WorldSociety::Person* WorldInteraction::Target(const WorldSociety& society) const
{
    const auto person = society.FindPerson(target);
    return person && NpcInteraction::Allowed(society, target, incarnation, action) ? person : nullptr;
}

bool WorldInteraction::Reachable(const PrototypeWorld& world) const
{
    const bool object = targetObject != Object::None;
    const auto person = object ? nullptr : Target(world.Society());
    if (!world.Society().Player().alive ||
        (world.Indoors() && (targetObject == Object::None ||
                             targetObject != world.Quests().InteriorObject(world.CurrentArea()))) ||
        (object ? !world.Quests().ObjectInteractable(targetObject) : !person))
    {
        return false;
    }
    const auto position =
        object ? world.Quests().ObjectPosition(world.Society(), targetObject) : person->position;
    const int town = world.Society().TownAt(position);
    const auto definition = NpcInteraction::Describe(action);
    const WorldSociety::Position player{world.PlayerX(), world.PlayerY()};
    return (!definition.requiresTown ||
            (town >= 0 && world.Society().TownAt(world.Society().Player().position) == town)) &&
           WorldSociety::Distance(player, position) <= definition.range &&
           world.CanTravel(player.x, player.y, position.x, position.y, 2);
}

bool WorldInteraction::MaterialReachable(const PrototypeWorld& world,
                                         const WorldSociety::MaterialDrop& drop) const
{
    const WorldSociety::Position origin{world.PlayerX(), world.PlayerY()};
    return !world.Indoors() && world.Society().Player().alive &&
           WorldSociety::Distance(origin, drop.position) <= WorldSociety::MaterialRange &&
           world.CanTravel(origin.x, origin.y, drop.position.x, drop.position.y, 2);
}

void WorldInteraction::StartAction(PrototypeWorld& world)
{
    const auto material = targetMaterial;
    const int preferredOffer = openingOffer;
    CancelMovement();
    if (material)
    {
        const auto drop = world.Society().FindMaterial(material);
        if (!drop || world.Indoors() || !world.Society().Player().alive)
        {
            return;
        }
        if (MaterialReachable(world, *drop))
        {
            const auto kind = drop->kind;
            const int quantity = drop->quantity;
            if (world.Society().CollectMaterial(material, {world.PlayerX(), world.PlayerY()}))
            {
                Notice(std::wstring(WorldSociety::MaterialName(kind)) + L" × " + std::to_wstring(quantity) +
                       L" 획득");
                hoveredMaterial = 0;
            }
            else
            {
                Notice(L"강화 재료를 더 보유할 수 없습니다.");
            }
            return;
        }
        targetMaterial = material;
        approaching = true;
        approachTime = replan = 0;
        return;
    }
    if (targetObject != Object::None)
    {
        auto& journal = world.Quests();
        if (!journal.ObjectInteractable(targetObject))
        {
            Notice(L"현재 이 대상과 상호작용할 수 없습니다.");
            return;
        }
        if (Reachable(world))
        {
            if (action == NpcInteraction::Action::Talk)
            {
                talking = true;
                hovered = 0;
                hoveredObject = Object::None;
                dialogueLine = 0;
                dialogueTime = 0;
                if (targetObject == Object::MemorialMayor)
                {
                    encounterLines = {
                        {Speaker::Player, L"마을에서 들었습니다. 재산을 전부 내놓으셨다고요."},
                        {Speaker::Mayor, L"도시를 다시 세우는 데 쓰일 걸세. 나도 할 수 있는 일을 해야지."},
                        {Speaker::Mayor,
                         L"이 작은 돌이면 충분해. 이제 그 사람을 기억하며 내 삶을 살아가려고 하네."}};
                    return;
                }
                switch (journal.Data().story)
                {
                    case QuestJournal::StoryPhase::ShutdownDecided:
                        encounterLines = {
                            {Speaker::Girl, L"코어가 멈추면 저 안의 존재도, 나도 사라질 거야."},
                            {Speaker::Mayor, L"내가 중단을 실행하겠네."},
                            {Speaker::Girl,
                             L"네가 처음 내 말을 들어 줬을 때부터 여기까지 올 수 있었어. 고마워."}};
                        break;
                    case QuestJournal::StoryPhase::ChamberExamined:
                        encounterLines = {
                            {Speaker::Mayor, L"저 얼굴을 보고 있으면 아직 그 사람을 붙잡고 있는 것 같아."},
                            {Speaker::Girl, L"코어가 잠잠해진 건 잠깐이야."},
                            {Speaker::Mayor, L"그 사람을 붙잡겠다고 도시 전체를 이 일에 묶어 뒀어."},
                            {Speaker::Mayor, L"내가 시작한 일이니, 내가 끝내겠네."}};
                        break;
                    case QuestJournal::StoryPhase::MayorReturned:
                        encounterLines = {
                            {Speaker::Mayor,
                             L"눈을 뜨자마자 돌아왔네. 자네 옆에… 왜 그 사람의 얼굴이 보이지?"},
                            {Speaker::Girl,
                             L"프로젝트가 이어지는 동안 그 사람의 존재가 흩어졌고, 나는 거기서 "
                             L"떨어져 나왔어."},
                            {Speaker::Girl,
                             L"네 곁에 남은 건 이제 내가 아니야. 그 존재를 놓아주고 네 삶을 살아."}};
                        break;
                    case QuestJournal::StoryPhase::FacilityEntered:
                        encounterLines = {
                            {Speaker::Girl, L"저게 도시의 순환을 유지하는 코어야."},
                            {Speaker::Player, L"시장님. 이 시설에서 무슨 일을 하고 있습니까?"},
                            {Speaker::Mayor, L"거기서 멈추게. 이 도시를 지키는 일은 내가 책임져."}};
                        break;
                    case QuestJournal::StoryPhase::ResearchReport:
                        encounterLines = {
                            {Speaker::Player,
                             L"수신기에 마지막 전송 기록이 남아 있어. 목적지는 폐쇄된 점검 구역이야."},
                            {Speaker::Girl,
                             L"드론 기록의 시각과 같아. 그 구역에 도시 프로젝트와 연결된 장비가 있어."}};
                        break;
                    case QuestJournal::StoryPhase::ReportTrace:
                        encounterLines = {
                            {Speaker::Player, L"중계 기록은 경계 연구촌에서 끊겼어."},
                            {Speaker::Girl,
                             L"연구촌 입구에 수신기가 있어. 네가 기록을 확인하면 광장 앞에서 만나자."}};
                        break;
                    default:
                        encounterLines = {
                            {Speaker::Player, L"괜찮아? 그 드론은 내가 살펴볼 수 있어."},
                            {Speaker::Girl,
                             L"잠깐, 내가 보여? …다들 날 그냥 지나쳤는데."},
                            {Speaker::Girl,
                             L"같이 조사해 줄래? 우선 이 드론의 신호가 끊기기 전 거친 중계기부터 확인하자."}};
                        break;
                }
                return;
            }
            if (targetObject == Object::RepairDrone)
            {
                journal.RepairDrone(world.Society(), true);
            }
            else if (world.Indoors())
            {
                journal.UseInteriorObject(world.Society(), world.CurrentArea(), targetObject,
                                          {world.PlayerX(), world.PlayerY()}, true);
            }
            else
            {
                journal.AdvanceStory(world.Society(), targetObject, true);
            }
            Notice(journal.Message());
            targetObject = Object::None;
            return;
        }
        approaching = true;
        approachTime = replan = 0;
        Notice(L"대상에게 이동 중 · WASD/방향키 입력으로 취소");
        return;
    }
    const auto person = Target(world.Society());
    if (!person)
    {
        Notice(L"현재 이 대상과 상호작용할 수 없습니다.");
        return;
    }
    if (NpcInteraction::Describe(action).requiresTown && world.Society().TownAt(person->position) < 0)
    {
        Notice(L"마을에 있는 상인과 거래할 수 있습니다.");
        return;
    }
    if (Reachable(world))
    {
        trading = action == NpcInteraction::Action::Trade;
        talking = action == NpcInteraction::Action::Talk;
        offer = preferredOffer;
        hovered = 0;
        hoveredObject = Object::None;
        questPresented = false;
        topicCount = world.Quests().IsClient(target) ? 4 : 3;
        notice.clear();
        if (trading)
        {
            world.Society().HoldTrader(target);
        }
        else
        {
            world.Society().HoldConversation(target);
            SelectTopic(0, world.Society());
        }
        return;
    }
    approaching = true;
    openingOffer = preferredOffer;
    approachTime = 0;
    replan = 0;
    Notice(L"상호작용 대상에게 이동 중 · WASD/방향키 입력으로 취소");
}

void WorldInteraction::CancelMovement()
{
    if (approaching)
    {
        Notice(L"이동과 대기 중인 상호작용을 취소했습니다.");
    }
    approaching = false;
    targetMaterial = 0;
    openingOffer = 0;
    contextOpen = false;
    route.Reset();
    waypoint = 0;
}

void WorldInteraction::ClosePanel(WorldSociety& society)
{
    trading = talking = false;
    society.HoldTrader(0);
    society.HoldConversation(0);
    target = 0;
    targetObject = Object::None;
    questPresented = false;
    dialogueText.clear();
    encounterLines.clear();
}

void WorldInteraction::Suspend(WorldSociety& society)
{
    inside = false;
    CancelMovement();
    ClosePanel(society);
    contextOpen = false;
    hovered = 0;
    hoveredMaterial = 0;
    hoveredObject = Object::None;
}

void WorldInteraction::UpdateBanner(float dt, const PrototypeWorld& world)
{
    if (world.Indoors() || Modal() || contextOpen)
    {
        return;
    }
    const auto& society = world.Society();
    const auto position = society.Player().position;
    const int inside = society.TownAt(position);
    const bool safe = inside >= 0;
    const int town = safe ? inside : society.NearestTown(position);
    bannerAge += dt;
    if (bannerAge >= 3.f)
    {
        banner = Banner::None;
    }
    if ((town != bannerTown || safe != bannerSafe) && (banner == Banner::None || banner == Banner::Zone))
    {
        bannerTown = town;
        bannerSafe = safe;
        bannerAge = 0;
        banner = Banner::Zone;
    }
}

void WorldInteraction::Notice(std::wstring value)
{
    notice = std::move(value);
    noticeTime = 5;
}

void WorldInteraction::SelectOffer(int direction)
{
    if (talking)
    {
        if (targetObject == Object::None)
        {
            topic = (topic + (direction < 0 ? topicCount - 1 : 1)) % topicCount;
        }
        return;
    }
    if (trading)
    {
        offer = (offer + (direction < 0 ? OfferCount - 1 : direction > 0 ? 1 : 0)) % OfferCount;
        notice.clear();
    }
}

bool WorldInteraction::Key(unsigned char key, PrototypeWorld& world)
{
    if (talking)
    {
        if (key == 27)
        {
            ClosePanel(world.Society());
        }
        else if (targetObject != Object::None)
        {
            if (key == 13 || key == ' ')
            {
                AdvanceEncounter(world);
            }
        }
        else if (key == 9)
        {
            SelectOffer(1);
        }
        else if (key == 13 || key == ' ')
        {
            if (topic == 3)
            {
                QuestAction(world);
            }
            else
            {
                SelectTopic(topic, world.Society());
            }
        }
        return true;
    }
    if (world.Indoors())
    {
        if ((key == 'x' || key == 'X') && world.MayorLocked())
        {
            world.SetMayorLock(false);
            Notice(L"드론 락온 해제");
            return true;
        }
        return false;
    }
    if (!trading)
    {
        if (key == 'y' || key == 'Y')
        {
            auto& society = world.Society();
            const auto origin = society.Player().position;
            const int town = society.TownAt(origin);
            const WorldSociety::Person* merchant = nullptr;
            double nearest = 2400;
            for (const auto& person : society.People())
            {
                const auto distance = WorldSociety::Distance(origin, person.position);
                if (town >= 0 && person.job == WorldSociety::Job::Merchant && distance < nearest &&
                    society.CanTalk(person.id) && society.TownAt(person.position) == town)
                {
                    merchant = &person;
                    nearest = distance;
                }
            }
            CancelMovement();
            if (merchant)
            {
                target = merchant->id;
                incarnation = merchant->incarnation;
                targetObject = Object::None;
                action = NpcInteraction::Action::Trade;
                openingOffer = GrowthFirst + 1;
                StartAction(world);
            }
            else
            {
                Notice(L"드론 강화는 마을 상인과 거래합니다.");
            }
            return true;
        }
        if ((key == 'j' || key == 'J') && world.Quests().Data().orientation < 15 &&
            world.Quests().AdvanceOpening())
        {
            return true;
        }
        if (key == 'x' || key == 'X')
        {
            world.Society().ClearLock();
            Notice(L"드론 락온 해제 · 자동 공격 재개");
            return true;
        }
        return false;
    }
    if (key == 27)
    {
        ClosePanel(world.Society());
    }
    else if (key == 13 || key == ' ')
    {
        Exchange(world);
    }
    else if (key == 9)
    {
        SelectOffer(1);
    }
    return true;
}

void WorldInteraction::Exchange(PrototypeWorld& world)
{
    const auto person = Target(world.Society());
    if (!person || !Reachable(world))
    {
        ClosePanel(world.Society());
        Notice(L"상인과의 거래가 종료되었습니다.");
        return;
    }
    if (offer == MaterialOffer)
    {
        const auto quote = world.Society().ExchangeMaterials(target, materialGive, materialReceive);
        Notice(quote.available ? std::wstring(WorldSociety::MaterialName(materialReceive)) + L" × 1 교환 완료"
                               : quote.reason);
        return;
    }
    if (offer >= GrowthFirst)
    {
        auto& stats = world.Player()->Stats();
        auto& society = world.Society();
        const auto growth = static_cast<WorldSociety::GrowthOffer>(offer - GrowthFirst);
        const auto quote = society.BuyGrowth(target, growth, stats.level, stats.attackSpeed);
        if (!quote.trade.available)
        {
            Notice(quote.trade.reason);
            return;
        }
        if (growth == WorldSociety::GrowthOffer::Experience)
        {
            stats.AddExperience(quote.experience);
            society.Player().maxHealth = stats.MaxHealth();
            society.Player().health = stats.health;
            Notice(L"경험치 +" + std::to_wstring(quote.experience));
        }
        else
        {
            stats.weapon = society.Player().weapon;
            Notice(L"드론 강화 +" + std::to_wstring(quote.stage) + L" 완료");
        }
        return;
    }
    const auto quote = world.Society().InspectTrade(target, offer == 0);
    if (world.Society().Trade(target, offer == 0))
    {
        Notice(offer == 0 ? L"부품 1개를 구매했습니다." : L"부품 1개를 판매했습니다.");
    }
    else
    {
        Notice(quote.reason);
    }
}

bool WorldInteraction::Steer(float dt, PrototypeWorld& world, float& horizontal, float& vertical)
{
    noticeTime = (std::max)(0.0f, noticeTime - dt);
    if (talking && !encounterLines.empty())
    {
        dialogueTime += dt;
    }
    if (contextOpen)
    {
        const auto person = world.Society().FindPerson(menuTarget);
        if (menuObject != Object::None
                ? !world.Quests().ObjectInteractable(menuObject)
                : (!person || !world.Society().CanTalk(person->id) || person->incarnation != menuIncarnation))
        {
            contextOpen = false;
        }
    }
    if (Modal())
    {
        if (!Reachable(world))
        {
            ClosePanel(world.Society());
            Notice(L"대상과의 상호작용이 종료되었습니다.");
        }
        horizontal = vertical = 0;
        return true;
    }
    if (horizontal != 0 || vertical != 0)
    {
        CancelMovement();
    }
    if (!approaching)
    {
        return false;
    }
    horizontal = vertical = 0;
    const bool material = targetMaterial != 0;
    const auto drop = material ? world.Society().FindMaterial(targetMaterial) : nullptr;
    const bool object = targetObject != Object::None;
    const auto person = object || material ? nullptr : Target(world.Society());
    const auto destination = drop     ? drop->position
                             : object ? world.Quests().ObjectPosition(world.Society(), targetObject)
                                      : (person ? person->position : WorldSociety::Position{});
    approachTime += dt;
    const bool requiresTown = !material && NpcInteraction::Describe(action).requiresTown;
    if ((material ? !drop
         : object ? !world.Quests().ObjectInteractable(targetObject)
                  : !person) ||
        (requiresTown && world.Society().TownAt(destination) < 0) || approachTime > 45)
    {
        CancelMovement();
        Notice(L"대상에게 이동할 수 없어 상호작용을 취소했습니다.");
        return true;
    }
    if (material ? MaterialReachable(world, *drop) : Reachable(world))
    {
        StartAction(world);
        return true;
    }
    const auto clear = [&](WorldSociety::Position a, WorldSociety::Position b, double radius)
    {
        if (radius == 2 && requiresTown && world.Society().TownAt(a) != world.Society().TownAt(destination))
        {
            return false;
        }
        return world.CanTravel(a.x, a.y, b.x, b.y, radius);
    };
    replan -= dt;
    const WorldSociety::Position p{world.PlayerX(), world.PlayerY()};
    if (route.Status() == InteractionPath::State::Idle ||
        (route.Status() == InteractionPath::State::Ready && replan <= 0 &&
         WorldSociety::Distance(route.Target(), destination) > 40))
    {
        route.Begin(p, destination, clear);
        replan = .6f;
    }
    const auto oldStatus = route.Status();
    route.Advance(clear);
    if (oldStatus == InteractionPath::State::Searching && route.Status() == InteractionPath::State::Ready)
    {
        waypoint = 0;
        const auto& ready = route.Points();
        for (size_t i = ready.size(); i > 0; --i)
        {
            if (clear(p, ready[i - 1], 8))
            {
                waypoint = i - 1;
                break;
            }
        }
    }
    if (route.Status() == InteractionPath::State::Failed)
    {
        CancelMovement();
        Notice(L"대상에게 접근할 경로를 찾지 못했습니다.");
        return true;
    }
    const auto& points = route.Points();
    while (waypoint < points.size() && WorldSociety::Distance(p, points[waypoint]) < 2)
    {
        ++waypoint;
    }
    if (waypoint >= points.size())
    {
        if (route.Status() == InteractionPath::State::Ready)
        {
            route.Begin(p, destination, clear);
            replan = .6f;
        }
        return true;
    }
    if (!clear(p, points[waypoint], 8))
    {
        if (route.Status() != InteractionPath::State::Searching)
        {
            route.Begin(p, destination, clear);
        }
        return true;
    }
    const double dx = points[waypoint].x - p.x, dy = points[waypoint].y - p.y;
    const double length = std::hypot(dx, dy);
    const double travel = (std::max)(PlayerActor::WalkSpeed * dt, length);
    if (travel > 0)
    {
        horizontal = static_cast<float>((dx - dy) * .5 / travel);
        vertical = static_cast<float>((dx + dy) * .5 / travel);
    }
    return true;
}

bool WorldInteraction::Trading() const
{
    return trading;
}

bool WorldInteraction::Modal() const
{
    return trading || talking;
}

bool WorldInteraction::PointerRay(const PrototypeWorld& world, int width, int height, double& x,
                                  double& y) const
{
    if (world.Indoors() || !inside || Modal() ||
        (contextOpen && Contains(ContextPanel(menuX, menuY, width, height), pointerX, pointerY)))
    {
        return false;
    }
    const auto ray = InteractionGeometry::GroundRay(pointerX, pointerY, world.CameraX(), world.CameraY(),
                                                    world.Scale(), width, height);
    x = ray.x;
    y = ray.y;
    return true;
}

bool WorldInteraction::StoryDialogue() const
{
    return talking && !encounterLines.empty() && targetObject != Object::MemorialMayor;
}

size_t WorldInteraction::VisibleDialogueCharacters() const
{
    const size_t length = std::wcslen(encounterLines[dialogueLine].text);
    return static_cast<size_t>(
        (std::min)(static_cast<float>(length), dialogueTime * DialogueCharactersPerSecond));
}

void WorldInteraction::AdvanceEncounter(PrototypeWorld& world)
{
    if (encounterLines.empty())
    {
        return;
    }
    const size_t length = std::wcslen(encounterLines[dialogueLine].text);
    if (VisibleDialogueCharacters() < length)
    {
        dialogueTime = (length + 1) / DialogueCharactersPerSecond;
        return;
    }
    if (dialogueLine + 1 < encounterLines.size())
    {
        ++dialogueLine;
        dialogueTime = 0;
        return;
    }
    if (targetObject == Object::MemorialMayor)
    {
        ClosePanel(world.Society());
        return;
    }
    ConfirmEncounter(world);
}

void WorldInteraction::ConfirmEncounter(PrototypeWorld& world)
{
    if (!Reachable(world))
    {
        return;
    }
    auto& journal = world.Quests();
    const bool confirmed = world.Indoors()
                               ? journal.UseInteriorObject(world.Society(), world.CurrentArea(), targetObject,
                                                           {world.PlayerX(), world.PlayerY()}, true)
                               : journal.AdvanceStory(world.Society(), targetObject, true);
    if (confirmed)
    {
        ClosePanel(world.Society());
        if (world.MayorFightActive())
        {
            world.BeginMayorEntrance();
        }
        else
        {
            Notice(world.Quests().Message());
        }
    }
}

void WorldInteraction::QuestAction(PrototypeWorld& world)
{
    if (!talking || !world.Quests().IsClient(target) || !Target(world.Society()) || !Reachable(world))
    {
        return;
    }
    topic = 3;
    auto& journal = world.Quests();
    if (journal.Data().phase == QuestJournal::Phase::Available)
    {
        if (!questPresented)
        {
            dialogueText = journal.Details(world.Society());
            questPresented = true;
            return;
        }
        if (journal.Accept(world.Society(), target, true))
        {
            banner = Banner::Accepted;
            bannerAge = noticeTime = 0;
        }
        else
        {
            Notice(journal.Message());
        }
        dialogueText = journal.Message();
    }
    else if (journal.Data().phase == QuestJournal::Phase::Report && world.Player())
    {
        if (journal.Report(world.Society(), world.Player()->Stats(), target, true))
        {
            banner = Banner::Completed;
            bannerAge = noticeTime = 0;
        }
        else
        {
            Notice(journal.Message());
        }
        dialogueText = journal.Message();
    }
    else
    {
        dialogueText = journal.Details(world.Society());
    }
}

void WorldInteraction::SelectTopic(int selected, const WorldSociety& society)
{
    if (!talking || !Target(society) || selected < 0 || selected >= 3)
    {
        return;
    }
    topic = selected;
    dialogueText = NpcInteraction::Reply(society, target, topic);
}
