#include "stdafx.h"
#include "PrototypeWorld.h"
#include "ActorDrawing.h"
#include <algorithm>
#include <cmath>

namespace
{
    Color JobColor(WorldSociety::Job job)
    {
        switch (job)
        {
            case WorldSociety::Job::Hunter:
                return Color(.25f, .85f, .55f);
            case WorldSociety::Job::Merchant:
                return Color(1, .72f, .18f);
            case WorldSociety::Job::Raider:
                return Color(.95f, .16f, .28f);
            case WorldSociety::Job::Seeker:
                return Color(.6f, .4f, 1);
            case WorldSociety::Job::Courier:
                return Color(.3f, .8f, 1);
            default:
                return Color(.9f, .35f, .12f);
        }
    }

    void DrawMonsterAttack(Renderer& renderer, const WorldSociety::Person& monster, Point position)
    {
        const bool impact = monster.shotTime > 0;
        if (!impact && monster.monsterCombat.windup <= 0)
        {
            return;
        }
        const auto kind = monster.monsterKind;
        if (!WorldSociety::IsRangedMonster(kind))
        {
            const Color pulse = impact ? Color(1, .27f, .14f).Glow(2) : Color(1, .46f, .14f).Glow(1.4f);
            ActorDrawing::Ring(renderer, position, WorldSociety::MonsterAttackRange(kind), pulse);
            return;
        }
        const auto aim = impact ? monster.shotEnd : monster.monsterCombat.aim;
        const double x = aim.x - position.x, y = aim.y - position.y;
        const double length = std::hypot(x, y);
        if (length <= .001)
        {
            return;
        }
        const double width = impact ? 2.8 : WorldSociety::MonsterBeamRadius;
        const double dx = -y * width / length, dy = x * width / length;
        const double height = impact ? 15 : 1;
        const Color beam = impact ? Color(1, .12f, .22f).Glow(3) : Color(.48f, .09f, .25f).Glow(.7f);
        renderer.Quad({position.x + dx, position.y + dy, height}, {position.x - dx, position.y - dy, height},
                      {aim.x - dx, aim.y - dy, height}, {aim.x + dx, aim.y + dy, height}, beam);
    }
} // namespace

void PrototypeWorld::DrawSociety(Renderer& renderer) const
{
    const WorldSociety::Position camera{cameraX, cameraY};
    const double view = (renderer.Width() + renderer.Height()) / Scale();
    for (const auto& drop : society.MaterialDrops())
    {
        const auto p = drop.position;
        if (WorldSociety::Distance(camera, p) > view)
        {
            continue;
        }
        const Color colors[] = {Color(.3f, .95f, 1), Color(.55f, 1, .4f), Color(1, .62f, .2f)};
        const auto color = colors[static_cast<int>(drop.kind)];
        renderer.Box(p.x - 6, p.y - 6, 0, 12, 12, 8, color.Glow(1.6f));
        ActorDrawing::Ring(renderer, {p.x, p.y, .2}, 12, color.Glow(.8f));
    }
    for (const auto& town : society.Towns())
    {
        if (WorldSociety::Distance(camera, town.position) > view)
        {
            continue;
        }
        const Point p(town.position.x, town.position.y, 0);
        const auto district = static_cast<int>(&town - society.Towns().data()) % 3;
        const Color accent = district == 0   ? Color(.12f, .82f, .91f)
                             : district == 1 ? Color(.91f, .16f, .49f)
                                             : Color(.96f, .64f, .24f);
        ActorDrawing::Ring(renderer, p, 78, accent.Glow(.8f));
        renderer.DrawModel(
            "society_market_cyber_v2_" + std::to_string(district), p,
            [&]()
            {
                // Open center for spawn/traffic; terminals sit around the street junction.
                const Point kiosks[] = {{p.x - 50, p.y, 0}, {p.x + 50, p.y, 0}, {p.x, p.y + 50, 0}};
                for (const auto kiosk : kiosks)
                {
                    renderer.Box(kiosk.x - 7, kiosk.y - 6, 0, 14, 12, 20, Color(.055f, .11f, .16f));
                    renderer.Box(kiosk.x - 5, kiosk.y + 6, 10, 10, .6, 7, accent.Glow(1.8f));
                    renderer.Box(kiosk.x - 9, kiosk.y - 8, 28, 18, 16, 3, Color(.10f, .16f, .21f));
                    renderer.Box(kiosk.x - 9, kiosk.y + 8, 29, 18, 1, 1, accent.Glow(2.4f));
                    renderer.Box(kiosk.x - 8, kiosk.y - 7, 20, 1, 1, 8, Color(.22f, .29f, .33f));
                    renderer.Box(kiosk.x + 7, kiosk.y - 7, 20, 1, 1, 8, Color(.22f, .29f, .33f));
                    ActorDrawing::Floor(renderer, kiosk.x - 9, kiosk.y + 10, 18, 8, -.2,
                                        (accent * .18f).Glow(.15f));
                }
                ActorDrawing::Floor(renderer, p.x - 12, p.y - 12, 24, 1, .2, accent.Glow(1));
                ActorDrawing::Floor(renderer, p.x - 12, p.y + 12, 24, 1, .2, accent.Glow(1));
            });
    }
    for (const auto& town : society.Towns())
    {
        const auto p = town.position;
        const auto player = society.Player().position;
        // Both strips meet at exactly the same edge used by WorldSociety::TownAt.
        const double edge = WorldSociety::TownHalfExtent;
        constexpr double strip = 1.0;
        const Color safe = Color(.08f, .82f, .84f).Glow(.55f);
        const Color danger = Color(1, .31f, .07f).Glow(.6f);
        for (int side : {-1, 1})
        {
            const double x = p.x + side * edge, y = p.y + side * edge;
            const double inside = side > 0 ? -strip : 0, outside = side > 0 ? 0 : -strip;
            // Include distance to the endpoint when approaching a corner from outside.
            const double overX = (std::max)(0., std::abs(player.x - p.x) - edge);
            const double overY = (std::max)(0., std::abs(player.y - p.y) - edge);
            if (std::hypot(player.x - x, overY) <= BorderRevealDistance)
            {
                ActorDrawing::Floor(renderer, x + inside, p.y - edge, strip, 2 * edge, .32, safe);
                ActorDrawing::Floor(renderer, x + outside, p.y - edge, strip, 2 * edge, .32, danger);
            }
            if (std::hypot(player.y - y, overX) <= BorderRevealDistance)
            {
                ActorDrawing::Floor(renderer, p.x - edge + strip, y + inside, 2 * (edge - strip), strip, .32, safe);
                ActorDrawing::Floor(renderer, p.x - edge - strip, y + outside, 2 * (edge + strip), strip, .32, danger);
            }
        }
    }
    if (DebugHud())
    {
        for (const auto& house : society.Houses())
        {
            if (WorldSociety::Distance(camera, house.position) > view)
            {
                continue;
            }
            const Point marker{house.position.x + 42, house.position.y + 38, 128.0 + house.id % 4 * 7};
            const Color color = house.owner ? Color(.2f, .7f, .6f) : Color(.34f, .4f, .46f);
            renderer.Box(marker.x, marker.y, marker.z, 8, 8, 2, color.Glow(.5f));
            if (society.Selected() && society.Selected()->house == house.id)
            {
                ActorDrawing::Ring(renderer, {house.entrance.x, house.entrance.y, 0}, 16,
                                   Color(.3f, 1, .75f).Glow(1));
            }
        }
    }
    for (const auto& person : society.People())
    {
        const auto position = society.RenderPosition(person);
        if (WorldSociety::Distance(camera, position) > view || !person.alive)
        {
            continue;
        }
        const Point p(position.x, position.y, 0);
        if (person.job != WorldSociety::Job::Player)
        {
            const Color color = JobColor(person.job);
            static const char* const monsterRigs[] = {"M07_Wisp", "M04_Hound", "M05_Hauler"};
            const char* rig = person.job == WorldSociety::Job::Machine
                                  ? monsterRigs[static_cast<int>(person.monsterKind)]
                                  : nullptr;
            if (!renderer.DrawCharacter(person.id, static_cast<int>(person.job), p, visualTime,
                                        person.incarnation, "", rig))
            {
                renderer.DrawModel(
                    "society_person_v2_" +
                        (rig ? std::string(rig) : std::to_string(static_cast<int>(person.job))),
                    p,
                    [&]()
                    {
                        if (person.job == WorldSociety::Job::Machine)
                        {
                            const bool winged = person.monsterKind == WorldSociety::MonsterKind::Winged;
                            const bool armored = person.monsterKind == WorldSociety::MonsterKind::Armored;
                            const double z = winged ? 20 : 7;
                            renderer.Box(p.x - 12, p.y - 7, z, 24, 14, armored ? 15 : 7, color);
                            renderer.Box(p.x - 4, p.y + 7, z + 2, 8, 2, 3, Color(1, .1f, .1f).Glow(2));
                            for (int side : {-1, 1})
                            {
                                if (winged)
                                {
                                    renderer.Box(p.x + side * 17 - 6, p.y - 3, z + 3, 12, 6, 2, color);
                                }
                                else if (!armored)
                                {
                                    renderer.Box(p.x + side * 10 - 2, p.y - 6, 0, 4, 4, z, color);
                                    renderer.Box(p.x + side * 10 - 2, p.y + 3, 0, 4, 4, z, color);
                                }
                            }
                        }
                        else
                        {
                            renderer.Box(p.x - 6, p.y - 5, 0, 5, 10, 10, Color(.12f, .15f, .22f));
                            renderer.Box(p.x + 1, p.y - 5, 0, 5, 10, 10, Color(.12f, .15f, .22f));
                            renderer.Box(p.x - 7, p.y - 6, 10, 14, 12, 16, color);
                            renderer.Box(p.x - 4, p.y - 4, 26, 8, 8, 8, Color(.85f, .7f, .6f));
                        }
                    });
            }
            // Model appearance does not change the story's companion-drone combat system.
            if (person.job != WorldSociety::Job::Machine)
            {
                renderer.DrawModel("society_companion_v1_" + std::to_string(static_cast<int>(person.job)), p,
                                   [&]()
                                   {
                                       renderer.Box(p.x - 22, p.y - 8, 32, 10, 8, 4, color.Glow(1));
                                   });
            }
            const double hp = 24 * person.health / person.maxHealth;
            renderer.Box(p.x - 12, p.y, 42, 24, 2, 2, Color(.15f, .1f, .15f));
            renderer.Box(p.x - 12, p.y, 44, hp, 2, 2, color);
            if (DebugHud() && society.Selected() && society.Selected()->id == person.id)
            {
                ActorDrawing::Ring(renderer, p, 19, Color(1, .9f, .4f));
            }
        }
        if (person.job == WorldSociety::Job::Machine)
        {
            DrawMonsterAttack(renderer, person, p);
        }
        else if (person.job != WorldSociety::Job::Player && person.shotTime > 0)
        {
            const Point start(p.x - 17, p.y - 4, 34);
            const Point end(person.shotEnd.x, person.shotEnd.y, 22);
            renderer.Quad(start, {start.x + 1.5, start.y, start.z}, {end.x + 1.5, end.y, end.z}, end,
                          Color(1, .3f, .2f).Glow(2));
        }
    }
}
