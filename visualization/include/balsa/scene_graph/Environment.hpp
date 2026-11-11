#pragma once
#include "AbstractFeature.hpp"
#include "types.hpp"

namespace balsa::scene_graph {

// ── Environment ─────────────────────────────────────────────────────
//
// Scene-wide light that is not a punctual Light: for now a uniform
// ambient term.  Lives on the scene root (MeshScene::environment()).
// Later stages add an environment image (skybox, image-based lighting).

class Environment : public AbstractFeature {
  public:
    // Linear RGB of the ambient light.
    Vec3f ambient_color{ 1.0f, 1.0f, 1.0f };
    // Multiplies ambient_color.
    float ambient_intensity = 0.15f;

    [[nodiscard]] auto ambient() const -> Vec3f {
        return (ambient_intensity * ambient_color).eval();
    }
};

}// namespace balsa::scene_graph
