#include "stdafx.h"
#include "GltfRenderer.h"
#include "RenderMetrics.h"
#include "ShaderProgram.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <exception>
#include <utility>

GltfRenderer::GltfRenderer()
{
    program = ShaderPrograms::Load("Gltf.vs", "Gltf.fs");
    if (!program)
    {
        return;
    }
    glGenBuffers(1, &paletteBuffer);
    glGenTextures(1, &paletteTexture);
    glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &paletteCapacity);
    paletteCapacity /= 4;
    if (!paletteBuffer || !paletteTexture || paletteCapacity < 256)
    {
        glDeleteProgram(program);
        program = 0;
        std::cerr << "GLB skin palette buffer unavailable; prototype graphics retained\n";
        return;
    }
    const auto uniform = [&](const char* name)
    {
        return glGetUniformLocation(program, name);
    };
    projection = uniform("u_Projection");
    camera = uniform("u_Camera");
    linearOutput = uniform("u_LinearOutput");
    daylightLocation = uniform("u_Daylight");
    revealEnabled = uniform("u_RevealEnabled");
    revealFocus = uniform("u_RevealFocus");
    pointerReveal = uniform("u_PointerReveal");
    pointerRay = uniform("u_PointerRay");
    color = uniform("u_Color");
    emission = uniform("u_Emission");
    surface = uniform("u_Surface");
    alpha = uniform("u_Alpha");
    unlit = uniform("u_Unlit");
    doubleSided = uniform("u_DoubleSided");
    glUseProgram(program);
    glUniform1i(uniform("u_Joints"), 3);
    glUseProgram(0);
    for (const auto& id : library.AssetIds())
    {
        if (!library.BuildingFor(id))
        {
            Get(id); // Buildings use their shared floor modules; retain source GLBs on the CPU.
        }
    }
}

GltfRenderer::~GltfRenderer()
{
    for (auto& row : models)
    {
        for (auto& m : row.second.meshes)
        {
            glDeleteBuffers(1, &m.vertices);
            glDeleteBuffers(1, &m.indices);
            glDeleteBuffers(1, &m.instances);
            glDeleteVertexArrays(1, &m.vao);
        }
    }
    glDeleteBuffers(1, &paletteBuffer);
    glDeleteTextures(1, &paletteTexture);
    if (program)
    {
        glDeleteProgram(program);
    }
}

void GltfRenderer::World(std::uint64_t value)
{
    if (value != seed)
    {
        seed = value;
        animation.clear();
        failedAnimations.clear();
    }
}

void GltfRenderer::Begin()
{
    palettes.clear();
    palettes.emplace_back();
    for (auto& row : models)
    {
        for (auto& m : row.second.meshes)
        {
            m.queue.clear();
        }
    }
}

GltfRenderer::Model* GltfRenderer::Get(const std::string& id)
{
    if (!Ready() || id.empty())
    {
        return nullptr;
    }
    auto found = models.find(id);
    if (found != models.end())
    {
        return found->second.asset ? &found->second : nullptr;
    }
    Model model;
    model.asset = library.Get(id);
    if (model.asset)
    {
        for (const auto& p : model.asset->primitives)
        {
            Mesh m;
            m.skinned = p.skin >= 0;
            m.animated = m.skinned;
            m.material = p.material;
            m.count = static_cast<GLsizei>(p.indices.size());
            glGenVertexArrays(1, &m.vao);
            glGenBuffers(1, &m.vertices);
            glGenBuffers(1, &m.indices);
            glGenBuffers(1, &m.instances);
            if (!m.vao || !m.vertices || !m.indices || !m.instances)
            {
                glDeleteBuffers(1, &m.vertices);
                glDeleteBuffers(1, &m.indices);
                glDeleteBuffers(1, &m.instances);
                glDeleteVertexArrays(1, &m.vao);
                for (auto& old : model.meshes)
                {
                    glDeleteBuffers(1, &old.vertices);
                    glDeleteBuffers(1, &old.indices);
                    glDeleteBuffers(1, &old.instances);
                    glDeleteVertexArrays(1, &old.vao);
                }
                model.meshes.clear();
                model.asset.reset();
                break;
            }
            glBindVertexArray(m.vao);
            glBindBuffer(GL_ARRAY_BUFFER, m.vertices);
            glBufferData(GL_ARRAY_BUFFER, p.vertices.size() * sizeof(Gltf::Vertex), p.vertices.data(),
                         GL_STATIC_DRAW);
            const auto vertex = [&](GLuint slot, GLint n, size_t offset)
            {
                glEnableVertexAttribArray(slot);
                glVertexAttribPointer(slot, n, GL_FLOAT, GL_FALSE, sizeof(Gltf::Vertex),
                                      reinterpret_cast<void*>(offset));
            };
            vertex(0, 3, offsetof(Gltf::Vertex, position));
            vertex(1, 3, offsetof(Gltf::Vertex, normal));
            vertex(2, 4, offsetof(Gltf::Vertex, joints));
            vertex(3, 4, offsetof(Gltf::Vertex, weights));
            vertex(4, 4, offsetof(Gltf::Vertex, color));
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.indices);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, p.indices.size() * sizeof(std::uint32_t), p.indices.data(),
                         GL_STATIC_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER, m.instances);
            const auto instance = [&](GLuint slot, GLint n, size_t offset)
            {
                glEnableVertexAttribArray(slot);
                glVertexAttribPointer(slot, n, GL_FLOAT, GL_FALSE, sizeof(Instance),
                                      reinterpret_cast<void*>(offset));
                glVertexAttribDivisor(slot, 1);
            };
            for (int c = 0; c < 4; ++c)
            {
                instance(6 + c, 4, offsetof(Instance, matrix) + sizeof(float) * 4 * c);
            }
            instance(10, 1, offsetof(Instance, bones));
            instance(11, 3, offsetof(Instance, minimum));
            instance(12, 3, offsetof(Instance, maximum));
            model.meshes.push_back(std::move(m));
        }
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
    found = models.emplace(id, std::move(model)).first;
    return found->second.asset ? &found->second : nullptr;
}

void GltfRenderer::Queue(Model& model, const Gltf::Matrix& transform, float bones, Gltf::Vec4 minimum,
                         Gltf::Vec4 maximum, const Gltf::Pose* pose)
{
    for (size_t i = 0; i < model.meshes.size(); ++i)
    {
        const auto& p = model.asset->primitives[i];
        auto& mesh = model.meshes[i];
        Instance instance;
        const auto world = p.skin >= 0 ? transform
                                       : Gltf::Multiply(transform, pose ? pose->global[p.node]
                                                                        : model.asset->bindGlobal[p.node]);
        std::copy(world.v, world.v + 16, instance.matrix);
        instance.bones = p.skin >= 0 ? bones : -1;
        std::copy(minimum.begin(), minimum.begin() + 3, instance.minimum);
        std::copy(maximum.begin(), maximum.begin() + 3, instance.maximum);
        mesh.queue.push_back(instance);
    }
}

bool GltfRenderer::Static(const std::string& id, const Gltf::Matrix& transform, Gltf::Vec4 minimum,
                          Gltf::Vec4 maximum)
{
    const auto model = Get(id);
    if (!model || !model->asset->skins.empty())
    {
        return false;
    }
    Queue(*model, transform, -1, minimum, maximum);
    return true;
}

bool GltfRenderer::Character(std::uint64_t id, int job, Gltf::Vec4 position, double time,
                             std::uint64_t incarnation, const std::string& action, const char* rigOverride)
try
{
    if (failedAnimations.count(id))
    {
        return false;
    }
    const bool monster = job == 4;
    const std::string rigId =
        rigOverride ? rigOverride : library.Role(monster ? "monsters" : "npc_rig", static_cast<size_t>(id));
    const auto rig = library.Get(rigId);
    if (!Ready() || !rig || rig->skins.size() != 1)
    {
        return false;
    }
    const auto parts = monster ? std::vector<std::string>{rigId} : library.Appearance(job, id);
    if (parts.empty() || palettes.size() + rig->skins[0].joints.size() > static_cast<size_t>(paletteCapacity))
    {
        return false;
    }
    std::vector<Model*> draw;
    for (const auto& part : parts)
    {
        auto model = Get(part);
        if (!model)
        {
            return false;
        }
        draw.push_back(model);
    }
    auto& state = animation[id];
    double dt = state.last < 0 ? 0 : (std::max)(0.0, time - state.last);
    const float dx = position[0] - state.position[0], dy = position[1] - state.position[1];
    const float distance = std::sqrt(dx * dx + dy * dy);
    const bool reset =
        state.last < 0 || time < state.last || dt > 1 || distance > 100 || state.incarnation != incarnation;
    if (reset)
    {
        state = Animation{};
        state.position = position;
        state.last = time;
        state.incarnation = incarnation;
        dt = 0;
    }
    const float speed = dt > .00001 && !reset ? distance / static_cast<float>(dt) : state.speed;
    state.speed = speed;
    if (speed > 1)
    {
        const float target = std::atan2(dy, dx) + 1.57079632679f;
        const float delta = std::atan2(std::sin(target - state.yaw), std::cos(target - state.yaw));
        state.yaw += delta * (1 - std::exp(-12 * static_cast<float>(dt)));
    }
    const bool hover = rig->FindClip("HoverIdle") != nullptr;
    const float walkSpeed = library.MotionSpeed(rigId, "Walk") * library.Units();
    std::string desired = speed > 1 ? (hover                                         ? "HoverMove"
                                       : speed > (std::max)(12.0f, walkSpeed * 1.6f) ? "Run"
                                                                                     : "Walk")
                                    : (hover ? "HoverIdle" : "Idle");
    if (!action.empty() && rig->FindClip(action))
    {
        desired = action;
    }
    if (!rig->FindClip(desired))
    {
        desired = rig->FindClip("Idle") ? "Idle" : "";
    }
    if (desired != state.clip)
    {
        state.turnBaseYaw = state.yaw;
        state.from = state.displayed;
        state.blendTime = 0;
        state.clip = desired;
        state.clipTime = 0;
    }
    const float suggested = library.MotionSpeed(rigId, desired) * library.Units();
    const double rate = suggested > 0 && action.empty()
                            ? (std::max)(.2, (std::min)(8.0, static_cast<double>(speed / suggested)))
                            : 1;
    state.clipTime += dt * rate;
    state.blendTime += dt;
    auto pose = rig->Evaluate(desired, state.clipTime, library.MotionLoops(rigId, desired));
    // Actor yaw controls heading. Suppress baked root yaw in turn clips to prevent double rotation.
    if (desired == "TurnLeft45" || desired == "TurnRight45")
    {
        for (size_t i = 0; i < rig->nodes.size(); ++i)
        {
            if (rig->nodes[i].name == "Root")
            {
                const auto angle = [](const Gltf::Vec4& q)
                {
                    return std::atan2(2 * (q[3] * q[1] + q[0] * q[2]), 1 - 2 * (q[1] * q[1] + q[2] * q[2]));
                };
                state.yaw =
                    state.turnBaseYaw + angle(pose.local[i].rotation) - angle(rig->nodes[i].bind.rotation);
                pose.local[i].rotation = rig->nodes[i].bind.rotation;
            }
        }
        pose = rig->Blend(pose, pose, 1); // rebuild globals after changing the local root
    }
    if (state.blendTime < .18 && !state.from.local.empty())
    {
        pose = rig->Blend(state.from, pose, static_cast<float>(state.blendTime / .18));
    }
    state.displayed = pose;
    state.last = time;
    state.position = position;
    const float offset = static_cast<float>(palettes.size());
    const auto joints = rig->Palette(pose);
    palettes.insert(palettes.end(), joints.begin(), joints.end());
    const float units = library.Units();
    const auto transform =
        Gltf::Placement(position[0], position[1], position[2], state.yaw, units, units, units);
    for (auto model : draw)
    {
        Queue(*model, transform, offset, {{0, 0, 0, 0}}, {{0, 0, 0, 0}}, monster ? &pose : nullptr);
    }
    return true;
}
catch (const std::exception& error)
{
    if (failedAnimations.insert(id).second)
    {
        std::cerr << "GLB animation " << id << ": " << error.what() << "; prototype fallback\n";
    }
    return false;
}

void GltfRenderer::Flush(float cameraX, float cameraY, float projectionX, float projectionY, bool linear,
                         float daylight, bool reveal, Gltf::Vec4 focus, bool revealPointer, Gltf::Vec4 ray,
                         std::uint64_t& calls, RenderMetrics& metrics)
{
    if (!Ready())
    {
        return;
    }
    // Our isometric projection maps outward faces toward (+X,+Y,+Z) to clockwise
    // screen triangles. gl_FrontFacing is also used when fixed-function culling is off.
    glFrontFace(GL_CW);
    glUseProgram(program);
    glUniform2f(projection, projectionX, projectionY);
    glUniform2f(camera, cameraX, cameraY);
    glUniform1i(linearOutput, linear ? 1 : 0);
    glUniform1f(daylightLocation, daylight);
    glUniform1i(revealEnabled, reveal ? 1 : 0);
    glUniform3f(revealFocus, focus[0] - cameraX, focus[1] - cameraY, focus[2]);
    glUniform1i(pointerReveal, revealPointer ? 1 : 0);
    glUniform3f(pointerRay, ray[0] - cameraX, ray[1] - cameraY, ray[2]);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_BUFFER, paletteTexture);
    glBindBuffer(GL_TEXTURE_BUFFER, paletteBuffer);
    glBufferData(GL_TEXTURE_BUFFER, palettes.size() * sizeof(Gltf::Matrix), palettes.data(), GL_STREAM_DRAW);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, paletteBuffer);
    metrics.uploadBytes += palettes.size() * sizeof(Gltf::Matrix);
    ++metrics.uploadCalls;
    for (auto& row : models)
    {
        for (size_t i = 0; i < row.second.meshes.size(); ++i)
        {
            auto& m = row.second.meshes[i];
            const auto& source = row.second.asset->primitives[i];
            metrics.cacheBytes +=
                source.vertices.size() * sizeof(Gltf::Vertex) + source.indices.size() * sizeof(std::uint32_t);
            if (m.queue.empty())
            {
                continue;
            }
            glBindVertexArray(m.vao);
            glBindBuffer(GL_ARRAY_BUFFER, m.instances);
            const bool changed =
                m.queue.size() != m.previous.size() ||
                std::memcmp(m.queue.data(), m.previous.data(), m.queue.size() * sizeof(Instance)) != 0;
            if (changed)
            {
                glBufferData(GL_ARRAY_BUFFER, m.queue.size() * sizeof(Instance), m.queue.data(),
                             m.animated ? GL_STREAM_DRAW : GL_STATIC_DRAW);
                metrics.uploadBytes += m.queue.size() * sizeof(Instance);
                ++metrics.uploadCalls;
                m.previous = m.queue;
            }
            const auto& mat = m.material;
            glUniform4fv(color, 1, mat.color.data());
            glUniform3fv(emission, 1, mat.emission.data());
            glUniform2f(surface, mat.metallic, mat.roughness);
            glUniform2f(alpha, static_cast<float>(mat.alphaMode), mat.cutoff);
            glUniform1i(unlit, mat.unlit ? 1 : 0);
            glUniform1i(doubleSided, mat.doubleSided ? 1 : 0);
            // The shader accounts for mirrored node transforms per instance.
            glDisable(GL_CULL_FACE);
            glDrawElementsInstanced(GL_TRIANGLES, m.count, GL_UNSIGNED_INT, nullptr,
                                    static_cast<GLsizei>(m.queue.size()));
            ++calls;
            if (m.animated)
            {
                ++metrics.dynamicDraws;
                metrics.dynamicInstances += m.queue.size();
            }
            else
            {
                ++metrics.staticDraws;
                metrics.staticInstances += m.queue.size();
            }
        }
    }
    glDisable(GL_CULL_FACE);
    glFrontFace(GL_CCW);
    glBindTexture(GL_TEXTURE_BUFFER, 0);
    glBindBuffer(GL_TEXTURE_BUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glUseProgram(0);
}
