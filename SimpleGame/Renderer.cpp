#include "stdafx.h"
#include "Renderer.h"
#include "ShaderProgram.h"
#include "RuntimeFiles.h"
#include "CpuScopeTimer.h"
#include "GltfRenderer.h"
#include <iostream>
#include <cstddef>
#include <algorithm>
#include <cmath>

Renderer::Renderer(int w, int h)
{
    cacheDirectory = RuntimeFiles::Directory(L"MeshCache");
    Resize(w, h);
    program = ShaderPrograms::Load("SolidRect.vs", "SolidRect.fs");
    if (!program)
    {
        return;
    }

    CreatePrimitiveMeshes();
    gltf.reset(new GltfRenderer());
    linearLocation = glGetUniformLocation(program, "u_LinearOutput");
    daylightLocation = glGetUniformLocation(program, "u_Daylight");
    blurProgram = ShaderPrograms::Load("Fullscreen.vs", "Blur.fs");
    postProgram = ShaderPrograms::Load("Fullscreen.vs", "PostProcess.fs");

    if (blurProgram && postProgram)
    {
        glGenVertexArrays(1, &screenVao);
        blurSource = glGetUniformLocation(blurProgram, "u_Source");
        blurDirection = glGetUniformLocation(blurProgram, "u_Direction");
        postScene = glGetUniformLocation(postProgram, "u_Scene");
        postBloom = glGetUniformLocation(postProgram, "u_Bloom");
        postBlur = glGetUniformLocation(postProgram, "u_Blur");
        postExposure = glGetUniformLocation(postProgram, "u_Exposure");
        postEffects = glGetUniformLocation(postProgram, "u_Effects");
        CreateTargets();
    }
    else
    {
        std::cerr << u8"후처리 셰이더 초기화 실패: 기본 렌더링으로 표시합니다.\n";
    }
}

Renderer::~Renderer()
{
    gltf.reset();
    glDeleteBuffers(2, staticBuffers);

    glDeleteBuffers(2, dynamicBuffers);
    if (boxVbo)
    {
        glDeleteBuffers(1, &boxVbo);
    }

    if (boxVao)
    {
        glDeleteVertexArrays(1, &boxVao);
    }

    DeleteTargets();

    if (screenVao)
    {
        glDeleteVertexArrays(1, &screenVao);
    }

    if (blurProgram)
    {
        glDeleteProgram(blurProgram);
    }

    if (postProgram)
    {
        glDeleteProgram(postProgram);
    }

    if (vbo)
    {
        glDeleteBuffers(1, &vbo);
    }

    if (vao)
    {
        glDeleteVertexArrays(1, &vao);
    }

    if (program)
    {
        glDeleteProgram(program);
    }
}

void Renderer::Resize(int w, int h)
{
    const int newWidth = w > 0 ? w : 1, newHeight = h > 0 ? h : 1;
    const bool changed = width != newWidth || height != newHeight;
    width = newWidth;
    height = newHeight;

    if (changed && blurProgram && postProgram)
    {
        CreateTargets();
    }

    glViewport(0, 0, width, height);
}

void Renderer::DeleteTargets()
{
    targetsReady = false;
    glDeleteFramebuffers(5, framebuffers);
    glDeleteTextures(5, textures);

    if (emissionTexture)
    {
        glDeleteTextures(1, &emissionTexture);
    }

    emissionTexture = 0;

    if (depthBuffer)
    {
        glDeleteRenderbuffers(1, &depthBuffer);
    }

    for (int i = 0; i < 5; ++i)
    {
        framebuffers[i] = 0;
        textures[i] = 0;
    }

    depthBuffer = 0;
}

void Renderer::CreateTargets()
{
    DeleteTargets();
    GLint textureLimit = 0, depthLimit = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &textureLimit);
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &depthLimit);

    if (width > textureLimit || height > textureLimit || width > depthLimit || height > depthLimit ||
        !screenVao)
    {
        std::cerr << u8"후처리 대상 크기를 지원하지 않아 기본 렌더링을 사용합니다.\n";
        return;
    }

    halfWidth = (width + 1) / 2;
    halfHeight = (height + 1) / 2;
    glGenFramebuffers(5, framebuffers);
    glGenTextures(5, textures);
    glGenRenderbuffers(1, &depthBuffer);
    glBindRenderbuffer(GL_RENDERBUFFER, depthBuffer);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    bool complete = depthBuffer != 0;
    glActiveTexture(GL_TEXTURE0);
    // Emission shares scene depth, so hidden neon is excluded from bloom.
    glGenTextures(1, &emissionTexture);

    if (!emissionTexture)
    {
        complete = false;
    }
    else
    {
        glBindTexture(GL_TEXTURE_2D, emissionTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    for (int i = 0; i < 5; ++i)
    {
        if (!framebuffers[i] || !textures[i])
        {
            complete = false;
            break;
        }

        glBindTexture(GL_TEXTURE_2D, textures[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, i == 0 ? width : halfWidth, i == 0 ? height : halfHeight,
                     0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffers[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures[i], 0);

        if (i == 0)
        {
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthBuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, emissionTexture, 0);
            const GLenum outputs[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
            glDrawBuffers(2, outputs);
        }
        else
        {
            glDrawBuffer(GL_COLOR_ATTACHMENT0);
        }

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            complete = false;
            break;
        }
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);

    if (!complete)
    {
        DeleteTargets();
        std::cerr << u8"HDR 렌더 버퍼 생성 실패: 기본 렌더링으로 표시합니다.\n";
        return;
    }

    targetsReady = true;
}

void Renderer::AdjustExposure(float delta)
{
    exposure = (std::max)(.25f, (std::min)(3.0f, exposure + delta));
}

void Renderer::Begin(double x, double y, float scale, float daylightAmount)
{
    drawCalls = 0;
    metrics = {};
    cameraX = x;
    cameraY = y;
    zoom = scale;
    daylight = daylightAmount;
    visibilityFocusEnabled = false;
    pointerRevealEnabled = false;
    ++frame;
    instances[0].clear();
    instances[1].clear();
    cachedDraws.clear();
    if (gltf)
    {
        gltf->Begin();
    }
    glBindFramebuffer(GL_FRAMEBUFFER, PostProcessingActive() ? framebuffers[0] : 0);
    glViewport(0, 0, width, height);
    glDisable(GL_FRAMEBUFFER_SRGB);
    const float red = .018f + .58f * daylight, green = .025f + .69f * daylight,
                blue = .055f + .75f * daylight;

    if (PostProcessingActive())
    {
        const GLfloat background[] = {std::pow(red, 2.2f), std::pow(green, 2.2f), std::pow(blue, 2.2f), 1};
        const GLfloat noEmission[] = {0, 0, 0, 1};
        glClearBufferfv(GL_COLOR, 0, background);
        glClearBufferfv(GL_COLOR, 1, noEmission);
        glClear(GL_DEPTH_BUFFER_BIT);
    }
    else
    {
        glClearColor(red, green, blue, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
}

void Renderer::CreatePrimitiveMeshes()
{
    // Immutable geometry is uploaded once. Every object is an instance of one of these meshes.
    struct PrimitiveVertex
    {
        float x, y, z, shade;
    };

    const PrimitiveVertex quad[] = {{0, 0, 0, 1}, {1, 0, 0, 1}, {1, 1, 0, 1},
                                    {0, 0, 0, 1}, {1, 1, 0, 1}, {0, 1, 0, 1}};
    const PrimitiveVertex box[] = {
        {1, 0, 0, .64f}, {1, 1, 0, .64f}, {1, 1, 1, .64f}, {1, 0, 0, .64f}, {1, 1, 1, .64f}, {1, 0, 1, .64f},
        {0, 1, 0, .82f}, {1, 1, 0, .82f}, {1, 1, 1, .82f}, {0, 1, 0, .82f}, {1, 1, 1, .82f}, {0, 1, 1, .82f},
        {0, 0, 1, 1},    {1, 0, 1, 1},    {1, 1, 1, 1},    {0, 0, 1, 1},    {1, 1, 1, 1},    {0, 1, 1, 1}};

    glGenVertexArrays(1, &vao);
    glGenVertexArrays(1, &boxVao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &boxVbo);
    glGenBuffers(2, dynamicBuffers);
    glGenBuffers(2, staticBuffers);

    if (!vao || !boxVao || !vbo || !boxVbo || !dynamicBuffers[0] || !dynamicBuffers[1] || !staticBuffers[0] ||
        !staticBuffers[1])
    {
        std::cerr << u8"기본 메시 버퍼를 생성하지 못했습니다.\n";
        return;
    }

    for (int type = 0; type < 2; ++type)
    {
        glBindVertexArray(type == 0 ? vao : boxVao);
        glBindBuffer(GL_ARRAY_BUFFER, type == 0 ? vbo : boxVbo);
        glBufferData(GL_ARRAY_BUFFER, type == 0 ? sizeof(quad) : sizeof(box), type == 0 ? quad : box,
                     GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(PrimitiveVertex), nullptr);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(PrimitiveVertex),
                              reinterpret_cast<void*>(offsetof(PrimitiveVertex, shade)));
        instances[type].reserve(2048);
    }

    glBindVertexArray(0);
    projectionLocation = glGetUniformLocation(program, "u_Projection");
    offsetLocation = glGetUniformLocation(program, "u_Offset");
    boxLocation = glGetUniformLocation(program, "u_Box");
    revealFocusLocation = glGetUniformLocation(program, "u_RevealFocus");
    revealEnabledLocation = glGetUniformLocation(program, "u_RevealEnabled");
    pointerRevealLocation = glGetUniformLocation(program, "u_PointerReveal");
    pointerRayLocation = glGetUniformLocation(program, "u_PointerRay");
}

void Renderer::SetVisibilityFocus(Point position)
{
    visibilityFocus = position;
    visibilityFocusEnabled = true;
}

void Renderer::SetPointerReveal(Point ray)
{
    pointerRay = ray;
    pointerRevealEnabled = true;
}

void Renderer::DrawOccluder(Point minimum, Point maximum, const std::function<void()>& draw)
{
    const Point previousMinimum = occluderMinimum, previousMaximum = occluderMaximum;
    const bool previousTagging = taggingOccluder;
    occluderMinimum = minimum;
    occluderMaximum = maximum;
    taggingOccluder = true;
    draw();
    occluderMinimum = previousMinimum;
    occluderMaximum = previousMaximum;
    taggingOccluder = previousTagging;
}

void Renderer::AppendInstance(int type, Point origin, Point b, Point c, Point d, Color color)
{
    ++metrics.primitiveSubmissions;
    const Point base = capturing ? captureOrigin : Point(cameraX, cameraY, 0);
    Instance instance = {{static_cast<float>(origin.x - base.x), static_cast<float>(origin.y - base.y),
                          static_cast<float>(origin.z - base.z)},
                         {static_cast<float>(b.x), static_cast<float>(b.y), static_cast<float>(b.z)},
                         {static_cast<float>(c.x), static_cast<float>(c.y), static_cast<float>(c.z)},
                         {static_cast<float>(d.x), static_cast<float>(d.y), static_cast<float>(d.z)},
                         {color.r, color.g, color.b, color.emission},
                         {},
                         {}};
    if (taggingOccluder)
    {
        instance.occluderMinimum[0] = static_cast<float>(occluderMinimum.x - base.x);
        instance.occluderMinimum[1] = static_cast<float>(occluderMinimum.y - base.y);
        instance.occluderMinimum[2] = static_cast<float>(occluderMinimum.z - base.z);
        instance.occluderMaximum[0] = static_cast<float>(occluderMaximum.x - base.x);
        instance.occluderMaximum[1] = static_cast<float>(occluderMaximum.y - base.y);
        instance.occluderMaximum[2] = static_cast<float>(occluderMaximum.z - base.z);
    }
    (capturing ? capturedInstances[type] : instances[type]).push_back(instance);
}

void Renderer::Quad(Point a, Point b, Point c, Point d, Color color)
{
    AppendInstance(0, a, {b.x - a.x, b.y - a.y, b.z - a.z}, {c.x - a.x, c.y - a.y, c.z - a.z},
                   {d.x - a.x, d.y - a.y, d.z - a.z}, color);
}

void Renderer::Box(double x, double y, double z, double w, double d, double h, Color color)
{
    AppendInstance(1, {x, y, z}, {w, d, h}, {}, {}, color);
}

void Renderer::Capture(CachedMesh& mesh, Point origin, const std::function<void()>& build)
{
    CpuScopeTimer timer(metrics.geometryBuildMs);
    capturedInstances[0].clear();
    capturedInstances[1].clear();
    capturedAssets.clear();
    capturing = true;
    captureOrigin = origin;
    build();
    capturing = false;
    mesh.assets = std::move(capturedAssets);
    for (int type = 0; type < 2; ++type)
    {
        mesh.data[type] = std::move(capturedInstances[type]);
    }
}

void Renderer::DrawCachedMesh(const MeshKey& key, Point origin, const std::function<void()>& build)
{
    auto found = meshCache.find(key);
    if (found == meshCache.end())
    {
        CachedMesh mesh;
        Capture(mesh, origin, build);
        found = meshCache.emplace(key, std::move(mesh)).first;
        ++metrics.chunkBuilds;
        staticDirty = true;
    }
    else
    {
        ++metrics.chunkHits;
    }
    found->second.lastFrame = frame;
    cachedDraws.push_back({key, origin});
    SubmitAssets(found->second, origin);
}

void Renderer::DrawModel(const std::string& asset, Point origin, const std::function<void()>& build)
{
    // Preserve correct capture semantics if a model is used inside a static group.
    if (capturing)
    {
        build();
        return;
    }
    ++metrics.modelSubmissions;
    auto found = models.find(asset);
    if (found == models.end())
    {
        CachedMesh mesh;
        if (!LoadModel(asset, mesh))
        {
            Capture(mesh, origin, build);
            ++metrics.modelBuilds;
            metrics.events.push_back({asset, "build"});
            if (mesh.assets.empty())
            {
                SaveModel(asset, mesh);
            }
        }
        found = models.emplace(asset, std::move(mesh)).first;
    }
    else
    {
        ++metrics.modelHits;
    }
    const Point offset(origin.x - cameraX, origin.y - cameraY, origin.z);
    SubmitAssets(found->second, origin);
    for (int type = 0; type < 2; ++type)
    {
        for (auto instance : found->second.data[type])
        {
            instance.origin[0] += static_cast<float>(offset.x);
            instance.origin[1] += static_cast<float>(offset.y);
            instance.origin[2] += static_cast<float>(offset.z);
            if (instance.occluderMaximum[2] > instance.occluderMinimum[2])
            {
                const float translation[] = {static_cast<float>(offset.x), static_cast<float>(offset.y),
                                             static_cast<float>(offset.z)};
                for (int axis = 0; axis < 3; ++axis)
                {
                    instance.occluderMinimum[axis] += translation[axis];
                    instance.occluderMaximum[axis] += translation[axis];
                }
            }
            instances[type].push_back(instance);
        }
    }
}

void Renderer::SetAssetWorld(std::uint64_t seed)
{
    if (gltf)
    {
        gltf->World(seed);
    }
}

std::string Renderer::AssetRole(const std::string& role, size_t variant) const
{
    return gltf ? gltf->Library().Role(role, variant) : std::string();
}

bool Renderer::DrawCharacter(std::uint64_t id, int job, Point position, double time,
                             std::uint64_t incarnation, const std::string& action, const char* rigOverride)
{
    return gltf && gltf->Character(id, job,
                                   {{static_cast<float>(position.x), static_cast<float>(position.y),
                                     static_cast<float>(position.z), 1}},
                                   time, incarnation, action, rigOverride);
}

bool Renderer::DrawAsset(const std::string& asset, Point origin, Point scale, float yaw)
{
    if (!gltf || !gltf->HasStatic(asset))
    {
        return false;
    }
    AssetPlacement placement{asset,
                             origin,
                             scale,
                             taggingOccluder ? occluderMinimum : Point(),
                             taggingOccluder ? occluderMaximum : Point(),
                             yaw};
    if (capturing)
    {
        for (auto p : {&placement.origin, &placement.minimum, &placement.maximum})
        {
            p->x -= captureOrigin.x;
            p->y -= captureOrigin.y;
            p->z -= captureOrigin.z;
        }
        capturedAssets.push_back(std::move(placement));
        return true;
    }
    return gltf->Static(asset,
                        Gltf::Placement(static_cast<float>(origin.x), static_cast<float>(origin.y),
                                        static_cast<float>(origin.z), yaw, static_cast<float>(scale.x),
                                        static_cast<float>(scale.y), static_cast<float>(scale.z)),
                        {{static_cast<float>(placement.minimum.x), static_cast<float>(placement.minimum.y),
                          static_cast<float>(placement.minimum.z), 0}},
                        {{static_cast<float>(placement.maximum.x), static_cast<float>(placement.maximum.y),
                          static_cast<float>(placement.maximum.z), 0}});
}

bool Renderer::FitAsset(const std::string& asset, Point minimum, Point size, bool reverse)
{
    if (!gltf || !gltf->HasStatic(asset))
    {
        return false;
    }
    const auto model = gltf->Library().Get(asset);
    const Point lower(reverse ? -model->maximum[0] : model->minimum[0],
                      reverse ? model->minimum[2] : -model->maximum[2], model->minimum[1]);
    const Point extent(model->maximum[0] - model->minimum[0], model->maximum[2] - model->minimum[2],
                       model->maximum[1] - model->minimum[1]);
    if (extent.x <= .0001 || extent.y <= .0001 || extent.z <= .0001)
    {
        return false;
    }
    const Point scale(size.x / extent.x, size.y / extent.y, size.z / extent.z);
    return DrawAsset(
        asset, {minimum.x - lower.x * scale.x, minimum.y - lower.y * scale.y, minimum.z - lower.z * scale.z},
        scale, reverse ? 3.14159265359f : 0);
}

bool Renderer::StackedBuilding(const std::string& asset, Point minimum, Point size, bool reverse)
{
    if (!gltf || !std::isfinite(size.x) || !std::isfinite(size.y) || !std::isfinite(size.z) || size.x <= 2 ||
        size.y <= 2 || size.z <= 0)
    {
        return false;
    }
    const auto& library = gltf->Library();
    const auto profile = library.BuildingFor(asset);
    if (!profile || !gltf->HasStatic(profile->ground) || !gltf->HasStatic(profile->floor) ||
        !gltf->HasStatic(profile->roof))
    {
        return false; // Fall back as a whole; never leave only some floors visible.
    }
    const double extentX = profile->maximum[0] - profile->minimum[0];
    const double extentY = profile->maximum[2] - profile->minimum[2];
    if (extentX <= .0001 || extentY <= .0001)
    {
        return false;
    }
    const double units = library.Units();
    const int floors = profile->Floors(size.z, library.Units());
    const double height = profile->Height(floors, library.Units());
    const Point scale(size.x / extentX, size.y / extentY, units);
    const double lowerX = reverse ? -profile->maximum[0] : profile->minimum[0];
    const double lowerY = reverse ? profile->minimum[2] : -profile->maximum[2];
    const Point origin(minimum.x - lowerX * scale.x, minimum.y - lowerY * scale.y, minimum.z);
    const float yaw = reverse ? 3.14159265359f : 0;
    DrawOccluder({minimum.x - 4, minimum.y - 4, minimum.z},
                 {minimum.x + size.x + 4, minimum.y + size.y + 6, minimum.z + height + 1},
                 [&]()
                 {
                     DrawAsset(profile->ground, origin, scale, yaw);
                     double level = minimum.z + profile->groundHeight * units;
                     for (int floor = 1; floor < floors; ++floor)
                     {
                         DrawAsset(profile->floor, {origin.x, origin.y, level}, scale, yaw);
                         // A shallow slab caps the open section and makes the floor boundary readable.
                         Box(minimum.x + 1, minimum.y + 1, level - 1, size.x - 2, size.y - 2, 2,
                             Color(.14f, .19f, .23f));
                         level += profile->floorHeight * units;
                     }
                     DrawAsset(profile->roof, {origin.x, origin.y, level}, scale, yaw);
                 });
    return true;
}

void Renderer::SubmitAssets(const CachedMesh& mesh, Point origin)
{
    for (const auto& p : mesh.assets)
    {
        const Point at(p.origin.x + origin.x, p.origin.y + origin.y, p.origin.z + origin.z);
        const Point lower(p.minimum.x + origin.x, p.minimum.y + origin.y, p.minimum.z + origin.z);
        const Point upper(p.maximum.x + origin.x, p.maximum.y + origin.y, p.maximum.z + origin.z);
        gltf->Static(
            p.asset,
            Gltf::Placement(static_cast<float>(at.x), static_cast<float>(at.y), static_cast<float>(at.z),
                            p.yaw, static_cast<float>(p.scale.x), static_cast<float>(p.scale.y),
                            static_cast<float>(p.scale.z)),
            {{static_cast<float>(lower.x), static_cast<float>(lower.y), static_cast<float>(lower.z), 0}},
            {{static_cast<float>(upper.x), static_cast<float>(upper.y), static_cast<float>(upper.z), 0}});
    }
}

void Renderer::Upload(GLuint buffer, const std::vector<Instance>& data, GLenum usage)
{
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(Instance), data.empty() ? nullptr : data.data(),
                 usage);
    ++metrics.uploadCalls;
    metrics.uploadBytes += data.size() * sizeof(Instance);
}

void Renderer::RebuildStaticBatch()
{
    bool changed = staticDirty || cachedDraws.size() != previousBatch.size();
    if (!changed)
    {
        for (size_t i = 0; i < cachedDraws.size(); ++i)
        {
            const auto& a = cachedDraws[i];
            const auto& b = previousBatch[i];
            if (a.key != b.key || a.origin.x != b.origin.x || a.origin.y != b.origin.y ||
                a.origin.z != b.origin.z)
            {
                changed = true;
                break;
            }
        }
    }
    if (!changed)
    {
        return;
    }
    CpuScopeTimer timer(metrics.staticBatchMs);
    // A stable nearby anchor keeps double precision camera subtraction outside the GPU.
    batchOrigin = {cameraX, cameraY, 0};
    std::vector<Instance> merged[2];
    size_t sizes[2] = {};
    for (const auto& entry : cachedDraws)
    {
        const auto& mesh = meshCache.at(entry.key);
        for (int type = 0; type < 2; ++type)
        {
            sizes[type] += mesh.data[type].size();
        }
    }
    for (int type = 0; type < 2; ++type)
    {
        merged[type].reserve(sizes[type]);
    }
    for (const auto& entry : cachedDraws)
    {
        const auto& mesh = meshCache.at(entry.key);
        const Point offset(entry.origin.x - batchOrigin.x, entry.origin.y - batchOrigin.y,
                           entry.origin.z - batchOrigin.z);
        for (int type = 0; type < 2; ++type)
        {
            for (auto instance : mesh.data[type])
            {
                instance.origin[0] += static_cast<float>(offset.x);
                instance.origin[1] += static_cast<float>(offset.y);
                instance.origin[2] += static_cast<float>(offset.z);
                if (instance.occluderMaximum[2] > instance.occluderMinimum[2])
                {
                    const float translation[] = {static_cast<float>(offset.x), static_cast<float>(offset.y),
                                                 static_cast<float>(offset.z)};
                    for (int axis = 0; axis < 3; ++axis)
                    {
                        instance.occluderMinimum[axis] += translation[axis];
                        instance.occluderMaximum[axis] += translation[axis];
                    }
                }
                merged[type].push_back(instance);
            }
        }
    }
    for (int type = 0; type < 2; ++type)
    {
        Upload(staticBuffers[type], merged[type], GL_STATIC_DRAW);
        staticCounts[type] = static_cast<GLsizei>(merged[type].size());
    }
    previousBatch = cachedDraws;
    staticDirty = false;
    ++metrics.batchRebuilds;
}

void Renderer::DrawInstances(int type, GLuint buffer, GLsizei count, Point offset)
{
    if (count == 0)
    {
        return;
    }

    glBindVertexArray(type == 0 ? vao : boxVao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    const size_t offsets[] = {offsetof(Instance, origin),
                              offsetof(Instance, b),
                              offsetof(Instance, c),
                              offsetof(Instance, d),
                              offsetof(Instance, color),
                              offsetof(Instance, occluderMinimum),
                              offsetof(Instance, occluderMaximum)};

    for (GLuint index = 0; index < 7; ++index)
    {
        glEnableVertexAttribArray(index + 2);
        glVertexAttribPointer(index + 2, index == 4 ? 4 : 3, GL_FLOAT, GL_FALSE, sizeof(Instance),
                              reinterpret_cast<void*>(offsets[index]));
        glVertexAttribDivisor(index + 2, 1);
    }

    glUniform1i(boxLocation, type == 1);
    glUniform3f(offsetLocation, static_cast<float>(offset.x), static_cast<float>(offset.y),
                static_cast<float>(offset.z));
    glDrawArraysInstanced(GL_TRIANGLES, 0, type == 0 ? 6 : 18, count);
    ++drawCalls;
}

void Renderer::Flush()
{
    if (!IsInitialized())
    {
        return;
    }

    glUseProgram(program);
    glUniform1i(linearLocation, PostProcessingActive() ? 1 : 0);
    glUniform1f(daylightLocation, daylight);
    glUniform2f(projectionLocation, zoom * 2 / width, zoom * 2 / height);
    glUniform1i(revealEnabledLocation, visibilityFocusEnabled ? 1 : 0);
    glUniform3f(revealFocusLocation, static_cast<float>(visibilityFocus.x - cameraX),
                static_cast<float>(visibilityFocus.y - cameraY), static_cast<float>(visibilityFocus.z));
    glUniform1i(pointerRevealLocation, pointerRevealEnabled ? 1 : 0);
    glUniform3f(pointerRayLocation, static_cast<float>(pointerRay.x - cameraX),
                static_cast<float>(pointerRay.y - cameraY), static_cast<float>(pointerRay.z));

    RebuildStaticBatch();
    const Point offset(batchOrigin.x - cameraX, batchOrigin.y - cameraY, batchOrigin.z);
    for (int type = 0; type < 2; ++type)
    {
        const auto before = drawCalls;
        DrawInstances(type, staticBuffers[type], staticCounts[type], offset);
        metrics.staticDraws += drawCalls - before;
        metrics.staticInstances += staticCounts[type];
    }
    for (int type = 0; type < 2; ++type)
    {
        metrics.dynamicInstances += instances[type].size();
        if (!instances[type].empty())
        {
            Upload(dynamicBuffers[type], instances[type], GL_STREAM_DRAW);
            const auto before = drawCalls;
            DrawInstances(type, dynamicBuffers[type], static_cast<GLsizei>(instances[type].size()), {});
            metrics.dynamicDraws += drawCalls - before;
        }
    }

    if (gltf)
    {
        gltf->Flush(static_cast<float>(cameraX), static_cast<float>(cameraY), zoom * 2 / width,
                    zoom * 2 / height, PostProcessingActive(), daylight, visibilityFocusEnabled,
                    {{static_cast<float>(visibilityFocus.x), static_cast<float>(visibilityFocus.y),
                      static_cast<float>(visibilityFocus.z), 1}},
                    pointerRevealEnabled,
                    {{static_cast<float>(pointerRay.x), static_cast<float>(pointerRay.y),
                      static_cast<float>(pointerRay.z), 1}},
                    drawCalls, metrics);
    }

    // CPU chunk cache follows streaming; the aggregate GPU buffers are reused.
    for (auto it = meshCache.begin(); it != meshCache.end();)
    {
        if (it->second.lastFrame != frame)
        {
            it = meshCache.erase(it);
        }
        else
        {
            ++it;
        }
    }

    for (const auto& entry : meshCache)
    {
        for (const auto& data : entry.second.data)
        {
            metrics.cacheBytes += data.size() * sizeof(Instance);
        }
    }
    for (const auto& entry : models)
    {
        for (const auto& data : entry.second.data)
        {
            metrics.cacheBytes += data.size() * sizeof(Instance);
        }
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glUseProgram(0);
}

GLuint Renderer::Blur(int firstTarget, GLuint source, int passes)
{
    glUseProgram(blurProgram);
    glUniform1i(blurSource, 0);
    glViewport(0, 0, halfWidth, halfHeight);

    for (int pass = 0; pass < passes; ++pass)
    {
        const int target = firstTarget + (pass % 2);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffers[target]);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, source);
        glUniform2f(blurDirection, pass % 2 == 0 ? 1.0f / halfWidth : 0,
                    pass % 2 == 1 ? 1.0f / halfHeight : 0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        ++drawCalls;
        ++metrics.postDraws;
        source = textures[target];
    }

    return source;
}

void Renderer::Present()
{
    if (!PostProcessingActive())
    {
        return;
    }

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glBindVertexArray(screenVao);
    const GLuint bloom = bloomEnabled ? Blur(1, emissionTexture, 8) : emissionTexture;
    const GLuint softScene = edgeBlurEnabled ? Blur(3, textures[0], 4) : textures[0];
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glUseProgram(postProgram);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, textures[0]);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloom);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, softScene);
    glUniform1i(postScene, 0);
    glUniform1i(postBloom, 1);
    glUniform1i(postBlur, 2);
    glUniform1f(postExposure, exposure);
    glUniform3f(postEffects, bloomEnabled ? 1.0f : 0.0f, vignetteEnabled ? 1.0f - .5f * daylight : 0.0f,
                edgeBlurEnabled ? 1.0f : 0.0f);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++drawCalls;
    ++metrics.postDraws;
    // Return to the default framebuffer and fixed-function state for the Korean HUD.
    for (int unit = 2; unit >= 0; --unit)
    {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    glBindVertexArray(0);
    glUseProgram(0);
}
