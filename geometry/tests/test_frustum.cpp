#include <balsa/geometry/spatial/Frustum.hpp>

#include <catch2/catch_all.hpp>
#include <zipper/expression/nullary/Identity.hpp>
#include <zipper/transform/projection.hpp>
#include <zipper/transform/view.hpp>

#include <array>
#include <limits>
#include <numbers>

using balsa::geometry::spatial::AABB;
using balsa::geometry::spatial::ClipDepth;
using balsa::geometry::spatial::Frustum;
using balsa::geometry::spatial::FrustumError;
using Vec3 = ::zipper::Vector<double, 3>;

namespace {
auto box(std::array<double, 3> lo, std::array<double, 3> hi) -> AABB<double, 3> {
    auto result = AABB<double, 3>::from_point(lo);
    result.expand(hi);
    return result;
}
} // namespace

TEST_CASE("frustum_clip_depth_and_boxes", "[geometry][frustum]") {
    using Matrix = Frustum<double>::Matrix4;
    const Matrix identity = ::zipper::expression::nullary::Identity<double, 4, 4>();
    const auto gl = Frustum<double>::from_clip_matrix(identity, ClipDepth::MinusOneToOne);
    const auto vk = Frustum<double>::from_clip_matrix(identity, ClipDepth::ZeroToOne);
    REQUIRE(gl);
    REQUIRE(vk);

    CHECK(gl->intersects(box({-0.1, -0.1, -0.8}, {0.1, 0.1, -0.6})));
    CHECK_FALSE(vk->intersects(box({-0.1, -0.1, -0.8}, {0.1, 0.1, -0.6})));
    CHECK(vk->intersects(box({-0.1, -0.1, 0.0}, {0.1, 0.1, 0.1})));
    CHECK_FALSE(vk->intersects(box({2.0, -0.1, 0.2}, {3.0, 0.1, 0.5})));
    CHECK_FALSE(vk->intersects(box({-3.0, -0.1, 0.2}, {-2.0, 0.1, 0.5})));
    CHECK_FALSE(vk->intersects(box({-0.1, 2.0, 0.2}, {0.1, 3.0, 0.5})));
    CHECK_FALSE(vk->intersects(box({-0.1, -3.0, 0.2}, {0.1, -2.0, 0.5})));
    CHECK_FALSE(vk->intersects(box({-0.1, -0.1, 1.1}, {0.1, 0.1, 2.0})));
    CHECK(vk->intersects(box({0.9, -0.1, 0.2}, {2.0, 0.1, 0.5})));
    CHECK_FALSE(vk->intersects(AABB<double, 3>::empty()));
    const auto largest = std::numeric_limits<double>::max();
    CHECK(vk->intersects(box({-largest, -largest, -largest},
                             {largest, largest, largest})));
    CHECK(gl->corners()[0](2) == Catch::Approx(-1.0));
    CHECK(vk->corners()[0](2) == Catch::Approx(0.0));
    CHECK(vk->corners()[4](2) == Catch::Approx(1.0));
}

TEST_CASE("frustum_perspective_world_space", "[geometry][frustum]") {
    const auto projection = ::zipper::transform::perspective(std::numbers::pi_v<double> / 2,
                                                              2.0, 1.0, 10.0);
    const auto view = ::zipper::transform::look_at(Vec3{0, 0, 5}, Vec3{0, 0, 0}, Vec3{0, 1, 0});
    const Frustum<double>::Matrix4 matrix = (projection * view).to_matrix();
    const auto frustum = Frustum<double>::from_clip_matrix(matrix, ClipDepth::MinusOneToOne);
    REQUIRE(frustum);
    CHECK(frustum->corners()[0](0) == Catch::Approx(-2.0));
    CHECK(frustum->corners()[0](1) == Catch::Approx(-1.0));
    CHECK(frustum->corners()[0](2) == Catch::Approx(4.0));
    CHECK(frustum->corners()[6](0) == Catch::Approx(20.0));
    CHECK(frustum->corners()[6](2) == Catch::Approx(-5.0));
    CHECK(frustum->intersects(box({-0.1, -0.1, -0.1}, {0.1, 0.1, 0.1})));
    CHECK_FALSE(frustum->intersects(box({-1, -1, 6}, {1, 1, 7})));
    CHECK_FALSE(frustum->intersects(box({50, -1, 0}, {51, 1, 1})));

    // A rotated camera uses the full view matrix, not just its translation.
    const auto rotated = ::zipper::transform::look_at(Vec3{5, 0, 0}, Vec3{0, 0, 0}, Vec3{0, 1, 0});
    const Frustum<double>::Matrix4 rotated_matrix = (projection * rotated).to_matrix();
    const auto rotated_frustum = Frustum<double>::from_clip_matrix(rotated_matrix, ClipDepth::MinusOneToOne);
    REQUIRE(rotated_frustum);
    CHECK(rotated_frustum->intersects(box({-0.1, -0.1, -0.1}, {0.1, 0.1, 0.1})));
    CHECK_FALSE(rotated_frustum->intersects(box({6, -1, -1}, {7, 1, 1})));
}

TEST_CASE("frustum_rejects_bad_matrices", "[geometry][frustum]") {
    Frustum<double>::Matrix4 matrix{};
    matrix(0, 0) = std::numeric_limits<double>::quiet_NaN();
    auto invalid = Frustum<double>::from_clip_matrix(matrix, ClipDepth::ZeroToOne);
    REQUIRE_FALSE(invalid);
    CHECK(invalid.error() == FrustumError::NonFiniteMatrix);
    matrix(0, 0) = std::numeric_limits<double>::infinity();
    invalid = Frustum<double>::from_clip_matrix(matrix, ClipDepth::ZeroToOne);
    REQUIRE_FALSE(invalid);
    CHECK(invalid.error() == FrustumError::NonFiniteMatrix);
    matrix(0, 0) = 0.0;
    invalid = Frustum<double>::from_clip_matrix(matrix, ClipDepth::ZeroToOne);
    REQUIRE_FALSE(invalid);
    CHECK(invalid.error() == FrustumError::SingularMatrix);
    const auto infinite = ::zipper::transform::infinite_perspective(1.0, 1.0, 1.0);
    invalid = Frustum<double>::from_clip_matrix(infinite.to_matrix(), ClipDepth::MinusOneToOne);
    REQUIRE_FALSE(invalid);
    CHECK(invalid.error() == FrustumError::InfiniteCorner);
}
