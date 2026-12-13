#include "GltfAsset.h"
#include "ModelLibrary.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <cstring>
#pragma warning(push, 0)
#include "Dependencies/nlohmann/json.hpp"
#pragma warning(pop)

namespace
{
    void Check(bool condition, const char* message)
    {
        if (!condition)
        {
            throw std::runtime_error(message);
        }
    }

    bool Near(float a, float b)
    {
        return std::abs(a - b) < .002f;
    }

    void Same(const Gltf::Matrix& a, const Gltf::Matrix& b)
    {
        for (int i = 0; i < 16; ++i)
        {
            Check(Near(a.v[i], b.v[i]), "Matrix mismatch");
        }
    }

    void Mutate(const std::wstring& source, const std::function<void(nlohmann::json&)>& edit)
    {
        std::ifstream file(source.c_str(), std::ios::binary | std::ios::ate);
        Check(static_cast<bool>(file), "Cannot read mutation fixture");
        std::vector<char> bytes(static_cast<size_t>(file.tellg()));
        file.seekg(0);
        file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        std::uint32_t oldLength;
        std::memcpy(&oldLength, bytes.data() + 12, 4);
        auto metadata = nlohmann::json::parse(bytes.data() + 20, bytes.data() + 20 + oldLength);
        edit(metadata);
        std::string json = metadata.dump();
        while (json.size() % 4)
        {
            json += ' ';
        }
        const std::uint32_t header[] = {
            0x46546c67, 2, static_cast<std::uint32_t>(20 + json.size() + bytes.size() - 20 - oldLength),
            static_cast<std::uint32_t>(json.size()), 0x4e4f534a};
        const std::wstring target = L"x64/GltfTests/invalid.glb";
        {
            std::ofstream out(target.c_str(), std::ios::binary);
            out.write(reinterpret_cast<const char*>(header), sizeof(header));
            out.write(json.data(), static_cast<std::streamsize>(json.size()));
            out.write(bytes.data() + 20 + oldLength,
                      static_cast<std::streamsize>(bytes.size() - 20 - oldLength));
        }
        std::string error;
        Check(!Gltf::Asset::Load(target, error), "Malformed GLB was accepted");
        Check(!error.empty(), "Failure has no diagnostic");
    }

    void MathAndSampling()
    {
        // Camera-facing +X/+Y/+Z triangles must be front faces under GL_CW.
        // This matches GltfRenderer::Flush and guards against disappearing exterior walls.
        const auto clockwise = [](Gltf::Vec4 a, Gltf::Vec4 b, Gltf::Vec4 c)
        {
            const auto screen = [](Gltf::Vec4 p)
            {
                return std::array<float, 2>{{p[0] - p[1], p[2] - .5f * (p[0] + p[1])}};
            };
            const auto x = screen(a), y = screen(b), z = screen(c);
            return (y[0] - x[0]) * (z[1] - x[1]) - (y[1] - x[1]) * (z[0] - x[0]) < 0;
        };
        Check(clockwise({{1, 0, 0, 1}}, {{1, 1, 0, 1}}, {{1, 1, 1, 1}}), "Isometric +X front winding");
        Check(clockwise({{0, 1, 0, 1}}, {{0, 1, 1, 1}}, {{1, 1, 1, 1}}), "Isometric +Y front winding");
        Check(clockwise({{0, 0, 1, 1}}, {{1, 0, 1, 1}}, {{1, 1, 1, 1}}), "Isometric +Z front winding");
        const auto m = Gltf::Placement(10, 20, 30, 0, 2, 2, 2);
        auto up = Gltf::Transform(m, {{0, 1, 0, 1}});
        Check(Near(up[0], 10) && Near(up[1], 20) && Near(up[2], 32), "Y-up conversion");
        auto front = Gltf::Transform(m, {{0, 0, 1, 1}});
        Check(Near(front[1], 18), "Forward conversion");
        auto q = Gltf::Slerp({{0, 0, 0, 1}}, {{0, 1, 0, 0}}, .5f);
        Check(Near(q[1], std::sqrt(.5f)) && Near(q[3], std::sqrt(.5f)), "Quaternion shortest arc");
        q = Gltf::Slerp({{0, 0, 0, 1}}, {{0, 0, 0, -1}}, .5f);
        Check(Near(std::abs(q[3]), 1), "Antipodal quaternion");
        Gltf::Asset asset;
        asset.nodes.emplace_back();
        asset.order.push_back(0);
        Gltf::Clip clip;
        clip.name = "sample";
        clip.duration = 1;
        Gltf::Channel c;
        c.node = 0;
        c.path = 0;
        c.times = {0, 1};
        c.values = {{{0, 0, 0, 0}}, {{2, 0, 0, 0}}};
        c.interpolation = 1;
        clip.channels.push_back(c);
        asset.clips.push_back(clip);
        Check(Near(asset.Evaluate("sample", .25).global[0].v[12], .5f), "Linear animation");
        Check(Near(asset.Evaluate("sample", 1.25).global[0].v[12], .5f), "Animation loop");
        Check(Near(asset.Evaluate("sample", 1.25, false).global[0].v[12], 2), "One-shot clamping");
        asset.clips[0].channels[0].interpolation = 0;
        Check(Near(asset.Evaluate("sample", .75).global[0].v[12], 0), "Step animation");
        auto& cubic = asset.clips[0].channels[0];
        cubic.interpolation = 2;
        cubic.values = {{{0, 0, 0, 0}}, {{0, 0, 0, 0}}, {{0, 0, 0, 0}},
                        {{0, 0, 0, 0}}, {{2, 0, 0, 0}}, {{0, 0, 0, 0}}};
        Check(Near(asset.Evaluate("sample", .5).global[0].v[12], 1), "Cubic animation");
        const auto blended =
            asset.Blend(asset.Evaluate("sample", 0), asset.Evaluate("sample", 1, false), .5f);
        Check(Near(blended.global[0].v[12], 1), "Transition blend");
    }

    void BuildingBands(ModelLibrary& library)
    {
        using namespace Gltf;
        // A slanted triangle crossing both cut planes, with a separate ground-only detail.
        Asset source;
        source.nodes.resize(2);
        source.nodes[0].name = "Fixture__Shell";
        source.nodes[1].name = "Fixture__ExistingDetails";
        source.bindGlobal.resize(2);
        Primitive wall;
        wall.node = 0;
        const float positions[][3] = {{0, 0, 0}, {1, 1, 0}, {0, 1, 0}};
        for (const auto& position : positions)
        {
            Vertex v{};
            std::copy(position, position + 3, v.position);
            v.normal[2] = 1;
            v.uv[0] = position[1];
            std::fill(v.color, v.color + 4, 1.0f);
            wall.vertices.push_back(v);
        }
        wall.indices = {0, 1, 2};
        source.primitives.push_back(wall);
        auto door = wall;
        door.node = 1;
        door.material.color[0] = .123f;
        source.primitives.push_back(door);
        std::string error;
        const auto floor = source.BuildingBand(.25f, .75f, true, error);
        const auto ground = source.BuildingBand(.25f, .75f, false, error);
        Check(floor && ground, "Building slice failed");
        Check(floor->primitives.size() == 1 && ground->primitives.size() == 2,
              "Ground-only details repeated on an upper floor");
        for (const auto& p : floor->primitives)
        {
            for (const auto& v : p.vertices)
            {
                Check(v.position[1] >= -.0001f && v.position[1] <= .5001f, "Band outside cut planes");
                Check(Near(v.uv[0], v.position[1] + .25f), "Clipped UV interpolation");
                Check(Near(v.normal[2], 1), "Clipped normal changed");
            }
        }
        Check(!source.BuildingBand(1, 1, true, error), "Empty band accepted");
        source.skins.emplace_back();
        Check(!source.BuildingBand(0, 1, true, error), "Skinned building slice accepted");
        for (const auto id : {"ENV_Building_Habitat", "ENV_Building_EternaLab",
                              "ENV_Building_AbandonedFactory", "ENV_Building_OutskirtsWorkshop"})
        {
            const auto profile = library.BuildingFor(id);
            const auto original = library.Get(id);
            Check(profile && original, "Building profile unavailable");
            for (int count : {1, 2, 4, 8})
            {
                Check(profile->Floors(profile->Height(count, library.Units()), library.Units()) == count,
                      "Unstable floor count");
                if (count < 8)
                {
                    const auto difference =
                        profile->Height(count + 1, library.Units()) - profile->Height(count, library.Units());
                    Check(Near(static_cast<float>(difference), profile->floorHeight * library.Units()),
                          "Floor height changes with building height");
                }
            }
            const auto repeated = library.Get(profile->floor);
            Check(repeated && repeated == library.Get(profile->floor), "Floor mesh was not shared");
            Check(repeated->primitives.size() < original->primitives.size(), "Floor materials not batched");
            const auto base = library.Get(profile->ground), roof = library.Get(profile->roof);
            Check(base && roof, "Incomplete building module set");
            if (std::string(id) == "ENV_Building_OutskirtsWorkshop")
            {
                float rear = roof->maximum[2], front = roof->minimum[2];
                for (const auto& part : roof->primitives)
                {
                    for (const auto& vertex : part.vertices)
                    {
                        if (Near(vertex.position[1], roof->maximum[1]))
                        {
                            rear = (std::min)(rear, vertex.position[2]);
                            front = (std::max)(front, vertex.position[2]);
                        }
                    }
                }
                Check(Near(rear, roof->minimum[2]) && Near(front, roof->maximum[2]),
                      "Workshop roof does not cover the full building depth");
            }
            Check(Near(roof->minimum[1], 0.f) && roof->maximum[1] > .2f,
                  "Roof must include a wall collar below the trim");
            Check(Near(base->maximum[1], profile->groundHeight) &&
                      Near(repeated->maximum[1], profile->floorHeight),
                  "Wall module does not reach its roof seam");
            for (const auto& module : {base, repeated, roof})
            {
                Check(module->nodes.size() == 1 && module->skins.empty() && module->clips.empty(),
                      "Module transform was not baked");
                for (const auto& p : module->primitives)
                {
                    for (const auto& v : p.vertices)
                    {
                        Check(v.position[0] >= original->minimum[0] - .001f &&
                                  v.position[0] <= original->maximum[0] + .001f &&
                                  v.position[2] >= original->minimum[2] - .001f &&
                                  v.position[2] <= original->maximum[2] + .001f,
                              "Module moved horizontally relative to its doorway");
                        const float length = std::sqrt(v.normal[0] * v.normal[0] + v.normal[1] * v.normal[1] +
                                                       v.normal[2] * v.normal[2]);
                        Check(Near(length, 1), "Module normal not normalized");
                    }
                }
            }
        }
    }
} // namespace

int main()
{
    try
    {
        MathAndSampling();
        ModelLibrary library;
        BuildingBands(library);
        const auto ids = library.AssetIds();
        Check(ids.size() >= 73, "Registry or part catalog failed");
        size_t clips = 0;
        for (const auto& id : ids)
        {
            const auto asset = library.Get(id);
            Check(static_cast<bool>(asset), "Registered GLB failed to load");
            clips += asset->clips.size();
            Check(!asset->primitives.empty(), "Asset has no primitives");
            for (const auto& clip : asset->clips)
            {
                const auto a = asset->Evaluate(clip.name, .23),
                           b = asset->Evaluate(clip.name, clip.duration + .23);
                for (size_t node = 0; node < a.global.size(); ++node)
                {
                    Same(a.global[node], b.global[node]);
                }
            }
        }
        Check(clips >= 46, "Expected clips missing");
        const auto rig = library.Get(library.Role("npc_rig"));
        Check(rig && rig->skins[0].joints.size() == 16, "NPC rig");
        for (int job : {0, 1, 2, 3, 5, 6})
        {
            for (std::uint64_t id = 1; id <= 210; ++id)
            {
                const auto parts = library.Appearance(job, id);
                Check(parts.size() >= 10 && parts.size() <= 14, "Invalid modular preset");
                Check(parts == library.Appearance(job, id), "Appearance identity is unstable");
                for (const auto& part : parts)
                {
                    Check(library.Get(part) != nullptr, "Missing appearance part");
                }
            }
        }
        const std::wstring partPath =
            library.Root() + L"Blender_Rigged_v2/exports/npc_parts/NPC_Head_00_Masculine.glb";
        std::string error;
        auto part = Gltf::Asset::Load(partPath, error);
        Check(part != nullptr, "Head part fixture");
        auto permuted = *rig;
        auto& skin = permuted.skins[0];
        std::rotate(skin.joints.begin(), skin.joints.begin() + 3, skin.joints.end());
        std::rotate(skin.inverseBind.begin(), skin.inverseBind.begin() + 3, skin.inverseBind.end());
        const auto original = *part;
        Check(part->BindTo(permuted, error), "Name-based joint remapping");
        for (size_t i = 0; i < part->primitives.size(); ++i)
        {
            for (size_t v = 0; v < part->primitives[i].vertices.size(); ++v)
            {
                for (int k = 0; k < 4; ++k)
                {
                    const auto before = static_cast<size_t>(original.primitives[i].vertices[v].joints[k]);
                    const auto after = static_cast<size_t>(part->primitives[i].vertices[v].joints[k]);
                    Check(original.nodes[original.skins[0].joints[before]].name ==
                              permuted.nodes[skin.joints[after]].name,
                          "Remap used joint array order");
                }
            }
        }
        auto incompatible = *rig;
        incompatible.skins[0].inverseBind[0].v[12] += 1;
        part = Gltf::Asset::Load(partPath, error);
        Check(!part->BindTo(incompatible, error), "Incompatible bind pose accepted");
        const auto staticPath =
            library.Root() + L"LowPoly_Cyberpunk_v1/meshes/environment/ENV_Building_Habitat.glb";
        Mutate(staticPath,
               [](nlohmann::json& j)
               {
                   j["accessors"][0]["count"] = 999999999;
               });
        Mutate(staticPath,
               [](nlohmann::json& j)
               {
                   j["bufferViews"][0]["byteOffset"] = 999999999;
               });
        Mutate(staticPath,
               [](nlohmann::json& j)
               {
                   j["extensionsRequired"] = {"KHR_draco_mesh_compression"};
               });
        Mutate(staticPath,
               [](nlohmann::json& j)
               {
                   j["buffers"][0]["uri"] = "../external.bin";
               });
        Mutate(staticPath,
               [](nlohmann::json& j)
               {
                   j["nodes"][0]["children"] = {0};
               });
        Check(!Gltf::Asset::Load(L"x64/GltfTests/missing.glb", error), "Missing asset accepted");
        std::cout
            << ids.size() << " assets (GLBs and derived building modules) / " << clips
            << " clips: registry, rig remapping, animation sampling and malformed input checks passed.\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << "GLTF regression failure: " << e.what() << "\n";
        return 1;
    }
}
