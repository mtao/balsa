#pragma once
// What kind of thing a scene Object is, for the UI: a label and an icon,
// like Blender's outliner.  Kinds are registered in object_kinds(), so new
// feature types (and applications) add their own without editing balsa;
// adding an existing id replaces it.

#include <functional>
#include <string>
#include <string_view>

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
    // The matching kind with the highest priority wins (ties by id).
    int priority = 0;
    std::function<bool(const scene_graph::Object &)> matches;
};

// Built-ins: camera, the light types, mesh, group (an Object with only
// children) and empty (anything else).
auto object_kinds() -> catalog::Catalog<ObjectKind> &;

// The kind of obj; "balsa.empty" when nothing more specific matches.
[[nodiscard]] auto object_kind(const scene_graph::Object &obj) -> const ObjectKind &;

} // namespace balsa::visualization
