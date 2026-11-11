// The "balsa.phong" material (set 1) and its lighting.

layout(set = 1, binding = 0) uniform Material {
    vec4 u_color;          // uniform colour
    vec4 u_response;       // ambient (times the scene's), diffuse and specular
                           // strength, shininess
    vec4 u_scalar_range;   // x = min, y = max, z = two-sided (> 0.5)
    vec4 u_scalar_select;  // x = mode (0 component, 1 p-norm),
                           // y = component or p, z = component count,
                           // w = debug channel
};

#include "balsa/lights.glsl"

// Diffuse (with ambient) and specular terms at world position P with
// normal N seen along V, summed over the scene's lights.  With no lights
// only the ambient term remains.
void phong_terms(vec3 P, vec3 N, vec3 V, out vec3 diffuse, out vec3 specular) {
    if (u_scalar_range.z > 0.5 && dot(N, V) < 0.0) {
        N = -N;   // two-sided: face the viewer
    }
    // u_response.x scales the scene's ambient light.
    diffuse = u_response.x * ambient_light;
    specular = vec3(0.0);
    for (uint i = 0u; i < light_count; ++i) {
        vec3 L;
        vec3 radiance;
        light_incident(i, P, L, radiance);
        vec3 H = normalize(L + V);
        diffuse += u_response.y * max(dot(N, L), 0.0) * radiance;
        specular += u_response.z * pow(max(dot(N, H), 0.0), u_response.w) * radiance;
    }
}
