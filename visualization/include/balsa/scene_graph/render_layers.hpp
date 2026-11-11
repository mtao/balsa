#pragma once
#include "balsa/scene_graph/types.hpp"

namespace balsa::scene_graph {

// ── Material Properties ─────────────────────────────────────────────
//
// Per-mesh material response to scene lighting.  The lights live on the
// scene's Light features and the ambient light on its Environment; these
// fields control how the mesh reacts to them.

struct MaterialProperties {
    // Multiplies the scene's ambient light.
    float ambient_strength = 1.0f;
    float diffuse_strength = 1.0f;
    float specular_strength = 0.5f;
    float shininess = 32.0f;
};

}// namespace balsa::scene_graph
