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
} // namespace

int main()
{
    CheckProjection();
    CheckPath();
    CheckTrade();
    std::cout << "Projection, path obstruction, trade validation and merchant hold checks passed\n";
}
