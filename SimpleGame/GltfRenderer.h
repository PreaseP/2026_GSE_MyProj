#pragma once
#include "GltfAsset.h"
#include "ModelLibrary.h"
#include "Dependencies/glew.h"
#include <map>
#include <cstdint>
#include <set>

struct RenderMetrics;

class GltfRenderer
{
public:
    GltfRenderer();
    ~GltfRenderer();

    bool Ready() const
    {
        return program != 0;
    }

    ModelLibrary& Library()
    {
        return library;
    }

    bool HasStatic(const std::string& id)
    {
        auto model = Get(id);
        return model && model->asset->skins.empty();
    }

    void Begin();
    void World(std::uint64_t seed);
    bool Static(const std::string& asset, const Gltf::Matrix& transform, Gltf::Vec4 minimum,
                Gltf::Vec4 maximum);
    bool Character(std::uint64_t id, int job, Gltf::Vec4 position, double time, std::uint64_t incarnation,
                   const std::string& action = "", const char* rigOverride = nullptr);
    void Flush(float cameraX, float cameraY, float projectionX, float projectionY, bool linear,
               float daylight, bool reveal, Gltf::Vec4 focus, bool pointerReveal, Gltf::Vec4 pointerRay,
               std::uint64_t& calls, RenderMetrics& metrics);

private:
    struct Instance
    {
        float matrix[16];
        float bones = -1;
        float minimum[3] = {}, maximum[3] = {};
    };

    struct Mesh
    {
        GLuint vao = 0, vertices = 0, indices = 0, instances = 0;
        GLsizei count = 0;
        bool skinned = false, animated = false;
        Gltf::Material material;
        std::vector<Instance> queue;
        std::vector<Instance> previous;
    };

    struct Model
    {
        std::shared_ptr<Gltf::Asset> asset;
        std::vector<Mesh> meshes;
    };

    struct Animation
    {
        Gltf::Vec4 position{{0, 0, 0, 1}};
        double last = -1, clipTime = 0, blendTime = 1;
        float yaw = 0, speed = 0, turnBaseYaw = 0;
        std::uint64_t incarnation = 0;
        std::string clip;
        Gltf::Pose displayed, from;
    };

    Model* Get(const std::string& id);
    void Queue(Model& model, const Gltf::Matrix& transform, float bones, Gltf::Vec4 minimum,
               Gltf::Vec4 maximum, const Gltf::Pose* pose = nullptr);
    ModelLibrary library;
    std::map<std::string, Model> models;
    std::map<std::uint64_t, Animation> animation;
    std::vector<Gltf::Matrix> palettes;
    std::set<std::uint64_t> failedAnimations;
    GLuint program = 0, paletteBuffer = 0, paletteTexture = 0;
    GLint paletteCapacity = 0;
    GLint pointerReveal = -1, pointerRay = -1;
    GLint daylightLocation = -1;
    GLint projection = -1, camera = -1, linearOutput = -1, revealEnabled = -1, revealFocus = -1, color = -1,
          emission = -1, surface = -1, alpha = -1, unlit = -1, doubleSided = -1;
    std::uint64_t seed = 0;
};
