// User-run CPU checks; no window, OpenGL context, or gameplay save directory is used.
#include "WorldSociety.h"
#include "InteractionPath.h"
#include "InteractionGeometry.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>

namespace
{
    using Position = WorldSociety::Position;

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
        player.position = {32, 32};
        far->position = {112, 32};
        near->position = {62, 32};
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
        far->position = {192, 32};
        assert(!society.Fire(100, 1, clear)); // Never fall back to the nearer enemy while locked.
        assert(near->health == nearHealth && player.cooldown == 0 && society.LockedTarget());
        far->position = {132, 32};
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
        npc->hostile = 20;
        assert(society.LockTarget(npc->id));
        society.TogglePK();
        society.TogglePK();
        assert(society.LockedTarget()); // Retaliating NPCs remain valid with PK off.
        npc->hostile = .01f;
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
} // namespace

int main()
{
    CheckProjection();
    CheckPath();
    CheckTrade();
    CheckLockOn();
    std::cout << "Projection, path, trade, merchant hold and combat lock-on checks passed\n";
}
