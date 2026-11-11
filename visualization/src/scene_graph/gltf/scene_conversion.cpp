#include "balsa/visualization/scene_graph/gltf/scene_conversion.hpp"

#include "balsa/visualization/scene_graph/gltf/detail/LoadErrors.hpp"
#include "balsa/visualization/scene_graph/gltf/material_conversion.hpp"
#include "balsa/visualization/scene_graph/gltf/mesh_conversion.hpp"
#include <balsa/scene_graph/BasicShading.hpp>
#include <balsa/scene_graph/MeshRenderer.hpp>

#include <balsa/scene_graph/Camera.hpp>
#include <balsa/scene_graph/Light.hpp>
#include <balsa/scene_graph/MeshInstance.hpp>

#include <nlohmann/json.hpp>

#include <zipper/MatrixBase.hpp>

#include <array>
#include <cstdint>
#include <format>
#include <numbers>
#include <ranges>
#include <vector>

namespace balsa::visualization::gltf {

namespace {
    namespace sg = balsa::scene_graph;
    // A converted primitive and its material.
    struct Primitive {
        std::shared_ptr<sg::MeshGeometry> geometry;
        std::shared_ptr<sg::Material> material;
    };
    using Primitives = std::vector<Primitive>;

    // A primitive's MeshInstance and shading: triangles are drawn with
    // their material, or the default Phong surface without one (wireframe
    // and points off); lines and points keep the default layers.
    void show(sg::Object &object, const Primitive &primitive) {
        object.emplace_feature<sg::MeshInstance>(primitive.geometry);
        const auto dimension = primitive.geometry->dimension();
        auto layers = sg::make_default_mesh_render_layers(dimension);
        if (dimension >= 2) {
            for (auto &layer : layers) {
                if (layer.renderer && layer.renderer->id() == "balsa.phong_surface") {
                    if (primitive.material) {
                        layer.renderer =
                            std::make_unique<sg::GltfMetallicRoughnessRenderer>(
                                primitive.material);
                    }
                } else {
                    layer.enabled = false;
                }
            }
        }
        object.emplace_feature<sg::BasicShading>(std::move(layers)).fit_to_geometry();
    }

    auto is_identity(const std::array<double, 16> &matrix) -> bool {
        return std::ranges::equal(
            matrix,
            std::array<double, 16>{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
    }

    // The node's matrix if set (glTF forbids it alongside TRS), else TRS.
    void set_transform(sg::Object &object, const Node &node) {
        if (!is_identity(node.matrix)) {
            const ::zipper::MatrixBase matrix(
                ::zipper::mdspan<const double,
                                 ::zipper::extents<4, 4>,
                                 ::zipper::storage::col_major>(node.matrix.data()));
            object.set_from_transform(sg::AffineTransformf(matrix));
            return;
        }
        const auto &[tx, ty, tz] = node.translation;
        const auto &[qx, qy, qz, qw] = node.rotation;
        const auto &[sx, sy, sz] = node.scale;
        object.set_translation(sg::Vec3f{float(tx), float(ty), float(tz)});
        object.set_rotation(
            sg::Quaternionf(float(qw), float(qx), float(qy), float(qz)));
        object.set_scale_factors(sg::Vec3f{float(sx), float(sy), float(sz)});
    }

    constexpr std::string_view lights_extension = "KHR_lights_punctual";

    // The extension's object in `extensions`, or null.
    auto extension_json(const Extension &extensions) -> nlohmann::json {
        if (extensions.empty()) return nullptr;
        auto parsed = nlohmann::json::parse(extensions.text, nullptr, false);
        if (!parsed.is_object()) return nullptr;
        const auto it = parsed.find(lights_extension);
        return it == parsed.end() ? nlohmann::json(nullptr) : *it;
    }

    // A KHR_lights_punctual document light (features are not copyable).
    struct LightSpec {
        sg::Light::Shape shape;
        sg::Vec3f color{1.0f, 1.0f, 1.0f};
        float intensity = 1.0f;
    };

    auto to_lights(const glTF &manifest, detail::LoadErrors &errors) -> std::vector<LightSpec> {
        const auto json = extension_json(manifest.extensions);
        if (!json.is_object()) return {};
        std::vector<LightSpec> lights;
        try {
            for (const auto &[index, entry] : std::views::enumerate(json.at("lights"))) {
                LightSpec light;
                const auto type = entry.at("type").get<std::string>();
                const auto range = entry.value("range", 0.0f);
                if (type == "directional") {
                    light.shape = sg::Light::Directional{};
                } else if (type == "point") {
                    light.shape = sg::Light::Point{.range = range};
                } else if (type == "spot") {
                    const auto spot = entry.value("spot", nlohmann::json::object());
                    light.shape = sg::Light::Spot{
                        .range = range,
                        .inner_cone_angle = spot.value("innerConeAngle", 0.0f),
                        .outer_cone_angle =
                            spot.value("outerConeAngle", std::numbers::pi_v<float> / 4.0f)};
                } else {
                    errors.add(LoadError::Code::InvalidGltf,
                               std::format("{}: light {} has unknown type \"{}\"",
                                           lights_extension, index, type));
                }
                if (const auto color = entry.find("color"); color != entry.end()) {
                    const auto rgb = color->get<std::array<float, 3>>();
                    light.color = sg::Vec3f{rgb[0], rgb[1], rgb[2]};
                }
                light.intensity = entry.value("intensity", 1.0f);
                lights.push_back(light);
            }
        } catch (const std::exception &e) {
            errors.add(LoadError::Code::InvalidGltf,
                       std::format("invalid {}: {}", lights_extension, e.what()));
        }
        return lights;
    }

    // Builds node trees, converting each mesh once.
    class SceneBuilder {
      public:
        SceneBuilder(const Document &document,
                     std::vector<std::shared_ptr<sg::Material>> materials)
          : m_document(document),
            m_materials(std::move(materials)),
            m_meshes(document.manifest().meshes.size()),
            m_lights(to_lights(document.manifest(), m_errors)) {}

        void add_node(sg::Object &parent, std::size_t index) {
            const auto &node = m_document.manifest().nodes[index];
            auto &object = parent.add_child(
                node.name.value_or(std::format("node {}", index)));
            set_transform(object, node);
            if (node.camera) add_camera(object, static_cast<std::size_t>(*node.camera));

            if (node.mesh) {
                const auto &primitives =
                    mesh(static_cast<std::size_t>(*node.mesh));
                if (primitives.size() == 1) {
                    show(object, primitives.front());
                } else {
                    for (const auto &[k, primitive] : std::views::enumerate(primitives)) {
                        show(object.add_child(std::format("primitive {}", k)), primitive);
                    }
                }
            }
            add_light(object, node);
            for (const auto child : node.children) {
                add_node(object, static_cast<std::size_t>(child));
            }
        }

        auto errors() && -> detail::LoadErrors { return std::move(m_errors); }

      private:
        // The camera the node references (load() checked the index); it
        // looks along the node's -Z.
        void add_camera(sg::Object &object, std::size_t index) {
            const auto &gltf = m_document.manifest().cameras[index];
            auto &camera = object.emplace_feature<sg::Camera>();
            if (const auto &p = gltf.perspective) {
                // An infinite far plane (no zfar) is not representable.
                camera.set_perspective(static_cast<float>(p->yfov),
                                       static_cast<float>(p->aspectRatio.value_or(1.0)),
                                       static_cast<float>(p->znear),
                                       static_cast<float>(p->zfar.value_or(1000.0)));
            } else if (const auto &o = gltf.orthographic) {
                const auto x = static_cast<float>(o->xmag);
                const auto y = static_cast<float>(o->ymag);
                camera.set_orthographic(-x, x, -y, y, static_cast<float>(o->znear),
                                        static_cast<float>(o->zfar));
            }
        }

        // A light the node references (it shines along the node's -Z).
        void add_light(sg::Object &object, const Node &node) {
            const auto json = extension_json(node.extensions);
            if (!json.is_object()) return;
            const auto index = json.value("light", std::int64_t{-1});
            if (index < 0 || static_cast<std::size_t>(index) >= m_lights.size()) {
                m_errors.add(LoadError::Code::InvalidGltf,
                             std::format("{}: node \"{}\" references no light {}",
                                         lights_extension, object.name, index));
                return;
            }
            const auto &spec = m_lights[static_cast<std::size_t>(index)];
            auto &light = object.emplace_feature<sg::Light>(spec.shape);
            light.color = spec.color;
            light.intensity = spec.intensity;
        }

        auto mesh(std::size_t index) -> const Primitives & {
            auto &cached = m_meshes[index];
            if (!cached) {
                cached.emplace();
                if (auto primitives = to_mesh_geometries(m_document, index)) {
                    for (auto &primitive : *primitives) {
                        cached->push_back(
                            {std::make_shared<sg::MeshGeometry>(std::move(primitive.geometry)),
                             material(primitive.material)});
                    }
                } else {
                    m_errors.add(std::move(primitives.error()));
                }
            }
            return *cached;
        }

        // A missing material preserves the viewer's default surface renderer.
        auto material(std::optional<std::size_t> index) -> std::shared_ptr<sg::Material> {
            return index ? m_materials[*index] : nullptr;
        }

        const Document &m_document;
        std::vector<std::shared_ptr<sg::Material>> m_materials;
        std::vector<std::optional<Primitives>> m_meshes;
        detail::LoadErrors m_errors;
        // Declared after m_errors, which to_lights reports into.
        std::vector<LightSpec> m_lights;
    };

    auto root_nodes(const glTF &manifest) -> std::vector<std::size_t> {
        std::vector<bool> is_child(manifest.nodes.size(), false);
        for (const auto &node : manifest.nodes) {
            for (const auto child : node.children) {
                is_child[static_cast<std::size_t>(child)] = true;
            }
        }
        return std::views::iota(std::size_t{0}, manifest.nodes.size())
               | std::views::filter([&](std::size_t n) { return !is_child[n]; })
               | std::ranges::to<std::vector>();
    }
} // namespace

auto to_object(const Document &document, std::optional<std::size_t> scene)
    -> std::expected<std::unique_ptr<sg::Object>, LoadError> {
    const auto &manifest = document.manifest();
    if (!scene && manifest.scene) {
        scene = static_cast<std::size_t>(*manifest.scene);
    } else if (!scene && !manifest.scenes.empty()) {
        scene = 0;
    }
    if (scene && *scene >= manifest.scenes.size()) {
        return std::unexpected(LoadError{LoadError::Code::InvalidGltf,
                                         std::format("no scene {}", *scene)});
    }

    // load() checked that scene nodes are existing root nodes.
    auto root = std::make_unique<sg::Object>(
        scene ? manifest.scenes[*scene].name.value_or(
                    std::format("scene {}", *scene))
              : std::string("scene"));
    const auto nodes =
        scene ? manifest.scenes[*scene].nodes
                    | std::views::transform([](std::int64_t n) {
                          return static_cast<std::size_t>(n);
                      })
                    | std::ranges::to<std::vector>()
              : root_nodes(manifest);

    auto materials = to_materials(document);
    if (!materials) return std::unexpected(std::move(materials.error()));
    SceneBuilder builder(document, std::move(*materials));
    for (const auto node : nodes) { builder.add_node(*root, node); }
    if (auto errors = std::move(builder).errors(); !errors.empty()) {
        return std::unexpected(std::move(errors).combined());
    }
    return root;
}

} // namespace balsa::visualization::gltf
