#include "balsa/visualization/ObjectKind.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <tuple>
#include <variant>

#include "balsa/scene_graph/Camera.hpp"
#include "balsa/scene_graph/Light.hpp"
#include "balsa/scene_graph/MeshInstance.hpp"
#include "balsa/scene_graph/Object.hpp"

namespace balsa::visualization {

namespace {
    namespace sg = scene_graph;

    template <typename F>
    auto has_feature(const sg::Object &obj) -> bool {
        return obj.find_feature<F>() != nullptr;
    }

    // Nerd Font names in comments (nerdfonts.com/cheat-sheet).
    auto make_defaults() -> catalog::Catalog<ObjectKind> {
        catalog::Catalog<ObjectKind> kinds{"object kind"};
        kinds.add({.id = "balsa.camera", .label = "Camera", .glyph = "\uEAD9", // cod-device_camera_video
                   .fallback = "[C]", .priority = 30, .matches = has_feature<sg::Camera>});
        // oct-sun, cod-lightbulb, cod-filter (a cone); by Light::Shape index.
        constexpr std::array<std::string_view, 3> light_glyphs{"\uF522", "\uEA61", "\uEAF1"};
        for (const auto &shape : sg::Light::shapes()) {
            const auto index = shape.index();
            const auto name = sg::Light::name(shape);
            std::string id = std::format("balsa.light.{}", name);
            std::ranges::transform(id, id.begin(), [](unsigned char c) { return std::tolower(c); });
            kinds.add({.id = std::move(id),
                       .label = std::format("{} Light", name),
                       .glyph = std::string(light_glyphs[index]),
                       .fallback = "[L]",
                       .priority = 20,
                       .matches = [index](const sg::Object &obj) {
                           const auto *light = obj.find_feature<sg::Light>();
                           return light && light->shape.index() == index;
                       }});
        }
        kinds.add({.id = "balsa.mesh", .label = "Mesh", .glyph = "\uF1B2", // fa-cube
                   .fallback = "[M]", .priority = 10, .matches = has_feature<sg::MeshInstance>});
        kinds.add({.id = "balsa.group", .label = "Group", .glyph = "\uEA83", // cod-folder
                   .fallback = "[G]", .priority = -10,
                   .matches = [](const sg::Object &obj) { return obj.children_count() > 0; }});
        kinds.add({.id = "balsa.empty", .label = "Empty", .glyph = "\uF05B", // fa-crosshairs
                   .fallback = "[O]", .priority = -20,
                   .matches = [](const sg::Object &) { return true; }});
        static_assert(std::variant_size_v<sg::Light::Shape> == 3);
        return kinds;
    }
} // namespace

auto object_kinds() -> catalog::Catalog<ObjectKind> & {
    static auto kinds = make_defaults();
    return kinds;
}

auto object_kind(const scene_graph::Object &obj) -> const ObjectKind & {
    const ObjectKind *best = nullptr;
    for (const auto &entry : object_kinds().all()) {
        const auto &kind = entry.value();
        if (!kind.matches || !kind.matches(obj)) continue;
        if (!best || std::tie(kind.priority, best->id) > std::tie(best->priority, kind.id)) {
            best = &kind;
        }
    }
    // "balsa.empty" matches everything.
    return best ? *best : object_kinds().find("balsa.empty")->value();
}

} // namespace balsa::visualization
