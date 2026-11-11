// Punctual lights (KHR_lights_punctual) from set 0; needs balsa/scene.glsl.

// SceneLight::type: the index of the light's Light::Shape alternative.
const uint LIGHT_DIRECTIONAL = 0u;
const uint LIGHT_POINT = 1u;
const uint LIGHT_SPOT = 2u;

// Light i as seen from world position p: the unit direction towards the
// light and the radiance arriving (before the cosine term).
void light_incident(uint i, vec3 p, out vec3 L, out vec3 radiance) {
    SceneLight light = scene_lights[i];
    radiance = light.radiance;
    if (light.type == LIGHT_DIRECTIONAL) {
        L = -light.direction;
        return;
    }
    vec3 to_light = light.position - p;
    float distance2 = max(dot(to_light, to_light), 1e-8);
    L = to_light * inversesqrt(distance2);
    // Inverse square, smoothly reaching zero at the range.
    float attenuation = 1.0 / distance2;
    if (light.range > 0.0) {
        float r2 = distance2 / (light.range * light.range);
        attenuation *= clamp(1.0 - r2 * r2, 0.0, 1.0);
    }
    radiance *= attenuation;
    if (light.type == LIGHT_SPOT) {
        float cos_angle = dot(light.direction, -L);
        float t = clamp((cos_angle - light.cos_outer_cone)
                            / max(light.cos_inner_cone - light.cos_outer_cone, 1e-4),
                        0.0, 1.0);
        radiance *= t * t;
    }
}

// Lit colour scaled by the camera's exposure.
vec3 exposed(vec3 color) { return color * exposure_scale; }
