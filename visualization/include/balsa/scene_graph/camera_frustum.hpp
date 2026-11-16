#pragma once

#include <expected>
#include <variant>

#include <balsa/geometry/spatial/Frustum.hpp>

#include "MeshGeometry.hpp"
#include "types.hpp"

namespace balsa::scene_graph {

class Camera;
using CameraFrustumError = std::variant<TransformError, geometry::spatial::FrustumError>;

/// The camera's world-space frustum under Vulkan's zero-to-one clip-depth
/// convention. The camera must be attached to an Object. Failure identifies
/// either an invalid camera transform or an invalid clip matrix.
[[nodiscard]] auto camera_frustum(const Camera &camera)
    -> std::expected<geometry::spatial::Frustum<float>, CameraFrustumError>;

/// A twelve-edge outline of a frustum in the frustum's coordinate space.
/// Positions carry the position semantic and can be drawn by a wireframe
/// layer. Returns the error from Frustum::corners() if corners are unavailable.
[[nodiscard]] auto frustum_outline(const geometry::spatial::Frustum<float> &frustum)
    -> std::expected<MeshGeometry, geometry::spatial::FrustumError>;

} // namespace balsa::scene_graph
