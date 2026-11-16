#include "balsa/scene_graph/lighting.hpp"

#include <ranges>
#include <variant>

#include "balsa/scene_graph/Camera.hpp"
#include "balsa/scene_graph/Object.hpp"

namespace balsa::scene_graph {

auto lights(Object &root) -> std::generator<Light &> {
    if (auto *light = root.find_feature<Light>()) co_yield *light;
    for (auto &child : root.children()) co_yield std::ranges::elements_of(lights(*child));
}

auto lights(const Object &root) -> std::generator<const Light &> {
    if (const auto *light = root.find_feature<Light>()) co_yield *light;
    for (const auto &child : root.children()) {
        co_yield std::ranges::elements_of(lights(std::as_const(*child)));
    }
}

auto environment(Object &root) -> Environment & {
    if (auto *env = root.find_feature<Environment>()) return *env;
    return root.emplace_feature<Environment>();
}

auto resolve_lighting(const Object &root, const Camera &camera) -> ResolvedLighting {
    ResolvedLighting lighting{.lights = {}, .exposure_scale = camera.exposure_scale()};
    if (const auto *env = root.find_feature<Environment>()) lighting.ambient = env->ambient();
    for (const auto &light : lights(root)) {
        if (!light.enabled || !light.object().visible_in_hierarchy()) continue;
        const auto &world = light.object().world_transform();
        const Vec3f forward = world.linear() * Vec3f{0.0f, 0.0f, -1.0f};
        const auto norm = forward.norm();
        lighting.lights.push_back(
            {.light = &light,
             .position = world.translation(),
             .direction = norm > 0.0f ? (forward / norm).eval() : Vec3f{0.0f, 0.0f, -1.0f}});
    }
    return lighting;
}

auto place_light(Object &obj, Light::Shape shape, const AffineTransformf &world_pose)
    -> std::expected<std::reference_wrapper<Light>, TransformError> {
    auto placement = obj.set_world_transform(world_pose);
    if (!placement) return std::unexpected(std::move(placement.error()));
    auto &light = obj.emplace_feature<Light>(shape);
    if (!std::holds_alternative<Light::Directional>(light.shape)) {
        // Candela: comparable to a directional light of 1 a few units away.
        light.intensity = 10.0f;
    }
    return std::ref(light);
}

} // namespace balsa::scene_graph
