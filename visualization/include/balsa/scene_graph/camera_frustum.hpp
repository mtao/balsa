#pragma once

#include <expected>

#include <balsa/geometry/spatial/Frustum.hpp>

#include "MeshGeometry.hpp"

namespace balsa::scene_graph {

class Camera;

/// The finite frustum actually clipped by Vulkan, in world space. This uses
/// Vulkan's zero-to-one clip-depth interval, regardless of how the camera's
/// projection was constructed. The camera must be attached to an Object.
[[nodiscard]] auto camera_frustum(const Camera &camera)
    -> std::expected<geometry::spatial::Frustum<float>, geometry::spatial::FrustumError>;

/// A twelve-edge outline of a frustum in the frustum's coordinate space.
/// Positions carry the position semantic and can be drawn by a wireframe
/// layer. The caller chooses how and where to display the geometry.
[[nodiscard]] auto frustum_outline(const geometry::spatial::Frustum<float> &frustum)
    -> MeshGeometry;

} // namespace balsa::scene_graph
