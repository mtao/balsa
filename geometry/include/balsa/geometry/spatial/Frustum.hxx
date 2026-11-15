#pragma once
#include "Frustum.hpp"

#include <cmath>
#include <limits>
#include <utility>

#include <zipper/ArrayBase.hpp>
#include <zipper/ArrayBase.hxx>
#include <zipper/VectorBase.hpp>
#include <zipper/utils/decomposition/qr.hpp>

namespace balsa::geometry::spatial {

template <std::floating_point T>
auto Frustum<T>::from_clip_matrix(const Matrix4 &matrix, ClipDepth depth)
    -> std::expected<Frustum, FrustumError> {
    const auto finite = [](T value) { return std::isfinite(value); };
    if (!::zipper::as_array(matrix).unary_expr(finite).all()) {
        return std::unexpected(FrustumError::NonFiniteMatrix);
    }

    // Factor once, then solve directly for each clip corner. QR's solve
    // reports a singular matrix as a value rather than throwing.
    const auto factor = ::zipper::utils::decomposition::qr(matrix);

    const Vector4 x = ::zipper::as_vector(matrix.row(0));
    const Vector4 y = ::zipper::as_vector(matrix.row(1));
    const Vector4 z = ::zipper::as_vector(matrix.row(2));
    const Vector4 w = ::zipper::as_vector(matrix.row(3));
    Frustum result;
    result.m_planes[0] = w + x;
    result.m_planes[1] = w - x;
    result.m_planes[2] = w + y;
    result.m_planes[3] = w - y;
    result.m_planes[4] = depth == ClipDepth::ZeroToOne ? z : Vector4(w + z);
    result.m_planes[5] = w - z;
    for (const auto &plane : result.m_planes) {
        if (!::zipper::as_array(plane).unary_expr(finite).all()) {
            return std::unexpected(FrustumError::NonFiniteMatrix);
        }
    }

    constexpr std::array<std::array<int, 2>, 4> xy{{{-1, -1}, {1, -1},
                                                     {1, 1}, {-1, 1}}};
    for (std::size_t face = 0; face < 2; ++face) {
        const T clip_z = face == 0 && depth == ClipDepth::MinusOneToOne ? T(-1)
                         : face == 0 ? T(0) : T(1);
        for (std::size_t i = 0; i < xy.size(); ++i) {
            const Vector4 clip{T(xy[i][0]), T(xy[i][1]), clip_z, T(1)};
            const auto solved = factor.solve(clip);
            if (!solved) return std::unexpected(FrustumError::SingularMatrix);
            const Vector4 &homogeneous = *solved;
            if (!std::isfinite(homogeneous(3)) || homogeneous(3) == T(0)) {
                return std::unexpected(FrustumError::InfiniteCorner);
            }
            Vector3 point = homogeneous.template head<3>() / homogeneous(3);
            if (!::zipper::as_array(point).unary_expr(finite).all()) {
                return std::unexpected(FrustumError::InfiniteCorner);
            }
            result.m_corners[face * 4 + i] = std::move(point);
        }
    }
    return result;
}

template <std::floating_point T>
auto Frustum<T>::intersects(const AABB<T, 3> &box) const -> bool {
    if (box.is_empty()) return false;
    for (const auto &plane : m_planes) {
        const Vector3 normal = plane.template head<3>();
        // The support point maximizes the plane's dot product on the box.
        const Vector3 support = ::zipper::as_vector(
            (::zipper::as_array(normal) >= T(0)).select(box.slab_max(), box.slab_min()));
        const Vector3 absolute = ::zipper::as_vector(::zipper::as_array(normal).abs());
        const Vector3 abs_support = ::zipper::as_vector(::zipper::as_array(support).abs());
        const T tolerance = T(8) * std::numeric_limits<T>::epsilon()
                            * (absolute.dot(abs_support) + std::abs(plane(3)));
        if (normal.dot(support) + plane(3) < -tolerance) return false;
    }
    return true;
}

} // namespace balsa::geometry::spatial
