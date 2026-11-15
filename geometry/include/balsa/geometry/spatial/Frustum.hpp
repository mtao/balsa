#pragma once

#include <array>
#include <concepts>
#include <expected>

#include <zipper/Matrix.hpp>
#include <zipper/Vector.hpp>

#include "KDOP.hpp"

namespace balsa::geometry::spatial {

/// The near clip plane is z = -w for OpenGL and z = 0 for Vulkan/Direct3D.
enum class ClipDepth { MinusOneToOne, ZeroToOne };

enum class FrustumError { NonFiniteMatrix, SingularMatrix, InfiniteCorner };

/// A finite world-space view frustum, derived from a world-to-clip matrix.
/// Planes face inward and need not be normalized.
template <std::floating_point T>
class Frustum {
  public:
    using Vector3 = ::zipper::Vector<T, 3>;
    using Vector4 = ::zipper::Vector<T, 4>;
    using Matrix4 = ::zipper::Matrix<T, 4, 4>;

    /// The matrix must be finite and invertible and all eight clip corners
    /// must map to finite points. Infinite-far projections are not supported.
    [[nodiscard]] static auto from_clip_matrix(const Matrix4 &world_to_clip,
                                               ClipDepth depth)
        -> std::expected<Frustum, FrustumError>;

    /// Near then far; each face is ordered (-x,-y), (+x,-y), (+x,+y),
    /// (-x,+y) in clip coordinates. Connect corresponding corners for an
    /// outline. The orientation in world space depends on the projection.
    [[nodiscard]] auto corners() const -> const std::array<Vector3, 8> & {
        return m_corners;
    }

    /// Conservative plane test: false only when a box is outside a plane.
    /// An empty box never intersects. A true result may be a false positive.
    [[nodiscard]] auto intersects(const AABB<T, 3> &box) const -> bool;

  private:
    Frustum() = default;
    std::array<Vector4, 6> m_planes;
    std::array<Vector3, 8> m_corners;
};

} // namespace balsa::geometry::spatial

#include "Frustum.hxx"
