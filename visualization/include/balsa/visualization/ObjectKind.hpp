#pragma once
// What kind of thing a scene Object is, for the UI: a label and an icon,
// like Blender's outliner.  Kinds are registered in object_kinds(), so new
// feature types (and applications) add their own without editing balsa;
// adding an existing id replaces it.

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <balsa/catalog/Catalog.hpp>

namespace balsa::scene_graph {
class Object;
} // namespace balsa::scene_graph

namespace balsa::visualization {

// Glyphs are symbols of this (installed) font, from the Basic Multilingual
// Plane so ImGui's 16-bit characters can show them.
inline constexpr std::string_view glyph_font_family = "Symbols Nerd Font";

struct ObjectKind {
    std::string id;       // e.g. "balsa.camera"
    std::string label;    // e.g. "Camera"
    std::string glyph;    // UTF-8, in glyph_font_family
    std::string fallback; // shown without the font, e.g. "[C]"
    // Order among an object's kinds, highest first (ties by id).
    int priority = 0;
    // Shown only when no other kind matches (e.g. group, empty).
    bool fallback_only = false;
    std::function<bool(const scene_graph::Object &)> matches;
};

// Built-ins: camera, the light types, mesh, group (an Object with only
// children) and empty (anything else).
auto object_kinds() -> catalog::Catalog<ObjectKind> &;

// Every kind of obj (one per matching feature), highest priority first;
// when none match, the best fallback-only kind ("balsa.empty" at least).
[[nodiscard]] auto kinds_of(const scene_graph::Object &obj) -> std::vector<const ObjectKind *>;
// The first of kinds_of(obj): where one icon fits.
[[nodiscard]] auto object_kind(const scene_graph::Object &obj) -> const ObjectKind &;

} // namespace balsa::visualization
