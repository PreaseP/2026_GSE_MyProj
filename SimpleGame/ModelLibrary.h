#pragma once
#include "GltfAsset.h"
#include <map>
#include <string>
#include <vector>

// Registry is rooted at Modeling/assets.json, not the process working directory.
class ModelLibrary
{
public:
    struct Building
    {
        std::string ground, floor, roof;
        Gltf::Vec4 minimum, maximum;
        float groundHeight = 0, floorHeight = 0, roofHeight = 0;
        int Floors(double requestedHeight, float units) const;
        double Height(int floors, float units) const;
    };

    ModelLibrary();
    std::shared_ptr<Gltf::Asset> Get(const std::string& id);
    std::string Role(const std::string& role, size_t variant = 0) const;
    std::vector<std::string> Appearance(int job, std::uint64_t person) const;
    bool MotionLoops(const std::string& asset, const std::string& clip) const;
    float MotionSpeed(const std::string& asset, const std::string& clip) const;
    std::vector<std::string> AssetIds() const;
    const Building* BuildingFor(const std::string& asset) const;

    float Units() const
    {
        return units;
    }

    const std::wstring& Root() const
    {
        return root;
    }

private:
    struct Entry
    {
        std::wstring path;
        bool part = false, attempted = false;
        std::shared_ptr<Gltf::Asset> asset;
    };

    struct Motion
    {
        bool loop = true;
        float speed = 0;
    };

    std::wstring root;
    std::string rig;
    float units = 20;
    std::map<std::string, Entry> entries;
    std::map<std::string, std::vector<std::string>> roles, jobPresets, presets;
    std::map<std::pair<std::string, std::string>, Motion> motions;
    std::map<std::string, Building> buildings;
};
