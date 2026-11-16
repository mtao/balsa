#pragma once
// Lighting over a scene graph, independent of any renderer: finding
// lights, resolving them into world space, and adding them.  Renderers
// pack ResolvedLighting into their own formats (and apply their own
// limits).

#include <generator>
#include <expected>
#include <functional>
#include <vector>

#include "balsa/scene_graph/Environment.hpp"
#include "balsa/scene_graph/Light.hpp"
#include "balsa/scene_graph/types.hpp"

namespace balsa::scene_graph {

class Camera;
class Object;

// A light and where its Object puts it.  Valid while the scene is
// unchanged (e.g. for one frame).
struct ResolvedLight {
    const Light *light = nullptr;
    // World space.
    Vec3f position{ 0.0f, 0.0f, 0.0f };
    // The normalized direction the light travels (the Object's -Z).
    Vec3f direction{ 0.0f, 0.0f, -1.0f };
};

struct ResolvedLighting {
    // Enabled lights of visible Objects, depth-first.
    std::vector<ResolvedLight> lights;
    // The root Environment's ambient (its default if root has none).
    Vec3f ambient = Environment{}.ambient();
    // 2^exposure of the camera.
    float exposure_scale = 1.0f;
};

// Every Light in root's subtree, depth-first, enabled or not.
[[nodiscard]] auto lights(Object &root) -> std::generator<Light &>;
[[nodiscard]] auto lights(const Object &root) -> std::generator<const Light &>;

// root's Environment, added if missing.
auto environment(Object &root) -> Environment &;

// The lighting of root's subtree seen through camera.
[[nodiscard]] auto resolve_lighting(const Object &root, const Camera &camera)
    -> ResolvedLighting;

// Gives obj a Light of shape's type and moves obj to world_pose (e.g. a
// camera's, so the light covers what is in view).  Point and spot lights
// start brighter, as they fall off with distance.
// On failure, obj's transform and features are unchanged.
[[nodiscard]] auto place_light(Object &obj, Light::Shape shape, const AffineTransformf &world_pose)
    -> std::expected<std::reference_wrapper<Light>, TransformError>;

} // namespace balsa::scene_graph
