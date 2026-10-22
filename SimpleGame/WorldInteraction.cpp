#include "stdafx.h"
#include "WorldInteraction.h"
#include "InteractionGeometry.h"
#include "PrototypeWorld.h"
#include "PlayerActor.h"
#include "EnvironmentActors.h"
#include <algorithm>
#include <cmath>
#include <utility>

void WorldInteraction::Reset()
{
    route.Reset();
    hovered = menuTarget = target = incarnation = menuIncarnation = 0;
    inside = contextOpen = approaching = trading = false;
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
    contextOpen = false;
}

WorldInteraction::Panel WorldInteraction::ContextPanel(int x, int y, int width, int height)
{
    const int w = (std::max)(1, (std::min)(280, width - 16));
    const int h = (std::max)(1, (std::min)(96, height - 16));
    return {(std::max)(8, (std::min)(x, width - w - 8)), (std::max)(8, (std::min)(y, height - h - 8)), w, h};
}

bool WorldInteraction::Contains(const Panel& panel, int x, int y)
{
    return x >= panel.x && y >= panel.y && x < panel.x + panel.width && y < panel.y + panel.height;
}

std::uint64_t WorldInteraction::Pick(const PrototypeWorld& world, int width, int height) const
{
    using namespace InteractionGeometry;
    const auto ray =
        GroundRay(pointerX, pointerY, world.CameraX(), world.CameraY(), world.Scale(), width, height);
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
    if (!hit || (hit->job != WorldSociety::Job::Merchant && !world.Society().CanAttack(hit->id)))
    {
        return 0;
    }
    const auto player = world.Society().Player().position;
    for (const auto building : world.Scene().Query<BuildingActor>())
    {
        const auto p = building->WorldPosition();
        double depth = 0;
        if (!RayBox(ray, p.x, p.y, p.z, p.x + building->Width(), p.y + building->Depth(),
                    p.z + building->Height(), depth) ||
            depth <= nearest)
        {
            continue;
        }
        bool revealed = false;
        for (double z : {6.0, 18.0, 32.0})
        {
            const double entry = (std::max)({p.x - player.x, p.y - player.y, p.z - z, 0.0});
            const double exit =
                (std::min)({p.x + building->Width() - player.x, p.y + building->Depth() - player.y,
                            p.z + building->Height() - z});
            revealed = revealed || exit >= entry;
        }
        if (!revealed)
        {
            return 0;
        }
    }
    return hit->id;
}

void WorldInteraction::RefreshHover(const PrototypeWorld& world, int width, int height)
{
    hovered =
        inside && !trading &&
                !(contextOpen && Contains(ContextPanel(menuX, menuY, width, height), pointerX, pointerY))
            ? Pick(world, width, height)
            : 0;
}

void WorldInteraction::Click(bool right, int x, int y, PrototypeWorld& world, int width, int height)
{
    Pointer(x, y, world, width, height);
    if (trading)
    {
        if (right)
        {
            return;
        }
        const auto p = InteractionGeometry::Canvas(width, height).Local(x, y);
        if (InteractionGeometry::Close.Contains(p.x, p.y))
        {
            CloseTrade(world.Society());
        }
        else if (InteractionGeometry::Offer(0).Contains(p.x, p.y))
        {
            offer = 0;
            notice.clear();
        }
        else if (InteractionGeometry::Offer(1).Contains(p.x, p.y))
        {
            offer = 1;
            notice.clear();
        }
        else if (InteractionGeometry::Exchange.Contains(p.x, p.y))
        {
            Exchange(world);
        }
        return;
    }
    if (contextOpen)
    {
        const auto panel = ContextPanel(menuX, menuY, width, height);
        if (Contains(panel, x, y))
        {
            if (!right && y >= panel.y + 42 && y < panel.y + panel.height - 8)
            {
                target = menuTarget;
                incarnation = menuIncarnation;
                contextOpen = false;
                StartTrade(world);
            }
            return;
        }
    }
    contextOpen = false;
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
    if (right && person && person->job == WorldSociety::Job::Merchant)
    {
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
    return person && person->alive && person->job == WorldSociety::Job::Merchant &&
                   person->incarnation == incarnation
               ? person
               : nullptr;
}

bool WorldInteraction::Reachable(const PrototypeWorld& world, const WorldSociety::Person& person) const
{
    const int town = world.Society().TownAt(person.position);
    return town >= 0 && world.Society().TownAt(world.Society().Player().position) == town &&
           WorldSociety::Distance(world.Society().Player().position, person.position) <=
               WorldSociety::TradeRange &&
           world.CanTravel(world.PlayerX(), world.PlayerY(), person.position.x, person.position.y, 2);
}

void WorldInteraction::StartTrade(PrototypeWorld& world)
{
    CancelMovement();
    const auto person = Target(world.Society());
    if (!person)
    {
        Notice(L"거래 대상을 찾을 수 없습니다.");
        return;
    }
    if (world.Society().TownAt(person->position) < 0)
    {
        Notice(L"마을에 있는 상인과 거래할 수 있습니다.");
        return;
    }
    if (Reachable(world, *person))
    {
        if (world.Society().TownAt(person->position) < 0 ||
            world.Society().TownAt(person->position) !=
                world.Society().TownAt(world.Society().Player().position))
        {
            Notice(L"같은 마을 안에서 거래할 수 있습니다.");
            return;
        }
        trading = true;
        offer = 0;
        hovered = 0;
        notice.clear();
        world.Society().HoldTrader(target);
        return;
    }
    approaching = true;
    approachTime = 0;
    replan = 0;
    Notice(L"상인에게 이동 중 · WASD/방향키 입력으로 취소");
}

void WorldInteraction::CancelMovement()
{
    if (approaching)
    {
        Notice(L"이동과 대기 중인 거래를 취소했습니다.");
    }
    approaching = false;
    contextOpen = false;
    route.Reset();
    waypoint = 0;
}

void WorldInteraction::CloseTrade(WorldSociety& society)
{
    trading = false;
    society.HoldTrader(0);
    target = 0;
}

void WorldInteraction::Suspend(WorldSociety& society)
{
    CancelMovement();
    CloseTrade(society);
    contextOpen = false;
    hovered = 0;
}

void WorldInteraction::Notice(std::wstring value)
{
    notice = std::move(value);
    noticeTime = 5;
}

void WorldInteraction::SelectOffer(int direction)
{
    if (trading)
    {
        offer = (offer + (direction == 0 ? 0 : 1)) % 2;
        notice.clear();
    }
}

bool WorldInteraction::Key(unsigned char key, PrototypeWorld& world)
{
    if (!trading)
    {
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
        CloseTrade(world.Society());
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
    if (!person || !Reachable(world, *person))
    {
        CloseTrade(world.Society());
        Notice(L"상인과의 거래가 종료되었습니다.");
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
    if (contextOpen)
    {
        const auto person = world.Society().FindPerson(menuTarget);
        if (!person || !person->alive || person->job != WorldSociety::Job::Merchant ||
            person->incarnation != menuIncarnation)
        {
            contextOpen = false;
        }
    }
    if (trading)
    {
        const auto person = Target(world.Society());
        if (!person || !Reachable(world, *person) || world.Society().TownAt(person->position) < 0 ||
            world.Society().TownAt(person->position) !=
                world.Society().TownAt(world.Society().Player().position))
        {
            CloseTrade(world.Society());
            Notice(L"상인과의 거래가 종료되었습니다.");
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
    const auto person = Target(world.Society());
    approachTime += dt;
    if (!person || world.Society().TownAt(person->position) < 0 || approachTime > 45)
    {
        CancelMovement();
        Notice(L"상인에게 이동할 수 없어 거래를 취소했습니다.");
        return true;
    }
    if (Reachable(world, *person))
    {
        StartTrade(world);
        return true;
    }
    const auto clear = [&](WorldSociety::Position a, WorldSociety::Position b, double radius)
    {
        if (radius == 2 && world.Society().TownAt(a) != world.Society().TownAt(person->position))
        {
            return false;
        }
        return world.CanTravel(a.x, a.y, b.x, b.y, radius);
    };
    replan -= dt;
    if (route.Status() == InteractionPath::State::Idle ||
        (route.Status() == InteractionPath::State::Ready && replan <= 0 &&
         WorldSociety::Distance(route.Target(), person->position) > 40))
    {
        route.Begin(world.Society().Player().position, person->position, clear);
        replan = .6f;
    }
    const auto oldStatus = route.Status();
    route.Advance(clear);
    if (oldStatus == InteractionPath::State::Searching && route.Status() == InteractionPath::State::Ready)
    {
        waypoint = 0;
        const auto current = world.Society().Player().position;
        const auto& ready = route.Points();
        for (size_t i = ready.size(); i > 0; --i)
        {
            if (clear(current, ready[i - 1], 8))
            {
                waypoint = i - 1;
                break;
            }
        }
    }
    if (route.Status() == InteractionPath::State::Failed)
    {
        CancelMovement();
        Notice(L"상인에게 접근할 경로를 찾지 못했습니다.");
        return true;
    }
    const auto& points = route.Points();
    const auto p = world.Society().Player().position;
    while (waypoint < points.size() && WorldSociety::Distance(p, points[waypoint]) < 2)
    {
        ++waypoint;
    }
    if (waypoint >= points.size())
    {
        if (route.Status() == InteractionPath::State::Ready)
        {
            route.Begin(p, person->position, clear);
            replan = .6f;
        }
        return true;
    }
    if (!clear(p, points[waypoint], 8))
    {
        if (route.Status() != InteractionPath::State::Searching)
        {
            route.Begin(p, person->position, clear);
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
