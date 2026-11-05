#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// CPU-only glTF representation. Matrices are column-major, in glTF space (metres, Y-up).
namespace Gltf
{
    using Vec4 = std::array<float, 4>;

    struct Matrix
    {
        float v[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    };

    Matrix Multiply(const Matrix& a, const Matrix& b);
    Matrix Placement(float x, float y, float z, float yaw, float sx, float sy, float sz);
    Vec4 Transform(const Matrix& m, Vec4 p);
    Vec4 Slerp(Vec4 a, Vec4 b, float t);

    struct TransformTRS
    {
        Vec4 translation{{0, 0, 0, 0}}, rotation{{0, 0, 0, 1}}, scale{{1, 1, 1, 0}};
    };

    struct Node
    {
        std::string name;
        int parent = -1;
        bool matrixAuthored = false;
        Matrix matrix;
        TransformTRS bind;
    };

    struct Vertex
    {
        float position[3], normal[3], joints[4], weights[4], uv[2], color[4];
    };

    struct Material
    {
        Vec4 color{{1, 1, 1, 1}}, emission{{0, 0, 0, 0}};
        float metallic = 1, roughness = 1, cutoff = .5f;
        int alphaMode = 0; // opaque, mask, ordered coverage
        bool doubleSided = false, unlit = false;
    };

    struct Primitive
    {
        std::vector<Vertex> vertices;
        std::vector<std::uint32_t> indices;
        Material material;
        int node = -1, skin = -1;
    };

    struct Skin
    {
        std::vector<int> joints;
        std::vector<Matrix> inverseBind;
    };

    struct Channel
    {
        int node = -1, path = 0, interpolation = 0; // TRS; STEP, LINEAR, CUBICSPLINE
        std::vector<float> times;
        std::vector<Vec4> values;
    };

    struct Clip
    {
        std::string name;
        float duration = 0;
        std::vector<Channel> channels;
    };

    struct Pose
    {
        std::vector<TransformTRS> local;
        std::vector<Matrix> global;
    };

    struct Asset
    {
        std::vector<Node> nodes;
        std::vector<int> order;
        std::vector<Primitive> primitives;
        std::vector<Skin> skins;
        std::vector<Clip> clips;
        std::vector<Matrix> bindGlobal;
        Vec4 minimum{{0, 0, 0, 1}}, maximum{{0, 0, 0, 1}};
        static std::shared_ptr<Asset> Load(const std::wstring& path, std::string& error);
        const Clip* FindClip(const std::string& name) const;
        Pose Evaluate(const std::string& clip, double seconds, bool loop = true) const;
        Pose Blend(const Pose& from, const Pose& to, float amount) const;
        std::vector<Matrix> Palette(const Pose& pose, size_t skin = 0) const;
        // Validates bind pose and hierarchy, then rewrites vertex joints to the common rig's order.
        bool BindTo(const Asset& rig, std::string& error);
        // Static, Y-up building band. Bakes node transforms, clips triangles and merges equal materials.
        std::shared_ptr<Asset> BuildingBand(float bottom, float top, bool facadeOnly,
                                            std::string& error) const;

    private:
        void Globals(Pose& pose) const;
    };
} // namespace Gltf
