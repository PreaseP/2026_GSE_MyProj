// User-run CPU checks; no window, OpenGL context, or gameplay save directory is used.
#include "WorldSociety.h"
#include "InteractionPath.h"
#include "InteractionGeometry.h"
#include "NpcInteraction.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <algorithm>

namespace
{
    using Position = WorldSociety::Position;

    void CheckGuide()
    {
        const InteractionGeometry::Point player{640, 380};
        const auto near = InteractionGeometry::QuestGuide(player, 10, 10);
        const auto far = InteractionGeometry::QuestGuide(player, 1000, 1000);
        assert(near.visible && far.visible && near.size > far.size && far.size > 6 && near.size < 22);
        // (+x,+y) points down; (+x,-y) points right in this isometric view.
        assert(near.vertices[0].y > player.y && near.vertices[0].x == player.x);
        const auto right = InteractionGeometry::QuestGuide(player, 100, -100);
        const auto left = InteractionGeometry::QuestGuide(player, -100, 100);
        const auto up = InteractionGeometry::QuestGuide(player, -100, -100);
        assert(right.vertices[0].x > player.x && right.vertices[0].y == player.y);
        assert(left.vertices[0].x < player.x && up.vertices[0].y < player.y);
        const auto shifted = InteractionGeometry::QuestGuide({20, 40}, 1000, 1000);
        assert(shifted.size == far.size); // Screen placement/zoom cannot alter remaining world distance.
        assert(!InteractionGeometry::QuestGuide(player, 0, 0).visible);
        assert(!InteractionGeometry::QuestGuide(player, std::numeric_limits<double>::infinity(), 0).visible);
    }

    void CheckBehavior()
    {
        using namespace NpcBehavior;
        State state;
        state.waiting = true;
        state.remaining = 1;
        assert(Tick(state, 2, .1f, false, false, false) == Decision::Idle);
        const auto remaining = state.remaining;
        assert(Tick(state, 2, .1f, false, true, true) == Decision::Interact);
        assert(state.remaining == remaining);
        assert(Tick(state, 2, .1f, true, true, false) == Decision::Task); // Danger interrupts interaction.
        assert(Tick(state, 2, .1f, false, false, true) == Decision::Task);
        assert(state.remaining == remaining);
        assert(Tick(state, 2, .1f, false, false, false) == Decision::Idle);
        assert(state.remaining < remaining); // A completed stop does not repeatedly restart spacing.
        assert(Tick(state, 2, .1f, false, true, false) == Decision::Interact);
        assert(Tick(state, 2, .1f, true, false, false) == Decision::Task);
        state.waiting = false;
        state.remaining = 1;
        assert(Tick(state, 2, .1f, false, false, false) == Decision::Wander);
        assert(state.remaining < 1); // Nearby NPCs cannot steal an in-progress movement tick.
        assert(Tick(state, 2, .1f, false, false, true) == Decision::Task);
        int moves = 0;
        for (unsigned roll = 0; roll < 100; ++roll)
        {
            moves += MoveForCrowdRoll(roll);
        }
        assert(moves == 80 && !MoveForCrowdRoll(19) && MoveForCrowdRoll(20));
        BeginCrowd(state, false, 3);
        for (int tick = 0; tick < 29; ++tick)
        {
            assert(Tick(state, 2, .1f, false, false, false) == Decision::Idle);
        }
        assert(state.settleTime > 0 && state.settleTime < .11f);
        for (int tick = 0; tick < 3; ++tick)
        {
            Tick(state, 2, .1f, false, false, false);
        }
        assert(state.settleTime == 0 && state.active == Decision::Wander);
        BeginCrowd(state, true, 5, 3, 4);
        for (int tick = 0; tick < 49; ++tick)
        {
            assert(Tick(state, 2, .1f, false, false, false) == Decision::Separate);
        }
        assert(state.settleTime > 0 && std::abs(state.crowdX - .6f) < .001f &&
               std::abs(state.crowdY - .8f) < .001f);
        for (int tick = 0; tick < 3; ++tick)
        {
            Tick(state, 2, .1f, false, false, false);
        }
        assert(state.active == Decision::Idle && state.settleTime == 0 && state.crowdCooldown > 0);
        BeginCrowd(state, true, 2, 1, 0);
        assert(Tick(state, 2, .1f, false, true, false) == Decision::Interact && state.settleTime == 0);
        Arrive(state, 2);
        assert(state.active == Decision::Idle && state.remaining >= 3 && state.remaining <= 5);

        WorldSociety society;
        society.Reset(123);
        // Isolate the waiting fixture from the separate crowd-avoidance checks below.
        for (const auto& person : society.People())
        {
            if (person.id != 2 && person.job != WorldSociety::Job::Player)
            {
                const_cast<WorldSociety::Person&>(person).position = {10000.0 + person.id * 100, 10000};
            }
        }
        auto& resident = const_cast<WorldSociety::Person&>(*society.FindPerson(2));
        resident.position = resident.previousPosition = {32, 32};
        resident.destination = {300, 32};
        resident.activity = WorldSociety::Activity::Travel;
        resident.actionTime = resident.migrationCooldown = 1000;
        resident.behavior.waiting = true;
        resident.behavior.remaining = 2;
        society.Player().position = resident.position;
        const auto origin = resident.position;
        for (int tick = 0; tick < 15; ++tick)
        {
            society.Update(.1f);
        }
        assert(WorldSociety::Distance(origin, resident.position) == 0);
        for (int tick = 0; tick < 10; ++tick)
        {
            society.Update(.1f);
        }
        assert(WorldSociety::Distance(origin, resident.position) > 0);
        const auto panelOrigin = resident.position;
        society.Player().position = panelOrigin;
        society.HoldConversation(resident.id); // Only opening the actual dialogue acquires this hold.
        for (int tick = 0; tick < 30; ++tick)
        {
            society.Update(.1f);
        }
        assert(resident.behavior.active == Decision::Interact);
        assert(WorldSociety::Distance(panelOrigin, resident.position) == 0);
        society.HoldConversation(0);
        for (int tick = 0; tick < 30; ++tick)
        {
            society.Update(.1f);
        }
        assert(WorldSociety::Distance(panelOrigin, resident.position) > 0);
        // A panel hold cannot freeze a target after the player moves out of interaction range.
        society.Player().position = {10000, 10000};
        society.HoldConversation(resident.id);
        society.Update(.1f);
        assert(resident.behavior.active != Decision::Interact);
    }

    void CheckSeparation()
    {
        using Decision = NpcBehavior::Decision;
        WorldSociety society;
        society.Reset(123);
        for (const auto& value : society.People())
        {
            auto& person = const_cast<WorldSociety::Person&>(value);
            person.position = person.destination = {10000.0 + person.id * 100, 10000};
            person.activity = WorldSociety::Activity::Travel;
            person.actionTime = person.migrationCooldown = 1000;
            person.behavior.waiting = true;
            person.behavior.remaining = 5;
        }
        auto& first = const_cast<WorldSociety::Person&>(*society.FindPerson(2));
        auto& second = const_cast<WorldSociety::Person&>(*society.FindPerson(3));
        second.job = WorldSociety::Job::Courier;
        first.position = second.position = {32, 32};
        first.destination = second.destination = {300, 32};
        NpcBehavior::BeginCrowd(first.behavior, true, 2, -1, 0);
        NpcBehavior::BeginCrowd(second.behavior, true, 2, 1, 0);
        society.Update(.1f);
        assert(first.behavior.active == Decision::Separate && second.behavior.active == Decision::Separate);
        const auto gap = WorldSociety::Distance(first.position, second.position);
        assert(gap > 0 && gap <= 7.20001); // Exact overlap resolves smoothly, including a courier.
        assert(first.behavior.remaining == 3 && second.behavior.remaining == 3);
        const auto stopped = first.position;
        society.Update(0);
        assert(WorldSociety::Distance(stopped, first.position) == 0);
        first.position = {32, 32};
        second.position = {40, 32};
        society.Player().position = first.position;
        society.HoldConversation(first.id);
        society.Update(.1f);
        assert(first.behavior.active == Decision::Interact);
        assert(WorldSociety::Distance(first.position, {32, 32}) == 0);
        assert(WorldSociety::Distance(first.position, second.position) > 8);
        society.HoldConversation(0);
        second.position = {1000, 32};
        society.Update(.1f);
        assert(first.behavior.active == Decision::Idle && first.behavior.settleTime == 0);
        society.Update(.1f);
        assert(first.behavior.remaining < 3);
        // A blocked escape direction must not push residents into the building lot.
        first.position = {140, 78};
        second.position = {140, 72};
        NpcBehavior::BeginCrowd(first.behavior, true, 2, 0, 1);
        NpcBehavior::BeginCrowd(second.behavior, true, 2, 0, -1);
        society.Update(.1f);
        assert(first.position.y <= 78 && first.position.y >= -14);
        assert(WorldSociety::Distance(first.position, {140, 78}) <= 3.60001);
        // Normal wandering and delivery/home routes advance before any stop-time spacing.
        first.position = {32, 32};
        second.position = {40, 32};
        first.destination = {300, 32};
        first.homeTimer = 20;
        first.behavior = {};
        first.behavior.remaining = 3;
        second.activity = WorldSociety::Activity::Home;
        society.Update(.1f);
        assert(first.behavior.active == Decision::Wander);
        assert(first.position.x > 32 && first.behavior.remaining < 3);
        assert(second.behavior.active == Decision::Task);
        assert(WorldSociety::Distance(second.position, {40, 32}) > 0);
    }

    void CheckNoParking()
    {
        WorldSociety society;
        society.Reset(123);
        for (const auto& value : society.People())
        {
            auto& person = const_cast<WorldSociety::Person&>(value);
            person.position = person.destination = {10000.0 + person.id * 100, 10000};
            person.actionTime = person.migrationCooldown = 1000;
        }
        auto& hunter = const_cast<WorldSociety::Person&>(*society.FindPerson(2));
        hunter.position = {1152, 32};
        hunter.homeTimer = 20;
        hunter.actionTime = 0;
        hunter.behavior.remaining = 6;
        society.Update(.1f);
        hunter.position = hunter.destination;
        hunter.movement.initialized = false; // Fixture teleport, not a navigation step.
        hunter.actionTime = 1000;
        const auto arrived = hunter.position;
        society.Update(.1f);
        assert(hunter.behavior.waiting && hunter.actionTime == 0);
        society.Update(.1f);
        assert(WorldSociety::Distance(arrived, hunter.destination) > 8);
        for (int tick = 0; tick < 120; ++tick)
        {
            society.Update(.1f);
        }
        assert(WorldSociety::Distance(arrived, hunter.position) > 8);

        auto& first = const_cast<WorldSociety::Person&>(*society.FindPerson(12));
        auto& second = const_cast<WorldSociety::Person&>(*society.FindPerson(13));
        first.position = second.position = {32, 32};
        for (auto* person : {&first, &second})
        {
            person->homeTimer = 20;
            person->actionTime = 0;
            person->behavior = {};
            person->behavior.remaining = 6;
            person->behavior.crowdCooldown = 3;
        }
        society.Update(.1f);
        assert(WorldSociety::Distance(first.destination, second.destination) >= 32);
        assert(society.TownAt(first.destination) == 0 && society.TownAt(second.destination) == 0);
    }

    void CheckWorkMovement()
    {
        using Job = WorldSociety::Job;
        using Activity = WorldSociety::Activity;
        WorldSociety society;
        society.Reset(123);
        for (const auto& value : society.People())
        {
            auto& person = const_cast<WorldSociety::Person&>(value);
            person.position = person.destination = {10000.0 + person.id * 100, 10000};
            person.actionTime = person.migrationCooldown = 1000;
        }
        auto& hunter = const_cast<WorldSociety::Person&>(*society.FindPerson(2));
        hunter.position = {32, 32};
        hunter.actionTime = 0;
        hunter.homeTimer = 20;
        hunter.behavior.waiting = true;
        hunter.behavior.remaining = 5;
        society.Update(.1f);
        const auto huntGoal = hunter.destination;
        assert(hunter.activity == Activity::Hunt && hunter.movement.task);
        // Work travel ignores the ordinary idle timer and never follows changing wander cycles.
        for (int tick = 0; tick < 100; ++tick)
        {
            const auto previous = hunter.position;
            ++hunter.behavior.cycle;
            society.Update(.1f);
            assert(WorldSociety::Distance(hunter.destination, huntGoal) == 0);
            const auto moved = WorldSociety::Distance(previous, hunter.position);
            assert(moved > 0 && moved <= 6.00001);
            assert(hunter.behavior.active == NpcBehavior::Decision::Task);
        }
        auto& merchant = const_cast<WorldSociety::Person&>(*society.FindPerson(12));
        assert(merchant.job == Job::Merchant);
        merchant.position = {32, 32};
        merchant.market = 1;
        merchant.actionTime = 0;
        merchant.homeTimer = 20;
        merchant.behavior.waiting = true;
        merchant.behavior.remaining = 5;
        society.Update(.1f);
        const auto market = merchant.destination;
        assert(merchant.activity == Activity::Trade && merchant.movement.task);
        society.Player().position = merchant.position;
        society.HoldTrader(merchant.id);
        const auto held = merchant.position;
        for (int tick = 0; tick < 50; ++tick)
        {
            society.Update(.1f);
        }
        assert(WorldSociety::Distance(held, merchant.position) == 0);
        assert(merchant.movement.recoveries == 0 && merchant.movement.stalled == 0);
        assert(WorldSociety::Distance(market, merchant.destination) == 0);
        society.HoldTrader(0);
        for (int tick = 0; tick < 100; ++tick)
        {
            const auto previous = merchant.position;
            society.Update(.1f);
            assert(WorldSociety::Distance(market, merchant.destination) == 0);
            assert(WorldSociety::Distance(previous, merchant.position) > 0);
        }
        // Inject an exhausted stale route away from its destination: retry after three movement seconds.
        auto& route = merchant.movement;
        route.initialized = true;
        route.target = market;
        route.progress = route.origin = merchant.position;
        route.stage = 4;
        route.stalled = 2.95f;
        const auto axis = route.horizontalFirst;
        const auto previous = merchant.position;
        society.Update(.1f);
        assert(route.recoveries == 1 && route.horizontalFirst != axis && route.stalled == 0);
        assert(WorldSociety::Distance(previous, merchant.position) > 0);
        assert(WorldSociety::Distance(market, merchant.destination) == 0);
        // A genuine emergency may replace an unfinished task; recovery cannot cancel rest.
        merchant.health = merchant.maxHealth * .4f;
        merchant.actionTime = 0;
        society.Update(.1f);
        assert(merchant.activity == Activity::Rest);
        assert(WorldSociety::Distance(merchant.destination, society.HomePosition(merchant)) == 0);
        merchant.health = merchant.maxHealth * .6f;
        merchant.actionTime = 0;
        society.Update(.1f);
        assert(merchant.activity == Activity::Rest); // Recovery hysteresis, not 45% oscillation.
        // A short trip along one street must not first backtrack to a grid intersection.
        merchant.position = merchant.destination = {10000, 10000}; // Isolate this route-only fixture.
        merchant.movement = {};
        hunter.activity = Activity::Travel;
        hunter.position = {500, 32};
        hunter.destination = {540, 32};
        hunter.actionTime = 1000;
        hunter.homeTimer = 20;
        hunter.behavior = {};
        hunter.behavior.remaining = 6;
        hunter.movement = {};
        society.Update(.1f);
        assert(hunter.position.x > 500 && hunter.position.y == 32);
        // Arriving at an off-center home must not start an extra intersection round trip.
        hunter.activity = Activity::Home;
        hunter.position = hunter.destination = society.HomePosition(hunter);
        hunter.movement = {};
        const auto home = hunter.position;
        for (int tick = 0; tick < 20; ++tick)
        {
            society.Update(.1f);
        }
        assert(WorldSociety::Distance(home, hunter.position) == 0);
    }

    void CheckWalkingCrowd()
    {
        using Activity = WorldSociety::Activity;
        WorldSociety society;
        society.Reset(123);
        for (const auto& value : society.People())
        {
            auto& person = const_cast<WorldSociety::Person&>(value);
            person.position = person.destination = {10000.0 + person.id * 100, 10000};
            person.actionTime = person.migrationCooldown = 1000;
        }
        const Position goal{2720, 32};
        std::vector<WorldSociety::Person*> group;
        for (std::uint64_t id = 2; id <= 7; ++id)
        {
            auto& person = const_cast<WorldSociety::Person&>(*society.FindPerson(id));
            person.position = {32, 32};
            person.destination = goal;
            person.activity = Activity::Trade;
            person.homeTimer = 20;
            person.behavior.waiting = true;
            person.behavior.remaining = 5;
            person.movement.task = true;
            group.push_back(&person);
        }
        const auto street = [](Position p)
        {
            const double x = 32 + std::round((p.x - 32) / 384) * 384;
            const double y = 32 + std::round((p.y - 32) / 384) * 384;
            return std::abs(p.x - x) <= 46.00001 || std::abs(p.y - y) <= 46.00001;
        };
        // Same job, destination, start and idle timer: movement itself must spread the group.
        for (int tick = 0; tick < 120; ++tick)
        {
            std::vector<Position> previous;
            for (const auto* person : group)
            {
                previous.push_back(person->position);
            }
            society.Update(.1f);
            for (size_t i = 0; i < group.size(); ++i)
            {
                const auto& person = *group[i];
                assert(person.behavior.active == NpcBehavior::Decision::Task);
                assert(WorldSociety::Distance(person.destination, goal) == 0);
                assert(WorldSociety::Distance(previous[i], person.position) <= 6.00001);
                assert(street(person.position));
            }
        }
        double minY = group[0]->position.y, maxY = minY;
        for (size_t i = 0; i < group.size(); ++i)
        {
            assert(group[i]->position.x > 100);
            minY = (std::min)(minY, group[i]->position.y);
            maxY = (std::max)(maxY, group[i]->position.y);
            for (size_t j = i + 1; j < group.size(); ++j)
            {
                assert(WorldSociety::Distance(group[i]->position, group[j]->position) > 10);
            }
        }
        assert(maxY - minY > 24);
        // Avoidance is self-movement: nearby walkers must not push an open dialogue target.
        const auto held = group[0]->position;
        const auto moving = group[1]->position;
        society.Player().position = held;
        society.HoldConversation(group[0]->id);
        for (int tick = 0; tick < 30; ++tick)
        {
            society.Update(.1f);
        }
        assert(WorldSociety::Distance(held, group[0]->position) == 0);
        assert(WorldSociety::Distance(moving, group[1]->position) > 10);
        society.HoldConversation(0);
        // Opposing traffic must eventually reach both ends rather than endlessly sidestepping.
        for (size_t i = 2; i < group.size(); ++i)
        {
            group[i]->position = group[i]->destination = {20000.0 + i * 100, 10000};
            group[i]->movement = {};
        }
        const Position starts[] = {{32, 32}, {212, 32}};
        for (size_t i = 0; i < 2; ++i)
        {
            auto& person = *group[i];
            person.position = starts[i];
            person.destination = starts[1 - i];
            person.movement = {};
            person.movement.task = true;
            person.actionTime = 1000;
        }
        bool arrived[2] = {false, false};
        for (int tick = 0; tick < 200 && !(arrived[0] && arrived[1]); ++tick)
        {
            society.Update(.1f);
            for (size_t i = 0; i < 2; ++i)
            {
                arrived[i] = arrived[i] || WorldSociety::Distance(group[i]->position, starts[1 - i]) <= 8;
                assert(street(group[i]->position));
            }
        }
        assert(arrived[0] && arrived[1]);

        // Sharing a nearby combat target must not pin several human NPCs at exactly the same point.
        society.Reset(123);
        WorldSociety::Person* machine = nullptr;
        for (const auto& value : society.People())
        {
            auto& person = const_cast<WorldSociety::Person&>(value);
            person.position = person.destination = {10000.0 + person.id * 100, 10000};
            person.actionTime = person.migrationCooldown = 1000;
            if (!machine && person.job == WorldSociety::Job::Machine)
            {
                machine = &person;
            }
        }
        assert(machine);
        const auto ground = society.HuntingGround(0);
        machine->position = machine->destination = {ground.x + 60, ground.y};
        machine->health = machine->maxHealth = 1000;
        group.clear();
        for (std::uint64_t id = 2; id <= 4; ++id)
        {
            auto& person = const_cast<WorldSociety::Person&>(*society.FindPerson(id));
            person.position = ground;
            person.activity = Activity::Hunt;
            person.health = person.maxHealth = 1000;
            group.push_back(&person);
        }
        for (int tick = 0; tick < 50; ++tick)
        {
            society.Update(.1f);
        }
        assert(machine->health < machine->maxHealth);
        for (size_t i = 0; i < group.size(); ++i)
        {
            assert(street(group[i]->position));
            for (size_t j = i + 1; j < group.size(); ++j)
            {
                assert(WorldSociety::Distance(group[i]->position, group[j]->position) > 10);
            }
        }
    }

    void CheckProjection()
    {
        for (int width : {640, 1280, 1920})
        {
            for (double zoom : {.65, 1.15, 1.8})
            {
                const auto screen = InteractionGeometry::Project(1000123.75, -2000077.25, 0, 1000000,
                                                                 -2000000, zoom, width, 800);
                const auto world =
                    InteractionGeometry::GroundRay(screen.x, screen.y, 1000000, -2000000, zoom, width, 800);
                assert(std::abs(world.x - 1000123.75) < 1e-8);
                assert(std::abs(world.y + 2000077.25) < 1e-8);
                const InteractionGeometry::Canvas canvas(width, 800);
                const auto close = canvas.Local(static_cast<int>(canvas.left + 1070 * canvas.scale),
                                                static_cast<int>(canvas.top + 125 * canvas.scale));
                assert(InteractionGeometry::Close.Contains(close.x, close.y));
                assert(!InteractionGeometry::Exchange.Contains(close.x, close.y));
            }
        }
        double body = 0, building = 0;
        assert(InteractionGeometry::RayBox({0, 0}, -10, -8, 0, 10, 8, 40, body));
        assert(InteractionGeometry::RayBox({0, 0}, 5, 5, 0, 25, 25, 60, building));
        assert(building > body);
        assert(!InteractionGeometry::RayBox({100, -100}, -10, -8, 0, 10, 8, 40, body));
    }

    bool StreetClear(Position a, Position b, double radius)
    {
        const int samples = static_cast<int>(std::ceil(WorldSociety::Distance(a, b) / 2)) + 1;
        for (int i = 0; i <= samples; ++i)
        {
            const double x = a.x + (b.x - a.x) * i / samples;
            const double y = a.y + (b.y - a.y) * i / samples;
            if (x >= 110 - radius && x <= 170 + radius && y >= -120 - radius && y <= 120 + radius)
            {
                return false;
            }
        }
        return true;
    }

    void Finish(InteractionPath& path, const InteractionPath::Clear& clear)
    {
        for (int frame = 0; path.Status() == InteractionPath::State::Searching && frame < 10000; ++frame)
        {
            path.Advance(clear);
        }
    }

    void CheckPath()
    {
        const Position start{0, 0}, goal{320, 0};
        assert(!StreetClear(start, goal, 8));
        InteractionPath path;
        path.Begin(start, goal, StreetClear);
        Finish(path, StreetClear);
        assert(path.Status() == InteractionPath::State::Ready && !path.Points().empty());
        Position previous = start;
        for (const auto point : path.Points())
        {
            assert(StreetClear(previous, point, 8));
            previous = point;
        }
        assert(WorldSociety::Distance(previous, goal) <= 54.00001 && StreetClear(previous, goal, 2));
        path.Begin(previous, {400, 160}, StreetClear);
        Finish(path, StreetClear);
        assert(path.Status() == InteractionPath::State::Ready);
        path.Reset();
        assert(path.Status() == InteractionPath::State::Idle && path.Points().empty());
        const auto blocked = [](Position, Position, double)
        {
            return false;
        };
        path.Begin(start, goal, blocked);
        Finish(path, blocked);
        assert(path.Status() == InteractionPath::State::Failed);
        path.Begin(start, {3000, 0}, StreetClear);
        assert(path.Status() == InteractionPath::State::Failed);
        path.Begin(start, {std::numeric_limits<double>::quiet_NaN(), 0}, StreetClear);
        assert(path.Status() == InteractionPath::State::Failed);
    }

    void CheckTrade()
    {
        WorldSociety society;
        society.Reset(123);
        const WorldSociety::Person* found = nullptr;
        for (const auto& person : society.People())
        {
            if (person.job == WorldSociety::Job::Merchant)
            {
                found = &person;
                break;
            }
        }
        assert(found);
        // Mutable fixture backed by a non-const society; production callers resolve targets by ID.
        auto& merchant = const_cast<WorldSociety::Person&>(*found);
        auto& player = society.Player();
        player.position = merchant.position;
        auto quote = society.InspectTrade(merchant.id, true);
        assert(quote.available && quote.town >= 0);
        const auto initialGold = player.gold;
        const auto initialMarketGold = society.Towns()[quote.town].gold;
        const auto stock = society.Towns()[quote.town].stock;
        const auto count = society.Trades();
        assert(society.Trade(merchant.id, true));
        assert(player.gold == initialGold - quote.price && player.cargo == 1);
        assert(society.Towns()[quote.town].stock == stock - 1);
        assert(player.gold + society.Towns()[quote.town].gold == initialGold + initialMarketGold);
        assert(society.Trade(merchant.id, false));
        assert(player.cargo == 0 && player.gold == initialGold - 1);
        assert(society.Towns()[quote.town].stock == stock && society.Trades() == count + 2);
        assert(!society.Trade(merchant.id, false));
        player.gold = 0;
        assert(!society.Trade(merchant.id, true));
        assert(!society.Trade(0, true));
        assert(!society.Trade(player.id, true));
        player.gold = initialGold;
        player.position = {merchant.position.x + 100, merchant.position.y};
        assert(!society.InspectTrade(merchant.id, true).available);
        player.position = merchant.position;
        merchant.alive = false;
        assert(!society.Trade(merchant.id, true));
        merchant.alive = true;
        auto& market = const_cast<WorldSociety::Town&>(society.Towns()[quote.town]);
        market.stock = 0;
        assert(!society.Trade(merchant.id, true));
        market.stock = stock;
        const auto p = merchant.position;
        const double time = society.Time();
        society.HoldTrader(merchant.id);
        for (int i = 0; i < 100; ++i)
        {
            society.Update(.1f);
        }
        assert(merchant.position.x == p.x && merchant.position.y == p.y);
        assert(society.Time() > time + 9);
        society.HoldTrader(0);
        for (int i = 0; i < 100; ++i)
        {
            society.Update(.1f);
        }
        assert(WorldSociety::Distance(merchant.position, p) > 0);
    }

    void CheckLockOn()
    {
        WorldSociety society;
        society.Reset(456);
        WorldSociety::Person *far = nullptr, *near = nullptr, *npc = nullptr;
        for (const auto& entry : society.People())
        {
            auto& person = const_cast<WorldSociety::Person&>(entry);
            if (person.job == WorldSociety::Job::Machine && !far)
            {
                far = &person;
            }
            else if (person.job == WorldSociety::Job::Machine && !near)
            {
                near = &person;
            }
            else if (person.job == WorldSociety::Job::Merchant && !npc)
            {
                npc = &person;
            }
            person.alive = person.job == WorldSociety::Job::Player;
        }
        assert(far && near && npc);
        far->alive = near->alive = npc->alive = true;
        auto& player = society.Player();
        player.position = {10000, 10000};
        far->position = {10080, 10000};
        near->position = {10030, 10000};
        npc->position = {40, 32};
        const auto clear = [](Position, Position)
        {
            return true;
        };
        const auto blocked = [](Position, Position)
        {
            return false;
        };
        assert(!society.LockTarget(0) && !society.LockTarget(player.id));
        assert(!society.CanAttack(npc->id) && !society.LockTarget(npc->id));
        assert(society.CanAttack(far->id) && society.LockTarget(far->id));
        assert(society.LockTarget(near->id) && society.LockedTarget()->id == near->id);
        assert(society.LockTarget(far->id) && society.LockedTarget()->id == far->id);
        const float farHealth = far->health, nearHealth = near->health;
        society.SelectNext();
        assert(society.LockedTarget()->id == far->id); // Observation does not replace combat selection.
        assert(society.Fire(100, 1, clear));
        assert(far->health == farHealth - 1 && near->health == nearHealth);
        assert(!society.Fire(100, 1, clear)); // Cooldown still applies to a manual target.
        player.cooldown = 0;
        far->position = {10160, 10000};
        assert(!society.Fire(100, 1, clear)); // Never fall back to the nearer enemy while locked.
        assert(near->health == nearHealth && player.cooldown == 0 && society.LockedTarget());
        far->position = {10100, 10000};
        assert(!society.Fire(100, 1, blocked));
        assert(near->health == nearHealth && society.LockedTarget());
        assert(society.Fire(100, 1, clear)); // The range boundary is inclusive.
        player.cooldown = 0;
        ++far->incarnation;
        assert(!society.LockedTarget());
        assert(society.LockTarget(far->id));
        const auto incarnation = far->incarnation;
        assert(society.Fire(100, far->maxHealth + 1, clear));
        assert(far->alive && far->incarnation == incarnation + 1 && !society.LockedTarget());
        player.cooldown = 0;
        assert(society.Fire(100, 1, clear));
        assert(near->health == nearHealth - 1); // Normal automatic targeting resumes after death.
        society.TogglePK();
        assert(society.LockTarget(npc->id));
        assert(!society.LockTarget(player.id) && society.LockedTarget()->id == npc->id);
        society.TogglePK();
        assert(!society.LockedTarget() && !society.CanAttack(npc->id));
        npc->selfDefense = 20;
        assert(society.LockTarget(npc->id));
        society.TogglePK();
        society.TogglePK();
        assert(society.LockedTarget()); // Retaliating NPCs remain valid with PK off.
        npc->selfDefense = .01f;
        society.Update(.1f);
        assert(!society.LockedTarget()); // Hostility expiration releases the target.
        npc->job = WorldSociety::Job::Raider;
        npc->hostile = 0;
        npc->position = {30000, 30000};
        assert(society.LockTarget(npc->id));
        npc->position = society.Towns()[0].position;
        assert(!society.LockedTarget()); // A peaceful raider inside town cannot be attacked with PK off.
        assert(society.LockTarget(near->id));
        near->alive = false;
        assert(!society.LockedTarget());
        near->alive = true;
        assert(society.LockTarget(near->id));
        society.ClearLock();
        assert(!society.LockedTarget());
        assert(society.LockTarget(near->id));
        player.alive = false;
        assert(!society.LockedTarget());
        society.Reset(456);
        assert(!society.LockedTarget());
    }

    void CheckTownCombat()
    {
        WorldSociety society;
        society.Reset(789);
        WorldSociety::Person *attacker = nullptr, *bystander = nullptr;
        for (const auto& entry : society.People())
        {
            auto& person = const_cast<WorldSociety::Person&>(entry);
            if (person.job == WorldSociety::Job::Hunter && !attacker)
            {
                attacker = &person;
            }
            else if (person.job == WorldSociety::Job::Hunter && !bystander)
            {
                bystander = &person;
            }
            person.alive = person.job == WorldSociety::Job::Player;
        }
        assert(attacker && bystander);
        auto& player = society.Player();
        attacker->alive = bystander->alive = true;
        player.position = {32, 32};
        attacker->position = {60, 32};
        bystander->position = {70, 32};
        attacker->hostile = 20;
        attacker->actionTime = 10;
        bystander->activity = WorldSociety::Activity::Rest;
        bystander->actionTime = 10;
        const auto clear = [](Position, Position)
        {
            return true;
        };
        assert(!society.CanAttack(attacker->id)); // Intent to retaliate is not an actual hit on the player.
        assert(!society.Fire(100, 1, clear));
        society.TogglePK();
        society.SelectNext();
        assert(society.CanAttack(attacker->id));
        assert(!society.Fire(100, 1, clear)); // PK and N-observation alone never start a town fight.
        assert(society.LockTarget(attacker->id));
        assert(society.Fire(100, 1, clear));
        society.TogglePK();
        player.cooldown = 0;
        assert(!society.LockedTarget() && !society.Fire(100, 1, clear));
        attacker->cooldown = 0;
        const auto health = player.health;
        society.Update(.1f); // Let the hostile NPC actually attack, opening only its retaliation window.
        assert(player.health < health && attacker->selfDefense > 0);
        assert(society.CanAttack(attacker->id) && !society.CanAttack(bystander->id));
        const auto before = attacker->health;
        player.cooldown = 0;
        assert(society.Fire(100, 1, clear));
        assert(attacker->health == before - 1);
        assert(society.LockTarget(attacker->id));
        assert(!society.LockTarget(bystander->id));
        // After the window expires, hostile intent by itself still cannot bypass town protection.
        attacker->selfDefense = .01f;
        attacker->cooldown = 10;
        society.Update(.1f);
        assert(!society.LockedTarget() && !society.CanAttack(attacker->id));
        player.cooldown = 0;
        assert(!society.Fire(100, 1, clear));
    }

    void CheckDialogue()
    {
        WorldSociety society;
        society.Reset(123);
        WorldSociety::Person *merchant = nullptr, *resident = nullptr, *machine = nullptr;
        for (const auto& entry : society.People())
        {
            auto& person = const_cast<WorldSociety::Person&>(entry);
            if (person.job == WorldSociety::Job::Merchant && !merchant)
            {
                merchant = &person;
            }
            if (person.job == WorldSociety::Job::Hunter && !resident)
            {
                resident = &person;
            }
            if (person.job == WorldSociety::Job::Machine && !machine)
            {
                machine = &person;
            }
        }
        assert(merchant && resident && machine);
        const auto actions = NpcInteraction::Actions(society, merchant->id);
        assert(actions.size() == 2 && actions[0].action == NpcInteraction::Action::Talk &&
               actions[1].action == NpcInteraction::Action::Trade);
        assert(NpcInteraction::Actions(society, resident->id).size() == 1);
        assert(NpcInteraction::Actions(society, machine->id).empty());
        assert(NpcInteraction::Actions(society, society.Player().id).empty());
        assert(NpcInteraction::Actions(society, 0).empty());
        assert(!NpcInteraction::Allowed(society, merchant->id, merchant->incarnation + 1,
                                        NpcInteraction::Action::Talk));
        assert(!NpcInteraction::Allowed(society, resident->id, resident->incarnation,
                                        NpcInteraction::Action::Trade));
        assert(!NpcInteraction::Describe(NpcInteraction::Action::Talk).requiresTown);
        assert(NpcInteraction::Describe(NpcInteraction::Action::Trade).requiresTown);
        auto& player = society.Player();
        player.position = resident->position;
        const auto position = resident->position;
        const auto money = player.gold;
        society.HoldConversation(resident->id);
        const auto time = society.Time();
        for (int i = 0; i < 30; ++i)
        {
            society.Update(.1f);
        }
        assert(society.Time() > time + 2 && WorldSociety::Distance(position, resident->position) == 0);
        assert(NpcInteraction::Reply(society, resident->id, 0).find(resident->name) != std::wstring::npos);
        resident->news.clear();
        const auto unknown = NpcInteraction::Reply(society, resident->id, 1);
        const int town = society.TownAt(resident->position);
        assert(town >= 0);
        resident->news.push_back({town, 30, 100, 2, 777, 1, 0, society.Time()});
        const auto known = NpcInteraction::Reply(society, resident->id, 1);
        assert(known != unknown && known.find(L"777") != std::wstring::npos);
        assert(player.gold == money); // Asking or repeating a topic never grants resources or a quest.
        society.TogglePK();
        assert(society.CanTalk(resident->id)); // PK permission alone does not make an NPC hostile.
        resident->hostile = 20;
        assert(!society.CanTalk(resident->id));
        resident->hostile = 0;
        resident->selfDefense = 20;
        assert(!society.CanTalk(resident->id));
        resident->selfDefense = 0;
        resident->job = WorldSociety::Job::Raider;
        assert(society.CanTalk(resident->id));
        resident->position = {10000, 10000};
        assert(!society.CanTalk(resident->id));
        society.HoldConversation(0);
        assert(!InteractionGeometry::ContextRow(10, 10, 280, 0).Contains(20, 110));
        assert(InteractionGeometry::ContextRow(10, 10, 280, 1).Contains(20, 110));
    }
} // namespace

int main()
{
    CheckProjection();
    CheckGuide();
    CheckBehavior();
    CheckSeparation();
    CheckNoParking();
    CheckWorkMovement();
    CheckWalkingCrowd();
    CheckPath();
    CheckTrade();
    CheckLockOn();
    CheckTownCombat();
    CheckDialogue();
    std::cout << "Projection, path, trade, dialogue, town protection and lock-on checks passed\n";
}
