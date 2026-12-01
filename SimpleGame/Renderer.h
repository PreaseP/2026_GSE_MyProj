#pragma once
#include "RenderMetrics.h"
#include <string>
#include <vector>
#include <map>
#include <tuple>
#include <functional>
#include <cstdint>
#include <memory>
#include "Dependencies/glew.h"

struct Point
{
    double x, y, z;

    Point(double X = 0, double Y = 0, double Z = 0)
        : x(X)
        , y(Y)
        , z(Z)
    {
    }
};

struct Color
{
    float r, g, b, emission;

    Color(float R, float G, float B, float E = 0)
        : r(R)
        , g(G)
        , b(B)
        , emission(E)
    {
    }

    Color operator*(float s) const
    {
        return Color(r * s, g * s, b * s, emission);
    }

    Color Glow(float strength) const
    {
        return Color(r, g, b, strength);
    }
};

class GltfRenderer;

class Renderer
{
public:
    Renderer(int width, int height);
    ~Renderer();

    bool IsInitialized() const
    {
        return program != 0 && vao != 0 && vbo != 0 && boxVao != 0 && boxVbo != 0 && dynamicBuffers[0] != 0 &&
               dynamicBuffers[1] != 0 && staticBuffers[0] != 0 && staticBuffers[1] != 0;
    }

    void Resize(int width, int height);
    void Begin(double cameraX, double cameraY, float zoom, float daylight = 0);
    void SetVisibilityFocus(Point position);
    void SetPointerReveal(Point ray);
    void DrawOccluder(Point minimum, Point maximum, const std::function<void()>& draw);
    void Quad(Point a, Point b, Point c, Point d, Color color);
    void Box(double x, double y, double z, double w, double d, double h, Color color);
    using MeshKey = std::tuple<std::uint64_t, std::int64_t, std::int64_t, std::uint64_t>;
    void DrawCachedMesh(const MeshKey& key, Point origin, const std::function<void()>& build);
    // Immutable model in local space; the callback runs only on a cold/invalid cache.
    void DrawModel(const std::string& asset, Point origin, const std::function<void()>& build);
    bool DrawAsset(const std::string& asset, Point origin, Point scale, float yaw = 0);
    bool FitAsset(const std::string& asset, Point minimum, Point size, bool reverse = false);
    bool StackedBuilding(const std::string& asset, Point minimum, Point size, bool reverse = false);
    std::string AssetRole(const std::string& role, size_t variant = 0) const;
    void SetAssetWorld(std::uint64_t seed);
    bool DrawCharacter(std::uint64_t id, int job, Point position, double time, std::uint64_t incarnation,
                       const std::string& action = "", const char* rigOverride = nullptr);

    const RenderMetrics& Metrics() const
    {
        return metrics;
    }

    const std::wstring& CacheDirectory() const
    {
        return cacheDirectory;
    }

    void Flush();
    void Present();

    // Actual glDraw* submissions in the current frame, including post-processing.
    std::uint64_t DrawCallCount() const
    {
        return drawCalls;
    }

    void TogglePostProcessing()
    {
        postEnabled = !postEnabled;
    }

    void ToggleBloom()
    {
        bloomEnabled = !bloomEnabled;
    }

    void ToggleVignette()
    {
        vignetteEnabled = !vignetteEnabled;
    }

    void ToggleEdgeBlur()
    {
        edgeBlurEnabled = !edgeBlurEnabled;
    }

    void AdjustExposure(float delta);

    bool PostProcessingActive() const
    {
        return postEnabled && targetsReady;
    }

    bool BloomEnabled() const
    {
        return bloomEnabled;
    }

    bool VignetteEnabled() const
    {
        return vignetteEnabled;
    }

    bool EdgeBlurEnabled() const
    {
        return edgeBlurEnabled;
    }

    float Exposure() const
    {
        return exposure;
    }

    int Width() const
    {
        return width;
    }

    int Height() const
    {
        return height;
    }

private:
    struct Instance
    {
        float origin[3], b[3], c[3], d[3], color[4];
        float occluderMinimum[3], occluderMaximum[3];
    };

    struct AssetPlacement
    {
        std::string asset;
        Point origin, scale, minimum, maximum;
        float yaw = 0;
    };

    struct CachedMesh
    {
        std::vector<Instance> data[2];
        std::vector<AssetPlacement> assets;
        std::uint64_t lastFrame = 0;
    };

    struct BatchEntry
    {
        MeshKey key;
        Point origin;
    };

    bool LoadModel(const std::string& asset, CachedMesh& mesh);
    void SaveModel(const std::string& asset, const CachedMesh& mesh);
    void Capture(CachedMesh& mesh, Point origin, const std::function<void()>& build);
    void RebuildStaticBatch();
    void Upload(GLuint buffer, const std::vector<Instance>& data, GLenum usage);
    void CreatePrimitiveMeshes();
    void DrawInstances(int type, GLuint buffer, GLsizei count, Point offset);
    void AppendInstance(int type, Point origin, Point b, Point c, Point d, Color color);
    void SubmitAssets(const CachedMesh& mesh, Point origin);
    void CreateTargets();
    void DeleteTargets();
    GLuint Blur(int firstTarget, GLuint source, int passes);
    GLuint program = 0, vao = 0, vbo = 0;
    GLuint boxVao = 0, boxVbo = 0, dynamicBuffers[2] = {};
    GLint projectionLocation = -1, offsetLocation = -1, boxLocation = -1;
    GLint revealFocusLocation = -1, revealEnabledLocation = -1;
    GLint pointerRevealLocation = -1, pointerRayLocation = -1;
    std::vector<Instance> instances[2];
    std::vector<Instance> capturedInstances[2];
    std::vector<AssetPlacement> capturedAssets;
    std::unique_ptr<GltfRenderer> gltf;
    std::map<MeshKey, CachedMesh> meshCache;
    std::vector<BatchEntry> cachedDraws, previousBatch;
    std::map<std::string, CachedMesh> models;
    GLuint staticBuffers[2] = {};
    GLsizei staticCounts[2] = {};
    Point batchOrigin;
    bool staticDirty = true;
    RenderMetrics metrics;
    std::wstring cacheDirectory;
    bool capturing = false;
    Point captureOrigin;
    Point occluderMinimum, occluderMaximum, visibilityFocus;
    Point pointerRay;
    bool taggingOccluder = false, visibilityFocusEnabled = false;
    bool pointerRevealEnabled = false;
    std::uint64_t frame = 0;
    std::uint64_t drawCalls = 0;
    GLuint blurProgram = 0, postProgram = 0, screenVao = 0, depthBuffer = 0;
    GLuint framebuffers[5] = {}, textures[5] = {};
    GLuint emissionTexture = 0;
    GLint linearLocation = -1, blurSource = -1, blurDirection = -1;
    GLint daylightLocation = -1;
    GLint postScene = -1, postBloom = -1, postBlur = -1, postExposure = -1, postEffects = -1;
    bool targetsReady = false, postEnabled = true, bloomEnabled = true, vignetteEnabled = true,
         edgeBlurEnabled = true;
    float exposure = 1.1f;
    float daylight = 0;
    int halfWidth = 1, halfHeight = 1;
    int width = 1, height = 1;
    double cameraX = 0, cameraY = 0;
    float zoom = 1;
};
