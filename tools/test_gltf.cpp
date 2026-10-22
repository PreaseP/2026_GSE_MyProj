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
} // namespace

int main()
{
    try
    {
        MathAndSampling();
        ModelLibrary library;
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
            << ids.size() << " GLBs / " << clips
            << " clips: registry, rig remapping, animation sampling and malformed input checks passed.\n";
        return 0;
    }
    catch (const std::exception& e)
    {
        std::cerr << "GLTF regression failure: " << e.what() << "\n";
        return 1;
    }
}
