// Descriptor set 0, shared by every program (see ShaderProgram.hpp).

layout(set = 0, binding = 0) uniform Transforms {
    mat4 model;
    mat4 view;
    mat4 projection;
    mat4 normal_matrix;   // transpose(inverse(model))
    vec4 camera_pos;      // xyz = world-space camera position
};

// A punctual light in world space; see balsa/lights.glsl.  std140: each
// vec3 shares a 16-byte slot with the scalar after it (64 bytes in all).
struct SceneLight {
    vec3 position;
    uint type;              // LIGHT_DIRECTIONAL, LIGHT_POINT or LIGHT_SPOT
    vec3 direction;         // the way the light travels
    float range;            // 0 = infinite
    vec3 radiance;          // colour * intensity
    float cos_inner_cone;   // spot lights
    float cos_outer_cone;
};
const uint MAX_SCENE_LIGHTS = 16u;   // k_max_scene_lights

layout(set = 0, binding = 1) uniform SceneLighting {
    vec3 ambient_light;     // ambient colour * intensity
    float exposure_scale;   // 2^EV
    uint light_count;
    SceneLight scene_lights[MAX_SCENE_LIGHTS];
};
