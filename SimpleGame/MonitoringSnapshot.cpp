#include "stdafx.h"
#include "MonitoringSnapshot.h"
#include "WorldSociety.h"
#include "RuntimeFiles.h"
#include <chrono>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace
{
    std::string Quote(const std::string& value)
    {
        std::string result = "\"";
        const char* hex = "0123456789abcdef";
        for (unsigned char c : value)
        {
            if (c == '"' || c == '\\')
            {
                result += '\\';
                result += static_cast<char>(c);
            }
            else if (c < 32)
            {
                result += "\\u00";
                result += hex[c >> 4];
                result += hex[c & 15];
            }
            else
            {
                result += static_cast<char>(c);
            }
        }
        return result + '"';
    }

    double Finite(double value)
    {
        return std::isfinite(value) ? value : 0;
    }

    const char* Job(WorldSociety::Job job)
    {
        const char* values[] = {"hunter", "merchant", "raider", "seeker", "monster", "player", "courier"};
        return values[static_cast<int>(job)];
    }

    const char* Activity(WorldSociety::Activity activity)
    {
        const char* values[] = {"travel", "hunt", "raid",    "trade",       "rest",   "reflect",
                                "dead",   "home", "deliver", "return_home", "migrate"};
        return values[static_cast<int>(activity)];
    }

    void Report(std::ostream& out, const WorldSociety::News& news)
    {
        out << "{\"town_id\":" << news.town << ",\"residents\":" << news.residents
            << ",\"gold\":" << news.gold << ",\"stock\":" << news.stock << ",\"price\":" << news.price
            << ",\"safety\":" << Finite(news.safety) << ",\"learning\":" << Finite(news.learning)
            << ",\"observed_at\":" << Finite(news.observedAt) << '}';
    }
} // namespace

std::string MonitoringSnapshot::Serialize(const WorldSociety& society, bool paused, std::uint64_t seed,
                                          const std::string& session, std::uint64_t sequence, WorldStatus status)
{
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(4) << std::boolalpha;
    const auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::system_clock::now().time_since_epoch())
                               .count();
    out << "{\"type\":\"world_snapshot\",\"schema_version\":1,\"session_id\":" << Quote(session)
        << ",\"sequence\":" << sequence << ",\"sent_at_ms\":" << timestamp
        << ",\"world\":{\"seed\":" << Quote(std::to_string(seed))
        << ",\"time_seconds\":" << Finite(society.Time()) << ",\"paused\":" << paused
        << ",\"pk\":" << society.PK() << ",\"trades\":" << society.Trades()
        << ",\"respawns\":" << society.Respawns() << ",\"letters_delivered\":" << society.DeliveredLetters()
        << ",\"migrations\":" << society.Migrations()
        << ",\"ending_complete\":" << society.ProjectEnded();
    if (status.playerStage)
    {
        out << ",\"player_stage\":" << Quote(status.playerStage);
    }
    if (society.ProjectEnded() && status.cityMinute >= 0 && status.cityMinute < 1440)
    {
        out << ",\"city_minute\":" << status.cityMinute;
    }
    out << "},\"towns\":[";
    bool first = true;
    for (size_t i = 0; i < society.Towns().size(); ++i)
    {
        const auto& town = society.Towns()[i];
        if (!first)
        {
            out << ',';
        }
        first = false;
        out << "{\"id\":" << i << ",\"name\":" << Quote(RuntimeFiles::Utf8(town.name))
            << ",\"position\":{\"x\":" << Finite(town.position.x) << ",\"y\":" << Finite(town.position.y)
            << "},\"gold\":" << town.gold << ",\"stock\":" << town.stock << ",\"price\":" << town.price
            << ",\"half_extent\":" << WorldSociety::TownHalfExtent
            << ",\"housing_capacity\":" << WorldSociety::HousesPerTown << ",\"known_reports\":[";
        bool firstReport = true;
        for (const auto& report : town.news)
        {
            if (!firstReport)
            {
                out << ',';
            }
            firstReport = false;
            Report(out, report);
        }
        out << "]}";
    }
    out << "],\"entities\":[";
    first = true;
    for (const auto& person : society.People())
    {
        if (!first)
        {
            out << ',';
        }
        first = false;
        // String identifiers preserve all 64 bits in JavaScript.
        out << "{\"id\":" << Quote(std::to_string(person.id))
            << ",\"name\":" << Quote(RuntimeFiles::Utf8(person.name)) << ",\"job\":" << Quote(Job(person.job))
            << ",\"activity\":" << Quote(Activity(person.activity)) << ",\"ai_node\":"
            << Quote(person.job == WorldSociety::Job::Machine || person.job == WorldSociety::Job::Player
                         ? "none"
                         : NpcBehavior::Name(person.behavior.active))
            << ",\"alive\":" << person.alive << ",\"home_town\":" << person.home
            << ",\"external_arrival\":" << society.IsExternalArrival(person)
            << ",\"current_town\":" << society.TownAt(person.position) << ",\"market_town\":" << person.market
            << ",\"position\":{\"x\":" << Finite(person.position.x) << ",\"y\":" << Finite(person.position.y)
            << "},\"destination\":{\"x\":" << Finite(person.destination.x)
            << ",\"y\":" << Finite(person.destination.y) << "},\"health\":" << Finite(person.health)
            << ",\"max_health\":" << Finite(person.maxHealth) << ",\"gold\":" << person.gold
            << ",\"cargo\":" << person.cargo << ",\"insight\":" << person.insight
            << ",\"kills\":" << person.kills << ",\"weapon\":" << person.weapon
            << ",\"weights\":{\"greed\":" << Finite(person.greed)
            << ",\"violence\":" << Finite(person.violence) << ",\"wisdom\":" << Finite(person.wisdom)
            << "},\"hostile_seconds\":" << Finite(person.hostile) << ",\"house_id\":" << person.house
            << ",\"migration_target\":" << person.migrationTarget
            << ",\"mail_id\":" << Quote(std::to_string(person.mailId)) << ",\"known_towns\":[";
        bool firstKnown = true;
        for (const auto& report : person.news)
        {
            if (!firstKnown)
            {
                out << ',';
            }
            firstKnown = false;
            out << report.town;
        }
        out << "]}";
    }
    out << "],\"houses\":[";
    first = true;
    for (const auto& house : society.Houses())
    {
        if (!first)
        {
            out << ',';
        }
        first = false;
        out << "{\"id\":" << house.id << ",\"town_id\":" << house.town
            << ",\"position\":{\"x\":" << Finite(house.position.x) << ",\"y\":" << Finite(house.position.y)
            << "},\"entrance\":{\"x\":" << Finite(house.entrance.x) << ",\"y\":" << Finite(house.entrance.y)
            << "},\"owner_id\":" << (house.owner ? Quote(std::to_string(house.owner)) : "null")
            << ",\"reserved_by\":" << (house.reservedBy ? Quote(std::to_string(house.reservedBy)) : "null")
            << '}';
    }
    out << "],\"letters\":[";
    first = true;
    for (const auto& letter : society.Letters())
    {
        if (!first)
        {
            out << ',';
        }
        first = false;
        out << "{\"id\":" << Quote(std::to_string(letter.id))
            << ",\"courier_id\":" << Quote(std::to_string(letter.courier)) << ",\"origin\":" << letter.origin
            << ",\"destination\":" << letter.destination << ",\"sent_at\":" << Finite(letter.sentAt)
            << ",\"delivered_at\":" << Finite(letter.deliveredAt) << ",\"reports\":[";
        bool firstReport = true;
        for (const auto& report : letter.reports)
        {
            if (!firstReport)
            {
                out << ',';
            }
            firstReport = false;
            Report(out, report);
        }
        out << "]}";
    }
    out << "],\"events\":[";
    first = true;
    for (const auto& event : society.Events())
    {
        if (!first)
        {
            out << ',';
        }
        first = false;
        out << Quote(RuntimeFiles::Utf8(event));
    }
    out << "]}";
    return out.str();
}
