#include "stdafx.h"
#include "ModelLibrary.h"
#include "RuntimeFiles.h"
#include <Windows.h>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <set>
#include <stdexcept>
#include <utility>
#pragma warning(push, 0)
#include "Dependencies/nlohmann/json.hpp"
#pragma warning(pop)

namespace
{
    using Json = nlohmann::json;

    std::wstring Wide(const std::string& text)
    {
        const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                          static_cast<int>(text.size()), nullptr, 0);
        if (!n)
        {
            throw std::runtime_error("Invalid UTF-8 path");
        }
        std::wstring out(n, 0);
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()),
                            &out[0], n);
        return out;
    }

    std::wstring Relative(const std::string& s)
    {
        if (s.empty() || s.front() == '/' || s.front() == '\\' || s.find(':') != s.npos ||
            s.find('\\') != s.npos)
        {
            throw std::runtime_error("Registry path must be relative and use forward slashes");
        }
        size_t start = 0;
        while (start <= s.size())
        {
            auto end = s.find('/', start);
            if (end == s.npos)
            {
                end = s.size();
            }
            const auto part = s.substr(start, end - start);
            if (part.empty() || part == "." || part == "..")
            {
                throw std::runtime_error("Unsafe registry path");
            }
            if (end == s.size())
            {
                break;
            }
            start = end + 1;
        }
        return Wide(s);
    }

    Json ReadJson(const std::wstring& path)
    {
        std::ifstream file(path.c_str(), std::ios::binary | std::ios::ate);
        if (!file || file.tellg() > 8 * 1024 * 1024)
        {
            throw std::runtime_error("Missing/oversized metadata: " + RuntimeFiles::Utf8(path));
        }
        file.seekg(0);
        return Json::parse(file);
    }
} // namespace

ModelLibrary::ModelLibrary()
{
    try
    {
        wchar_t module[32768];
        const DWORD n = GetModuleFileNameW(nullptr, module, 32768);
        if (!n || n >= 32768)
        {
            throw std::runtime_error("Cannot resolve executable directory");
        }
        std::wstring base(module, n);
        base.resize(base.find_last_of(L"\\/") + 1);
        for (int up = 0; up < 5; ++up)
        {
            const auto candidate = base + L"Modeling/";
            std::ifstream file((candidate + L"assets.json").c_str());
            if (file)
            {
                if (root.empty())
                {
                    root = candidate; // Nearest deployed assets remain the packaged fallback.
                }
                const auto project = base + L"SimpleGame/SimpleGame.vcxproj";
                const DWORD attributes = GetFileAttributesW(project.c_str());
                if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY))
                {
                    // Development exports may be newer than the last executable-side copy.
                    root = candidate;
                    break;
                }
            }
            base += L"../";
        }
        if (root.empty())
        {
            throw std::runtime_error("Modeling/assets.json not found; prototype graphics retained");
        }
        const auto config = ReadJson(root + L"assets.json");
        if (config.at("schema_version") != 1)
        {
            throw std::runtime_error("Unsupported asset registry version");
        }
        units = config.at("units_per_meter").get<float>();
        if (!std::isfinite(units) || units <= 0 || units > 1000)
        {
            throw std::runtime_error("Invalid world scale");
        }
        for (const auto& row : config.at("assets").items())
        {
            entries[row.key()].path = Relative(row.value().get<std::string>());
        }
        for (const auto& row : config.at("roles").items())
        {
            roles[row.key()] = row.value().get<std::vector<std::string>>();
        }
        const auto& npc = config.at("npc");
        rig = npc.at("rig").get<std::string>();
        if (!entries.count(rig))
        {
            throw std::runtime_error("NPC rig asset is missing");
        }
        const auto catalog = ReadJson(root + Relative(npc.at("catalog").get<std::string>()));
        const auto examples = ReadJson(root + Relative(npc.at("presets").get<std::string>()));
        if (catalog.at("schemaVersion") != 1 || examples.at("schemaVersion") != 1)
        {
            throw std::runtime_error("Unsupported NPC metadata schema");
        }
        if (catalog.at("catalogVersion") != examples.at("catalogVersion"))
        {
            throw std::runtime_error("NPC catalog version mismatch");
        }
        std::map<std::pair<std::string, int>, std::string> parts;
        for (const auto& slot : catalog.at("slots").items())
        {
            for (const auto& part : slot.value())
            {
                const int index = part.at("index").get<int>();
                const std::string mesh = part.at("mesh");
                if (index < 0 || !parts.emplace(std::make_pair(slot.key(), index), mesh).second)
                {
                    throw std::runtime_error("Invalid/duplicate NPC part index");
                }
                const auto path = npc.at("parts_directory").get<std::string>() + "/" + mesh + ".glb";
                if (entries.count(mesh))
                {
                    throw std::runtime_error("Duplicate part asset ID");
                }
                auto& entry = entries[mesh];
                entry.path = Relative(path);
                entry.part = true;
            }
        }
        const auto required = catalog.at("requiredSlots").get<std::vector<std::string>>();
        for (const auto& preset : examples.at("npcs"))
        {
            const std::string id = preset.at("npcId");
            std::vector<std::string> selected;
            if (presets.count(id))
            {
                throw std::runtime_error("Duplicate appearance preset");
            }
            for (const auto& slot : catalog.at("slotOrder"))
            {
                const std::string key = slot;
                const int index = preset.at("partIndices").at(key).get<int>();
                const bool mandatory = std::find(required.begin(), required.end(), key) != required.end();
                if (index == -1 && !mandatory)
                {
                    continue;
                }
                const auto found = parts.find({key, index});
                if (found == parts.end())
                {
                    throw std::runtime_error("Preset contains unknown/required missing part");
                }
                selected.push_back(found->second);
            }
            if (preset.value("paletteIndex", 0) != 0)
            {
                throw std::runtime_error("Only palette 0 is currently supported");
            }
            presets.emplace(id, std::move(selected));
        }
        for (const auto& row : npc.at("job_presets").items())
        {
            auto ids = row.value().get<std::vector<std::string>>();
            for (const auto& id : ids)
            {
                if (!presets.count(id))
                {
                    throw std::runtime_error("Unknown job appearance preset");
                }
            }
            jobPresets.emplace(row.key(), std::move(ids));
        }
        for (const auto& row : roles)
        {
            for (const auto& id : row.second)
            {
                if (!entries.count(id))
                {
                    throw std::runtime_error("Unknown role asset");
                }
            }
        }
        const auto report = ReadJson(root + Relative(config.at("motion_report").get<std::string>()));
        for (const auto& asset : report.at("assets"))
        {
            for (const auto& clip : asset.at("clips"))
            {
                Motion m;
                m.loop = clip.value("loop", true);
                m.speed = clip.value("suggestedSpeedMps", 0.0f);
                if (!std::isfinite(m.speed) || m.speed < 0)
                {
                    throw std::runtime_error("Invalid motion speed");
                }
                motions[{asset.at("id").get<std::string>(), clip.at("name").get<std::string>()}] = m;
            }
        }
        // Load all registered GLBs once before gameplay: no filesystem work on a newly visible NPC.
        Get(rig);
        for (const auto& row : entries)
        {
            Get(row.first);
        }
        if (config.contains("building_floors"))
        {
            for (const auto& row : config.at("building_floors").items())
            {
                try
                {
                    const auto source = Get(row.key());
                    if (!source || !source->skins.empty() || !source->clips.empty())
                    {
                        throw std::runtime_error("Static building source unavailable");
                    }
                    const float groundTop = row.value().at("ground_top").get<float>();
                    const float floorBottom = row.value().at("floor_bottom").get<float>();
                    const float floorTop = row.value().at("floor_top").get<float>();
                    const float roofBottom = row.value().at("roof_bottom").get<float>();
                    if (!std::isfinite(groundTop) || !std::isfinite(floorBottom) ||
                        !std::isfinite(floorTop) || !std::isfinite(roofBottom) ||
                        std::abs(source->minimum[1]) > .001f || groundTop <= 0 || floorBottom < 0 ||
                        floorTop <= floorBottom || groundTop > roofBottom || floorTop > roofBottom ||
                        roofBottom >= source->maximum[1])
                    {
                        throw std::runtime_error("Invalid building floor heights");
                    }
                    // Export updates must not silently turn a whole window into a cut-off half window.
                    for (const auto& p : source->primitives)
                    {
                        if (source->nodes[p.node].name.find("__Window_") == std::string::npos)
                        {
                            continue;
                        }
                        float low = source->maximum[1], high = source->minimum[1];
                        for (const auto& v : p.vertices)
                        {
                            const auto point =
                                Gltf::Transform(source->bindGlobal[p.node],
                                                {{v.position[0], v.position[1], v.position[2], 1}});
                            low = (std::min)(low, point[1]);
                            high = (std::max)(high, point[1]);
                        }
                        for (float cut : {groundTop, floorBottom, floorTop, roofBottom})
                        {
                            if (cut > low + .001f && cut < high - .001f)
                            {
                                throw std::runtime_error("Building floor boundary crosses a window");
                            }
                        }
                    }
                    const auto band = [&](float bottom, float top, bool facade)
                    {
                        std::string error;
                        auto module = source->BuildingBand(bottom, top, facade, error);
                        if (!module)
                        {
                            throw std::runtime_error("Building module generation failed: " + error);
                        }
                        return module;
                    };
                    const auto ground = band(0, groundTop, false);
                    const auto floor = band(floorBottom, floorTop, true);
                    const auto roof = band(roofBottom, source->maximum[1] + .01f, false);
                    if (row.key() == "ENV_Building_OutskirtsWorkshop")
                    {
                        // The v3 canopy spans only local Z .52..1.72. Move its rear bevel
                        // as a unit, keeping the front overhang and shell geometry intact.
                        for (auto& part : roof->primitives)
                        {
                            float back = roof->maximum[2], front = roof->minimum[2], top = 0;
                            for (const auto& vertex : part.vertices)
                            {
                                back = (std::min)(back, vertex.position[2]);
                                front = (std::max)(front, vertex.position[2]);
                                top = (std::max)(top, vertex.position[1]);
                            }
                            if (std::abs(back - .52f) > .001f || std::abs(front - 1.72f) > .001f ||
                                std::abs(top - roof->maximum[1]) > .001f)
                            {
                                continue;
                            }
                            for (auto& vertex : part.vertices)
                            {
                                if (vertex.position[2] < back + .03f)
                                {
                                    vertex.position[2] += roof->minimum[2] - back;
                                }
                            }
                        }
                    }
                    Building profile;
                    profile.ground = row.key() + ".ground";
                    profile.floor = row.key() + ".floor";
                    profile.roof = row.key() + ".roof";
                    for (const auto& id : {profile.ground, profile.floor, profile.roof})
                    {
                        if (entries.count(id))
                        {
                            throw std::runtime_error("Duplicate building module ID");
                        }
                    }
                    profile.minimum = source->minimum;
                    profile.maximum = source->maximum;
                    profile.groundHeight = groundTop;
                    profile.floorHeight = floorTop - floorBottom;
                    profile.roofHeight = roof->maximum[1];
                    const auto registerModule = [&](const std::string& id, std::shared_ptr<Gltf::Asset> asset)
                    {
                        auto& entry = entries[id];
                        entry.attempted = true;
                        entry.asset = std::move(asset);
                    };
                    registerModule(profile.ground, ground);
                    registerModule(profile.floor, floor);
                    registerModule(profile.roof, roof);
                    buildings.emplace(row.key(), std::move(profile));
                }
                catch (const std::exception& e)
                {
                    std::cerr << "Building " << row.key() << ": " << e.what()
                              << "; layered prototype facade retained\n";
                }
            }
        }
        std::cout << "GLB registry: " << entries.size() << " assets, " << presets.size() << " NPC presets at "
                  << RuntimeFiles::Utf8(root) << "\n";
    }
    catch (const std::exception& e)
    {
        std::cerr << "GLB registry: " << e.what() << "\n";
        entries.clear();
        roles.clear();
        presets.clear();
        jobPresets.clear();
        buildings.clear();
    }
}

std::shared_ptr<Gltf::Asset> ModelLibrary::Get(const std::string& id)
{
    const auto found = entries.find(id);
    if (found == entries.end())
    {
        return {};
    }
    auto& entry = found->second;
    if (entry.attempted)
    {
        return entry.asset;
    }
    entry.attempted = true;
    std::string error;
    entry.asset = Gltf::Asset::Load(root + entry.path, error);
    if (entry.asset && entry.part)
    {
        const auto common = Get(rig);
        if (!common || !entry.asset->BindTo(*common, error))
        {
            if (!common)
            {
                error = "Common rig unavailable";
            }
            entry.asset.reset();
        }
    }
    if (!entry.asset)
    {
        std::cerr << "GLB " << id << " (" << RuntimeFiles::Utf8(root + entry.path) << "): " << error << "\n";
    }
    return entry.asset;
}

std::string ModelLibrary::Role(const std::string& role, size_t variant) const
{
    if (role == "npc_rig")
    {
        return rig;
    }
    const auto found = roles.find(role);
    return found == roles.end() || found->second.empty() ? std::string()
                                                         : found->second[variant % found->second.size()];
}

std::vector<std::string> ModelLibrary::Appearance(int job, std::uint64_t person) const
{
    const auto found = jobPresets.find(std::to_string(job));
    if (found == jobPresets.end() || found->second.empty())
    {
        return {};
    }
    const auto& ids = found->second;
    const auto preset = presets.find(ids[person % ids.size()]);
    return preset == presets.end() ? std::vector<std::string>() : preset->second;
}

bool ModelLibrary::MotionLoops(const std::string& asset, const std::string& clip) const
{
    const auto found = motions.find({asset, clip});
    return found == motions.end() ? clip != "Jump" && clip != "TurnLeft45" && clip != "TurnRight45"
                                  : found->second.loop;
}

float ModelLibrary::MotionSpeed(const std::string& asset, const std::string& clip) const
{
    const auto found = motions.find({asset, clip});
    return found == motions.end() ? 0 : found->second.speed;
}

int ModelLibrary::Building::Floors(double requestedHeight, float units) const
{
    if (!std::isfinite(requestedHeight) || !std::isfinite(units) || units <= 0 || floorHeight <= 0)
    {
        return 1;
    }
    const double extra = std::round((requestedHeight / units - groundHeight - roofHeight) / floorHeight);
    return static_cast<int>((std::max)(1.0, (std::min)(8.0, 1 + extra)));
}

double ModelLibrary::Building::Height(int floors, float units) const
{
    return (groundHeight + ((std::max)(1, (std::min)(8, floors)) - 1) * floorHeight + roofHeight) * units;
}

const ModelLibrary::Building* ModelLibrary::BuildingFor(const std::string& asset) const
{
    const auto found = buildings.find(asset);
    return found == buildings.end() ? nullptr : &found->second;
}

std::vector<std::string> ModelLibrary::AssetIds() const
{
    std::vector<std::string> ids;
    for (const auto& row : entries)
    {
        ids.push_back(row.first);
    }
    return ids;
}
