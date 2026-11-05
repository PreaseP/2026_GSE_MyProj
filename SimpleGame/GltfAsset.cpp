#include "stdafx.h"
#include "GltfAsset.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>
#pragma warning(push, 0)
#define CGLTF_IMPLEMENTATION
#include "Dependencies/cgltf/cgltf.h"
#pragma warning(pop)

namespace Gltf
{
    namespace
    {
        void Require(bool ok, const char* error)
        {
            if (!ok)
            {
                throw std::runtime_error(error);
            }
        }

        Vec4 Normalized(Vec4 q)
        {
            float n = 0;
            for (float x : q)
            {
                n += x * x;
            }
            Require(n > 1e-12f && std::isfinite(n), "Invalid quaternion");
            for (float& x : q)
            {
                x /= std::sqrt(n);
            }
            return q;
        }

        Matrix Local(const TransformTRS& p)
        {
            const auto q = Normalized(p.rotation);
            const float x = q[0], y = q[1], z = q[2], w = q[3];
            Matrix m;
            m.v[0] = (1 - 2 * y * y - 2 * z * z) * p.scale[0];
            m.v[1] = (2 * x * y + 2 * z * w) * p.scale[0];
            m.v[2] = (2 * x * z - 2 * y * w) * p.scale[0];
            m.v[4] = (2 * x * y - 2 * z * w) * p.scale[1];
            m.v[5] = (1 - 2 * x * x - 2 * z * z) * p.scale[1];
            m.v[6] = (2 * y * z + 2 * x * w) * p.scale[1];
            m.v[8] = (2 * x * z + 2 * y * w) * p.scale[2];
            m.v[9] = (2 * y * z - 2 * x * w) * p.scale[2];
            m.v[10] = (1 - 2 * x * x - 2 * y * y) * p.scale[2];
            for (int i = 0; i < 3; ++i)
            {
                m.v[12 + i] = p.translation[i];
            }
            return m;
        }

        void Finite(const float* p, size_t n)
        {
            for (size_t i = 0; i < n; ++i)
            {
                Require(std::isfinite(p[i]), "Non-finite asset value");
            }
        }

        Vec4 Read(const cgltf_accessor* a, size_t i, int components)
        {
            Vec4 v{{0, 0, 0, 0}};
            Require(a && !a->is_sparse && i < a->count &&
                        static_cast<int>(cgltf_num_components(a->type)) == components,
                    "Invalid or unsupported sparse accessor");
            Require(cgltf_accessor_read_float(a, i, v.data(), components) != 0, "Cannot read accessor");
            Finite(v.data(), components);
            return v;
        }

        void CheckAttribute(const cgltf_accessor* a, size_t count, int components)
        {
            Require(a && a->count == count && !a->is_sparse &&
                        static_cast<int>(cgltf_num_components(a->type)) == components,
                    "Attribute count/type mismatch");
        }

        Vec4 Sample(const Channel& c, float time)
        {
            const bool cubic = c.interpolation == 2;
            const auto Value = [&](size_t i)
            {
                return c.values[cubic ? i * 3 + 1 : i];
            };
            if (time <= c.times.front())
            {
                return Value(0);
            }
            if (time >= c.times.back())
            {
                return Value(c.times.size() - 1);
            }
            const size_t hi =
                static_cast<size_t>(std::upper_bound(c.times.begin(), c.times.end(), time) - c.times.begin());
            const size_t lo = hi - 1;
            if (c.interpolation == 0)
            {
                return Value(lo);
            }
            const float dt = c.times[hi] - c.times[lo], t = (time - c.times[lo]) / dt;
            const auto a = Value(lo), b = Value(hi);
            if (!cubic && c.path == 1)
            {
                return Slerp(a, b, t);
            }
            Vec4 v;
            for (int k = 0; k < 4; ++k)
            {
                v[k] = cubic ? (2 * t * t * t - 3 * t * t + 1) * a[k] +
                                   (t * t * t - 2 * t * t + t) * dt * c.values[lo * 3 + 2][k] +
                                   (-2 * t * t * t + 3 * t * t) * b[k] +
                                   (t * t * t - t * t) * dt * c.values[hi * 3][k]
                             : a[k] + (b[k] - a[k]) * t;
            }
            return c.path == 1 ? Normalized(v) : v;
        }
    } // namespace

    Matrix Multiply(const Matrix& a, const Matrix& b)
    {
        Matrix out;
        for (int c = 0; c < 4; ++c)
        {
            for (int r = 0; r < 4; ++r)
            {
                out.v[c * 4 + r] = 0;
                for (int k = 0; k < 4; ++k)
                {
                    out.v[c * 4 + r] += a.v[k * 4 + r] * b.v[c * 4 + k];
                }
            }
        }
        return out;
    }

    Vec4 Transform(const Matrix& m, Vec4 p)
    {
        Vec4 v{{0, 0, 0, 0}};
        for (int r = 0; r < 4; ++r)
        {
            for (int k = 0; k < 4; ++k)
            {
                v[r] += m.v[k * 4 + r] * p[k];
            }
        }
        return v;
    }

    Matrix Placement(float x, float y, float z, float yaw, float sx, float sy, float sz)
    {
        // +Y-up/+Z-front -> +Z-up/-Y-front, followed by actor yaw and scale in engine axes.
        Matrix axis;
        axis.v[5] = 0;
        axis.v[6] = 1;
        axis.v[9] = -1;
        axis.v[10] = 0;
        TransformTRS p;
        p.translation = {{x, y, z, 0}};
        p.scale = {{sx, sy, sz, 0}};
        p.rotation = {{0, 0, std::sin(yaw * .5f), std::cos(yaw * .5f)}};
        return Multiply(Local(p), axis);
    }

    Vec4 Slerp(Vec4 a, Vec4 b, float t)
    {
        a = Normalized(a);
        b = Normalized(b);
        float dot = 0;
        for (int i = 0; i < 4; ++i)
        {
            dot += a[i] * b[i];
        }
        if (dot < 0)
        {
            for (float& x : b)
            {
                x = -x;
            }
            dot = -dot;
        }
        dot = (std::min)(1.0f, dot);
        float u = 1 - t, v = t;
        if (dot < .9995f)
        {
            const float angle = std::acos(dot), s = std::sin(angle);
            u = std::sin((1 - t) * angle) / s;
            v = std::sin(t * angle) / s;
        }
        Vec4 out;
        for (int i = 0; i < 4; ++i)
        {
            out[i] = a[i] * u + b[i] * v;
        }
        return Normalized(out);
    }

    std::shared_ptr<Asset> Asset::Load(const std::wstring& path, std::string& error)
    {
        try
        {
            std::ifstream file(path.c_str(), std::ios::binary | std::ios::ate);
            Require(static_cast<bool>(file), "Cannot open GLB");
            const auto length = file.tellg();
            Require(length >= 20 && length <= 64 * 1024 * 1024, "Invalid GLB length (limit 64 MiB)");
            std::vector<char> bytes(static_cast<size_t>(length));
            file.seekg(0);
            file.read(bytes.data(), static_cast<std::streamsize>(length));
            Require(static_cast<bool>(file), "Truncated GLB");
            std::uint32_t header[3];
            std::memcpy(header, bytes.data(), 12);
            Require(header[0] == 0x46546c67 && header[1] == 2 && header[2] == bytes.size(),
                    "Invalid GLB header");
            cgltf_options options{};
            cgltf_data* raw = nullptr;
            Require(cgltf_parse(&options, bytes.data(), bytes.size(), &raw) == cgltf_result_success,
                    "GLB parse failed");
            std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
            Require(data->nodes_count <= 8192 && data->meshes_count <= 4096 && data->animations_count <= 256,
                    "GLB object budget exceeded");
            for (size_t i = 0; i < data->extensions_required_count; ++i)
            {
                Require(std::strcmp(data->extensions_required[i], "KHR_materials_unlit") == 0 ||
                            std::strcmp(data->extensions_required[i], "KHR_materials_emissive_strength") == 0,
                        "Unsupported required extension");
            }
            for (size_t i = 0; i < data->buffers_count; ++i)
            {
                Require(!data->buffers[i].uri,
                        "External buffers are not supported; export self-contained GLB");
            }
            Require(cgltf_load_buffers(&options, data.get(), nullptr) == cgltf_result_success,
                    "GLB buffer load failed");
            // Validate ranges before aggregate validation or any accessor read.
            for (size_t i = 0; i < data->buffer_views_count; ++i)
            {
                const auto& view = data->buffer_views[i];
                Require(view.buffer && view.buffer->data && view.offset <= view.buffer->size &&
                            view.size <= view.buffer->size - view.offset && !view.has_meshopt_compression,
                        "Invalid/compressed buffer view");
            }
            for (size_t i = 0; i < data->accessors_count; ++i)
            {
                const auto& a = data->accessors[i];
                const auto view = a.buffer_view;
                const size_t element = cgltf_calc_size(a.type, a.component_type);
                Require(view && !a.is_sparse && a.count > 0 && a.count <= 3000000 && element > 0 &&
                            a.stride >= element && a.offset <= view->size && element <= view->size - a.offset,
                        "Invalid/unsupported accessor layout");
                Require(a.count - 1 <= (view->size - a.offset - element) / a.stride,
                        "Accessor outside buffer view");
            }
            Require(cgltf_validate(data.get()) == cgltf_result_success, "GLB validation failed");
            auto asset = std::make_shared<Asset>();
            asset->nodes.resize(data->nodes_count);
            for (size_t i = 0; i < data->nodes_count; ++i)
            {
                const auto& n = data->nodes[i];
                auto& out = asset->nodes[i];
                out.name = n.name ? n.name : "";
                out.parent = n.parent ? static_cast<int>(n.parent - data->nodes) : -1;
                out.matrixAuthored = n.has_matrix != 0;
                std::copy(n.translation, n.translation + 3, out.bind.translation.begin());
                std::copy(n.rotation, n.rotation + 4, out.bind.rotation.begin());
                std::copy(n.scale, n.scale + 3, out.bind.scale.begin());
                out.bind.rotation = Normalized(out.bind.rotation);
                cgltf_node_transform_local(&n, out.matrix.v);
                Finite(out.matrix.v, 16);
                for (float s : {out.bind.scale[0], out.bind.scale[1], out.bind.scale[2]})
                {
                    Require(std::abs(s) > 1e-7f, "Singular node scale");
                }
            }
            std::vector<int> status(asset->nodes.size(), 0);
            for (size_t i = 0; i < asset->nodes.size(); ++i)
            {
                std::vector<int> chain;
                int at = static_cast<int>(i);
                while (at >= 0 && status[at] != 2)
                {
                    Require(status[at] == 0 && chain.size() < 256, "Cyclic/deep node hierarchy");
                    status[at] = 1;
                    chain.push_back(at);
                    at = asset->nodes[at].parent;
                }
                for (auto it = chain.rbegin(); it != chain.rend(); ++it)
                {
                    status[*it] = 2;
                    asset->order.push_back(*it);
                }
            }
            asset->bindGlobal = asset->Evaluate("", 0).global;
            for (size_t i = 0; i < data->skins_count; ++i)
            {
                const auto& src = data->skins[i];
                Skin skin;
                Require(src.joints_count > 0 && src.joints_count <= 256, "Unsupported skin joint count");
                if (src.inverse_bind_matrices)
                {
                    Require(src.inverse_bind_matrices->count == src.joints_count &&
                                src.inverse_bind_matrices->type == cgltf_type_mat4 &&
                                !src.inverse_bind_matrices->is_sparse,
                            "Invalid inverse bind accessor");
                }
                for (size_t j = 0; j < src.joints_count; ++j)
                {
                    skin.joints.push_back(static_cast<int>(src.joints[j] - data->nodes));
                    Matrix inv;
                    if (src.inverse_bind_matrices)
                    {
                        Require(cgltf_accessor_read_float(src.inverse_bind_matrices, j, inv.v, 16) != 0,
                                "Invalid inverse bind matrix");
                    }
                    Finite(inv.v, 16);
                    skin.inverseBind.push_back(inv);
                }
                asset->skins.push_back(std::move(skin));
            }
            std::set<const cgltf_node*> active;
            std::vector<const cgltf_node*> pending;
            const auto scene = data->scene ? data->scene : (data->scenes_count ? &data->scenes[0] : nullptr);
            if (scene)
            {
                for (size_t i = 0; i < scene->nodes_count; ++i)
                {
                    pending.push_back(scene->nodes[i]);
                }
            }
            else
            {
                for (size_t i = 0; i < data->nodes_count; ++i)
                {
                    if (!data->nodes[i].parent)
                    {
                        pending.push_back(&data->nodes[i]);
                    }
                }
            }
            while (!pending.empty())
            {
                const auto n = pending.back();
                pending.pop_back();
                if (!active.insert(n).second)
                {
                    continue;
                }
                for (size_t i = 0; i < n->children_count; ++i)
                {
                    pending.push_back(n->children[i]);
                }
            }
            size_t vertexBudget = 0, indexBudget = 0;
            bool bounded = false;
            for (size_t ni = 0; ni < data->nodes_count; ++ni)
            {
                const auto& node = data->nodes[ni];
                if (!node.mesh || !active.count(&node))
                {
                    continue;
                }
                for (size_t pi = 0; pi < node.mesh->primitives_count; ++pi)
                {
                    const auto& src = node.mesh->primitives[pi];
                    Primitive p;
                    Require(src.type == cgltf_primitive_type_triangles && src.targets_count == 0 &&
                                !src.has_draco_mesh_compression,
                            "Only uncompressed triangle meshes without morph targets are supported");
                    p.node = static_cast<int>(ni);
                    p.skin = node.skin ? static_cast<int>(node.skin - data->skins) : -1;
                    const auto attr = [&](cgltf_attribute_type type)
                    {
                        return cgltf_find_accessor(&src, type, 0);
                    };
                    const auto pos = attr(cgltf_attribute_type_position),
                               normal = attr(cgltf_attribute_type_normal),
                               joints = attr(cgltf_attribute_type_joints),
                               weights = attr(cgltf_attribute_type_weights),
                               uv = attr(cgltf_attribute_type_texcoord),
                               color = attr(cgltf_attribute_type_color);
                    Require(pos && pos->count > 0, "Mesh has no positions");
                    CheckAttribute(pos, pos->count, 3);
                    vertexBudget += pos->count;
                    Require(vertexBudget <= 1000000, "Vertex budget exceeded");
                    if (normal)
                    {
                        CheckAttribute(normal, pos->count, 3);
                    }
                    if (uv)
                    {
                        CheckAttribute(uv, pos->count, 2);
                    }
                    if (color)
                    {
                        CheckAttribute(color, pos->count, color->type == cgltf_type_vec3 ? 3 : 4);
                    }
                    if (p.skin >= 0)
                    {
                        CheckAttribute(joints, pos->count, 4);
                        CheckAttribute(weights, pos->count, 4);
                        Require(!joints->normalized && (joints->component_type == cgltf_component_type_r_8u ||
                                                        joints->component_type == cgltf_component_type_r_16u),
                                "Invalid joint component type");
                    }
                    for (size_t ai = 0; ai < src.attributes_count; ++ai)
                    {
                        Require(src.attributes[ai].index == 0,
                                "Additional UV/color/skin sets are not supported");
                    }
                    for (size_t vi = 0; vi < pos->count; ++vi)
                    {
                        Vertex v{};
                        const auto position = Read(pos, vi, 3);
                        std::copy(position.begin(), position.begin() + 3, v.position);
                        v.normal[1] = 1;
                        v.color[0] = v.color[1] = v.color[2] = v.color[3] = 1;
                        if (normal)
                        {
                            const auto a = Read(normal, vi, 3);
                            std::copy(a.begin(), a.begin() + 3, v.normal);
                        }
                        if (uv)
                        {
                            const auto a = Read(uv, vi, 2);
                            std::copy(a.begin(), a.begin() + 2, v.uv);
                        }
                        if (color)
                        {
                            const int n = color->type == cgltf_type_vec3 ? 3 : 4;
                            const auto a = Read(color, vi, n);
                            std::copy(a.begin(), a.begin() + n, v.color);
                        }
                        if (p.skin >= 0)
                        {
                            const auto j = Read(joints, vi, 4), w = Read(weights, vi, 4);
                            float total = 0;
                            for (int k = 0; k < 4; ++k)
                            {
                                Require(j[k] >= 0 && j[k] < asset->skins[p.skin].joints.size() && w[k] >= 0,
                                        "Invalid skin influence");
                                v.joints[k] = j[k];
                                v.weights[k] = w[k];
                                total += w[k];
                            }
                            Require(total > 1e-7f && std::abs(total - 1) < .02f,
                                    "Skin weights are not normalized");
                            for (float& wgt : v.weights)
                            {
                                wgt /= total;
                            }
                        }
                        auto b = Transform(asset->bindGlobal[ni],
                                           {{v.position[0], v.position[1], v.position[2], 1}});
                        if (!bounded)
                        {
                            asset->minimum = asset->maximum = b;
                            bounded = true;
                        }
                        for (int k = 0; k < 3; ++k)
                        {
                            asset->minimum[k] = (std::min)(asset->minimum[k], b[k]);
                            asset->maximum[k] = (std::max)(asset->maximum[k], b[k]);
                        }
                        p.vertices.push_back(v);
                    }
                    const size_t count = src.indices ? src.indices->count : p.vertices.size();
                    indexBudget += count;
                    Require(count % 3 == 0 && indexBudget <= 3000000, "Invalid triangle index count");
                    if (src.indices)
                    {
                        Require(!src.indices->is_sparse && src.indices->type == cgltf_type_scalar &&
                                    (src.indices->component_type == cgltf_component_type_r_8u ||
                                     src.indices->component_type == cgltf_component_type_r_16u ||
                                     src.indices->component_type == cgltf_component_type_r_32u),
                                "Invalid index accessor");
                    }
                    for (size_t ii = 0; ii < count; ++ii)
                    {
                        const auto index = src.indices ? cgltf_accessor_read_index(src.indices, ii) : ii;
                        Require(index < p.vertices.size(), "Index outside vertices");
                        p.indices.push_back(static_cast<std::uint32_t>(index));
                    }
                    if (!normal)
                    {
                        for (size_t ii = 0; ii < count; ii += 3)
                        {
                            auto& a = p.vertices[p.indices[ii]];
                            auto& b = p.vertices[p.indices[ii + 1]];
                            auto& c = p.vertices[p.indices[ii + 2]];
                            const float u[3] = {b.position[0] - a.position[0], b.position[1] - a.position[1],
                                                b.position[2] - a.position[2]},
                                        v[3] = {c.position[0] - a.position[0], c.position[1] - a.position[1],
                                                c.position[2] - a.position[2]},
                                        n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2],
                                                u[0] * v[1] - u[1] * v[0]};
                            std::copy(n, n + 3, a.normal);
                            std::copy(n, n + 3, b.normal);
                            std::copy(n, n + 3, c.normal);
                        }
                    }
                    if (src.material)
                    {
                        const auto& m = *src.material;
                        const auto& mr = m.pbr_metallic_roughness;
                        Require(!mr.base_color_texture.texture && !mr.metallic_roughness_texture.texture &&
                                    !m.normal_texture.texture && !m.occlusion_texture.texture &&
                                    !m.emissive_texture.texture,
                                "Textured material requires a texture loader; using prototype fallback");
                        Require(!m.has_pbr_specular_glossiness,
                                "Specular-glossiness materials are not supported");
                        std::copy(mr.base_color_factor, mr.base_color_factor + 4, p.material.color.begin());
                        std::copy(m.emissive_factor, m.emissive_factor + 3, p.material.emission.begin());
                        const float strength =
                            m.has_emissive_strength ? m.emissive_strength.emissive_strength : 1;
                        for (int k = 0; k < 3; ++k)
                        {
                            p.material.emission[k] *= strength;
                        }
                        p.material.metallic = mr.metallic_factor;
                        p.material.roughness = mr.roughness_factor;
                        p.material.alphaMode = static_cast<int>(m.alpha_mode);
                        p.material.cutoff = m.alpha_cutoff;
                        p.material.doubleSided = m.double_sided != 0;
                        p.material.unlit = m.unlit != 0;
                        Finite(p.material.color.data(), 4);
                        Finite(p.material.emission.data(), 3);
                        Require(std::isfinite(p.material.metallic) && std::isfinite(p.material.roughness) &&
                                    std::isfinite(p.material.cutoff) && p.material.metallic >= 0 &&
                                    p.material.metallic <= 1 && p.material.roughness >= 0 &&
                                    p.material.roughness <= 1,
                                "Invalid surface material");
                    }
                    asset->primitives.push_back(std::move(p));
                }
            }
            Require(!asset->primitives.empty(), "No visible triangle meshes");
            for (size_t ai = 0; ai < data->animations_count; ++ai)
            {
                const auto& src = data->animations[ai];
                Clip clip;
                clip.name = src.name ? src.name : "";
                Require(!clip.name.empty() && !asset->FindClip(clip.name), "Missing/duplicate clip name");
                Require(src.channels_count <= 8192, "Animation channel budget exceeded");
                std::set<std::pair<int, int>> targeted;
                for (size_t ci = 0; ci < src.channels_count; ++ci)
                {
                    const auto& channel = src.channels[ci];
                    const auto& sampler = *channel.sampler;
                    Require(sampler.interpolation == cgltf_interpolation_type_step ||
                                sampler.interpolation == cgltf_interpolation_type_linear ||
                                sampler.interpolation == cgltf_interpolation_type_cubic_spline,
                            "Unsupported animation interpolation");
                    Channel c;
                    Require(channel.target_node != nullptr, "Animation target missing");
                    c.node = static_cast<int>(channel.target_node - data->nodes);
                    Require(!asset->nodes[c.node].matrixAuthored, "Animated node uses matrix instead of TRS");
                    if (channel.target_path == cgltf_animation_path_type_translation)
                    {
                        c.path = 0;
                    }
                    else if (channel.target_path == cgltf_animation_path_type_rotation)
                    {
                        c.path = 1;
                    }
                    else if (channel.target_path == cgltf_animation_path_type_scale)
                    {
                        c.path = 2;
                    }
                    else
                    {
                        throw std::runtime_error("Morph animation is not supported");
                    }
                    Require(targeted.insert({c.node, c.path}).second, "Duplicate animation channel");
                    c.interpolation = sampler.interpolation == cgltf_interpolation_type_step     ? 0
                                      : sampler.interpolation == cgltf_interpolation_type_linear ? 1
                                                                                                 : 2;
                    Require(sampler.input && sampler.output && sampler.input->count > 0 &&
                                sampler.input->count <= 100000,
                            "Invalid animation samples");
                    for (size_t t = 0; t < sampler.input->count; ++t)
                    {
                        const float time = Read(sampler.input, t, 1)[0];
                        Require(time >= 0 && (c.times.empty() || time > c.times.back()),
                                "Unordered animation times");
                        c.times.push_back(time);
                    }
                    const size_t count = c.times.size() * (c.interpolation == 2 ? 3 : 1);
                    Require(sampler.output->count == count, "Animation output count mismatch");
                    for (size_t t = 0; t < count; ++t)
                    {
                        auto value = Read(sampler.output, t, c.path == 1 ? 4 : 3);
                        if (c.path == 1 && (c.interpolation != 2 || t % 3 == 1))
                        {
                            value = Normalized(value);
                        }
                        c.values.push_back(value);
                    }
                    clip.duration = (std::max)(clip.duration, c.times.back());
                    clip.channels.push_back(std::move(c));
                }
                asset->clips.push_back(std::move(clip));
            }
            return asset;
        }
        catch (const std::exception& e)
        {
            error = e.what();
            return {};
        }
    }

    std::shared_ptr<Asset> Asset::BuildingBand(float bottom, float top, bool facadeOnly,
                                               std::string& error) const
    {
        error.clear();
        try
        {
            Require(skins.empty() && clips.empty() && std::isfinite(bottom) && std::isfinite(top) &&
                        top > bottom && bindGlobal.size() == nodes.size(),
                    "Invalid static building band");
            auto result = std::make_shared<Asset>();
            result->nodes.emplace_back();
            result->nodes[0].name = "BuildingBand";
            result->order.push_back(0);
            result->bindGlobal.emplace_back();
            bool bounded = false;
            const auto sameMaterial = [](const Material& a, const Material& b)
            {
                return a.color == b.color && a.emission == b.emission && a.metallic == b.metallic &&
                       a.roughness == b.roughness && a.cutoff == b.cutoff && a.alphaMode == b.alphaMode &&
                       a.doubleSided == b.doubleSided && a.unlit == b.unlit;
            };
            const auto interpolate = [](const Vertex& a, const Vertex& b, float t)
            {
                Vertex v = a;
                for (int k = 0; k < 3; ++k)
                {
                    v.position[k] += (b.position[k] - a.position[k]) * t;
                    v.normal[k] += (b.normal[k] - a.normal[k]) * t;
                }
                for (int k = 0; k < 2; ++k)
                {
                    v.uv[k] += (b.uv[k] - a.uv[k]) * t;
                }
                for (int k = 0; k < 4; ++k)
                {
                    v.color[k] += (b.color[k] - a.color[k]) * t;
                }
                return v;
            };
            const auto clip = [&](const std::array<Vertex, 8>& input, size_t count, float plane, bool above,
                                  std::array<Vertex, 8>& output)
            {
                size_t written = 0;
                for (size_t i = 0; i < count; ++i)
                {
                    const auto& a = input[i];
                    const auto& b = input[(i + 1) % count];
                    const bool insideA = above ? a.position[1] >= plane : a.position[1] <= plane;
                    const bool insideB = above ? b.position[1] >= plane : b.position[1] <= plane;
                    if (insideA)
                    {
                        Require(written < output.size(), "Building clip overflow");
                        output[written++] = a;
                    }
                    if (insideA != insideB)
                    {
                        Require(written < output.size(), "Building clip overflow");
                        output[written++] =
                            interpolate(a, b, (plane - a.position[1]) / (b.position[1] - a.position[1]));
                        output[written - 1].position[1] = plane;
                    }
                }
                return written;
            };
            for (const auto& primitive : primitives)
            {
                Require(primitive.skin < 0 && primitive.node >= 0 &&
                            static_cast<size_t>(primitive.node) < nodes.size(),
                        "Invalid building node");
                const auto& name = nodes[primitive.node].name;
                if (facadeOnly && name.find("__Shell") == std::string::npos &&
                    name.find("__Window_") == std::string::npos)
                {
                    continue; // Doors, foundation, canopies, signs and roof equipment are never repeated.
                }
                const auto& matrix = bindGlobal[primitive.node];
                const float* m = matrix.v;
                const float cofactors[9] = {
                    m[5] * m[10] - m[6] * m[9], m[6] * m[8] - m[4] * m[10], m[4] * m[9] - m[5] * m[8],
                    m[9] * m[2] - m[10] * m[1], m[10] * m[0] - m[8] * m[2], m[8] * m[1] - m[9] * m[0],
                    m[1] * m[6] - m[2] * m[5],  m[2] * m[4] - m[0] * m[6],  m[0] * m[5] - m[1] * m[4]};
                const float determinant = m[0] * cofactors[0] + m[1] * cofactors[1] + m[2] * cofactors[2];
                Require(std::isfinite(determinant) && std::abs(determinant) > 1e-9f,
                        "Singular building transform");
                for (size_t index = 0; index + 2 < primitive.indices.size(); index += 3)
                {
                    std::array<Vertex, 8> polygon{}, temporary{};
                    for (int corner = 0; corner < 3; ++corner)
                    {
                        const auto source =
                            primitive.indices[index + (determinant < 0 ? 2 - corner : corner)];
                        Require(source < primitive.vertices.size(), "Invalid building index");
                        auto& v = polygon[corner];
                        v = primitive.vertices[source];
                        const auto point =
                            Transform(matrix, {{v.position[0], v.position[1], v.position[2], 1}});
                        Finite(point.data(), 3);
                        for (int k = 0; k < 3; ++k)
                        {
                            v.position[k] = point[k];
                            v.normal[k] = (cofactors[k] * primitive.vertices[source].normal[0] +
                                           cofactors[3 + k] * primitive.vertices[source].normal[1] +
                                           cofactors[6 + k] * primitive.vertices[source].normal[2]) /
                                          determinant;
                        }
                    }
                    if (std::abs(polygon[0].position[1] - top) < 1e-5f &&
                        std::abs(polygon[1].position[1] - top) < 1e-5f &&
                        std::abs(polygon[2].position[1] - top) < 1e-5f)
                    {
                        continue; // The cap belongs to the roof, not both touching modules.
                    }
                    const size_t first = clip(polygon, 3, bottom, true, temporary);
                    const size_t count = clip(temporary, first, top, false, polygon);
                    if (count < 3)
                    {
                        continue;
                    }
                    auto group = std::find_if(result->primitives.begin(), result->primitives.end(),
                                              [&](const Primitive& p)
                                              {
                                                  return sameMaterial(p.material, primitive.material);
                                              });
                    if (group == result->primitives.end())
                    {
                        Primitive p;
                        p.node = 0;
                        p.material = primitive.material;
                        result->primitives.push_back(std::move(p));
                        group = result->primitives.end() - 1;
                    }
                    for (size_t i = 1; i + 1 < count; ++i)
                    {
                        const auto& a = polygon[0];
                        const auto& b = polygon[i];
                        const auto& c = polygon[i + 1];
                        const float ux = b.position[0] - a.position[0], uy = b.position[1] - a.position[1],
                                    uz = b.position[2] - a.position[2];
                        const float vx = c.position[0] - a.position[0], vy = c.position[1] - a.position[1],
                                    vz = c.position[2] - a.position[2];
                        const float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
                        if (nx * nx + ny * ny + nz * nz < 1e-16f)
                        {
                            continue;
                        }
                        for (const auto corner : {size_t(0), i, i + 1})
                        {
                            auto v = polygon[corner];
                            v.position[1] -= bottom;
                            const float length =
                                std::sqrt(v.normal[0] * v.normal[0] + v.normal[1] * v.normal[1] +
                                          v.normal[2] * v.normal[2]);
                            Require(length > 1e-9f && std::isfinite(length), "Invalid building normal");
                            for (int k = 0; k < 3; ++k)
                            {
                                v.normal[k] /= length;
                                if (!bounded)
                                {
                                    result->minimum[k] = result->maximum[k] = v.position[k];
                                }
                                result->minimum[k] = (std::min)(result->minimum[k], v.position[k]);
                                result->maximum[k] = (std::max)(result->maximum[k], v.position[k]);
                            }
                            bounded = true;
                            Require(group->vertices.size() < 3000000, "Building band too large");
                            group->indices.push_back(static_cast<std::uint32_t>(group->vertices.size()));
                            group->vertices.push_back(v);
                        }
                    }
                }
            }
            result->primitives.erase(std::remove_if(result->primitives.begin(), result->primitives.end(),
                                                    [](const Primitive& p)
                                                    {
                                                        return p.indices.empty();
                                                    }),
                                     result->primitives.end());
            Require(bounded && !result->primitives.empty(), "Empty building band");
            return result;
        }
        catch (const std::exception& e)
        {
            error = e.what();
            return {};
        }
    }

    const Clip* Asset::FindClip(const std::string& name) const
    {
        for (const auto& c : clips)
        {
            if (c.name == name)
            {
                return &c;
            }
        }
        return nullptr;
    }

    void Asset::Globals(Pose& pose) const
    {
        pose.global.resize(nodes.size());
        for (int i : order)
        {
            const auto local = nodes[i].matrixAuthored ? nodes[i].matrix : Local(pose.local[i]);
            pose.global[i] = nodes[i].parent < 0 ? local : Multiply(pose.global[nodes[i].parent], local);
        }
    }

    Pose Asset::Evaluate(const std::string& name, double seconds, bool loop) const
    {
        Pose p;
        for (const auto& n : nodes)
        {
            p.local.push_back(n.bind);
        }
        const auto clip = FindClip(name);
        if (clip && clip->duration > 0)
        {
            const float time = static_cast<float>(
                loop ? std::fmod((std::max)(0.0, seconds), clip->duration)
                     : (std::min)((std::max)(0.0, seconds), static_cast<double>(clip->duration)));
            for (const auto& c : clip->channels)
            {
                const auto v = Sample(c, time);
                auto& n = p.local[c.node];
                if (c.path == 0)
                {
                    n.translation = v;
                }
                else if (c.path == 1)
                {
                    n.rotation = Normalized(v);
                }
                else
                {
                    n.scale = v;
                }
            }
        }
        Globals(p);
        return p;
    }

    Pose Asset::Blend(const Pose& from, const Pose& to, float amount) const
    {
        Pose p = to;
        amount = (std::max)(0.0f, (std::min)(1.0f, amount));
        if (from.local.size() != nodes.size() || to.local.size() != nodes.size())
        {
            return p;
        }
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            for (int k = 0; k < 3; ++k)
            {
                p.local[i].translation[k] =
                    from.local[i].translation[k] +
                    (to.local[i].translation[k] - from.local[i].translation[k]) * amount;
                p.local[i].scale[k] =
                    from.local[i].scale[k] + (to.local[i].scale[k] - from.local[i].scale[k]) * amount;
            }
            p.local[i].rotation = Slerp(from.local[i].rotation, to.local[i].rotation, amount);
        }
        Globals(p);
        return p;
    }

    std::vector<Matrix> Asset::Palette(const Pose& p, size_t skin) const
    {
        std::vector<Matrix> out;
        if (skin >= skins.size())
        {
            return out;
        }
        for (size_t i = 0; i < skins[skin].joints.size(); ++i)
        {
            out.push_back(Multiply(p.global[skins[skin].joints[i]], skins[skin].inverseBind[i]));
        }
        return out;
    }

    bool Asset::BindTo(const Asset& rig, std::string& error)
    {
        if (skins.size() != 1 || rig.skins.size() != 1)
        {
            error = "NPC parts require a single common skin";
            return false;
        }
        const auto& source = skins[0];
        const auto& target = rig.skins[0];
        std::vector<int> map;
        std::map<std::string, int> names;
        for (size_t j = 0; j < target.joints.size(); ++j)
        {
            const auto& name = rig.nodes[target.joints[j]].name;
            if (name.empty() || !names.emplace(name, static_cast<int>(j)).second)
            {
                error = "Ambiguous common joint names";
                return false;
            }
        }
        for (size_t j = 0; j < source.joints.size(); ++j)
        {
            const auto& node = nodes[source.joints[j]];
            const auto found = names.find(node.name);
            if (found == names.end())
            {
                error = "Missing common joint: " + node.name;
                return false;
            }
            const int t = target.joints[found->second];
            const auto parent = node.parent < 0 ? std::string() : nodes[node.parent].name;
            const auto targetParent =
                rig.nodes[t].parent < 0 ? std::string() : rig.nodes[rig.nodes[t].parent].name;
            if (parent != targetParent)
            {
                error = "Common joint hierarchy mismatch: " + node.name;
                return false;
            }
            for (int k = 0; k < 16; ++k)
            {
                if (std::abs(bindGlobal[source.joints[j]].v[k] - rig.bindGlobal[t].v[k]) > .001f ||
                    std::abs(source.inverseBind[j].v[k] - target.inverseBind[found->second].v[k]) > .001f)
                {
                    error = "Common bind pose mismatch: " + node.name;
                    return false;
                }
            }
            map.push_back(found->second);
        }
        for (auto& p : primitives)
        {
            if (p.skin != 0)
            {
                error = "NPC part has an unskinned primitive";
                return false;
            }
            for (auto& v : p.vertices)
            {
                for (int k = 0; k < 4; ++k)
                {
                    v.joints[k] = static_cast<float>(map[static_cast<size_t>(v.joints[k])]);
                }
            }
        }
        return true;
    }
} // namespace Gltf
