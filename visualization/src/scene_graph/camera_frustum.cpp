#include "balsa/scene_graph/camera_frustum.hpp"

#include "balsa/scene_graph/Camera.hpp"

#include <array>
#include <cstdint>
#include <utility>

namespace balsa::scene_graph {

auto camera_frustum(const Camera &camera)
    -> std::expected<geometry::spatial::Frustum<float>, CameraFrustumError> {
    using Frustum = geometry::spatial::Frustum<float>;
    const auto view = camera.view_matrix();
    if (!view) return std::unexpected(CameraFrustumError{view.error()});
    const Frustum::Matrix4 world_to_clip = camera.projection_matrix() * *view;
    auto frustum = Frustum::from_clip_matrix(world_to_clip);
    if (!frustum) return std::unexpected(CameraFrustumError{frustum.error()});
    return std::move(*frustum);
}

auto frustum_outline(const geometry::spatial::Frustum<float> &frustum)
    -> std::expected<MeshGeometry, geometry::spatial::FrustumError> {
    const auto corners = frustum.corners();
    if (!corners) return std::unexpected(corners.error());
    ::zipper::Matrix<float, 3, 8, false> positions;
    for (std::size_t i = 0; i < corners->size(); ++i) {
        positions.col(i) = (*corners)[i];
    }
    constexpr std::array<uint32_t, 24> edges{
        0, 1, 1, 2, 2, 3, 3, 0,
        4, 5, 5, 6, 6, 7, 7, 4,
        0, 4, 1, 5, 2, 6, 3, 7};
    MeshGeometry result;
    result.add_attribute("positions", AttributeDomain::Vertex, positions.expression().as_mdspan(),
                         {.semantic = semantics::position()});
    result.set_edge_indices(::zipper::mdspan<const uint32_t, ::zipper::extents<12, 2>>(
        edges.data()));
    return result;
}

} // namespace balsa::scene_graph
