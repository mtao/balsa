#pragma once

#include <array>
#include <concepts>
#include <expected>

#include <zipper/Matrix.hpp>
#include <zipper/Vector.hpp>

#include "KDOP.hpp"

namespace balsa::geometry::spatial {

enum class FrustumError { NonFiniteMatrix, SingularMatrix, InfiniteCorner };

/// A world-space view frustum with zero-to-one clip depth. Intersection tests
/// support infinite far planes.
template <std::floating_point T>
class Frustum {
  public:
    using Vector3 = ::zipper::Vector<T, 3>;
    using Vector4 = ::zipper::Vector<T, 4>;
    using Matrix4 = ::zipper::Matrix<T, 4, 4>;

    /// Returns NonFiniteMatrix if the matrix or its clip-plane coefficients
    /// are non-finite. Singular matrices are accepted for intersection tests.
    [[nodiscard]] static auto from_clip_matrix(const Matrix4 &world_to_clip)
        -> std::expected<Frustum, FrustumError>;

    /// Near then far; each face is ordered (-x,-y), (+x,-y), (+x,+y),
    /// (-x,+y) in clip coordinates. Connect corresponding corners for an
    /// outline. The orientation in world space depends on the projection.
    /// Returns SingularMatrix for a singular matrix, or InfiniteCorner if a
    /// corner is at infinity (e.g. an infinite-far projection).
    [[nodiscard]] auto corners() const
        -> std::expected<std::array<Vector3, 8>, FrustumError>;

    /// Conservative intersection test: false means the box is disjoint; true
    /// may be a false positive. An empty box never intersects.
    [[nodiscard]] auto intersects(const AABB<T, 3> &box) const -> bool;

  private:
    Frustum() = default;
    std::array<Vector4, 6> m_planes;
    Matrix4 m_world_to_clip;
};

} // namespace balsa::geometry::spatial

#include "Frustum.hxx"
