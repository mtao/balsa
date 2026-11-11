#pragma once
#include "AbstractFeature.hpp"
#include "types.hpp"

#include <array>
#include <numbers>
#include <string_view>
#include <variant>

namespace balsa::scene_graph {

// ── Light ───────────────────────────────────────────────────────────
//
// Feature that makes an Object a punctual light, as glTF's
// KHR_lights_punctual.  Like glTF, the light is placed and aimed by its
// Object: it sits at the Object's origin and shines along the Object's
// -Z, so a Light on the camera Object is a headlight.
//
// What differs between light types lives in Shape; colour, intensity
// and enabled are common.  Scene-wide ambient light is on Environment.

class Light : public AbstractFeature {
  public:
    // Parallel rays along -Z.
    struct Directional {
        static constexpr std::string_view name = "Directional";
    };
    // From the origin in all directions.
    struct Point {
        static constexpr std::string_view name = "Point";
        // Distance where the light reaches zero; 0 means infinite.
        float range = 0.0f;
    };
    // From the origin, in a cone around -Z.
    struct Spot {
        static constexpr std::string_view name = "Spot";
        float range = 0.0f;
        // Angles from -Z in radians: full intensity inside the inner cone,
        // none outside the outer.
        float inner_cone_angle = 0.0f;
        float outer_cone_angle = std::numbers::pi_v<float> / 4.0f;
    };
    using Shape = std::variant<Directional, Point, Spot>;

    // One default of each alternative, in index order (e.g. for menus).
    [[nodiscard]] static constexpr auto shapes() -> std::array<Shape, std::variant_size_v<Shape>> {
        return {Directional{}, Point{}, Spot{}};
    }

    Light() = default;
    explicit Light(Shape shape) : shape(shape) {}

    Shape shape;
    // Linear RGB.
    Vec3f color{ 1.0f, 1.0f, 1.0f };
    // Illuminance (lux) for directional lights, luminous intensity
    // (candela) for point and spot lights.
    float intensity = 1.0f;
    bool enabled = true;

    [[nodiscard]] static constexpr auto name(const Shape &shape) -> std::string_view {
        return std::visit([](const auto &s) { return s.name; }, shape);
    }
    [[nodiscard]] auto name() const -> std::string_view { return name(shape); }

    // The shape's range, or nullptr if it has none (directional lights).
    template <typename Self>
    [[nodiscard]] auto range(this Self &self) {
        using Result = decltype(&std::get_if<Point>(&self.shape)->range);
        return std::visit(
            [](auto &s) -> Result {
                if constexpr (requires { s.range; }) {
                    return &s.range;
                } else {
                    return nullptr;
                }
            },
            self.shape);
    }

    // Changes to next's type, keeping the range when both have one.
    auto set_shape(Shape next) -> void {
        if (next.index() == shape.index()) return;
        if (const float *old = range()) {
            std::visit(
                [old](auto &s) {
                    if constexpr (requires { s.range; }) s.range = *old;
                },
                next);
        }
        shape = next;
    }
};

}// namespace balsa::scene_graph
