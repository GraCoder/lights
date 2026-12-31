uniform sampler2D spectrum;
uniform float tileLength;

// Fade displacement to zero at the banks, including the fade derivative in the slope.
vec3 surfaceWave(vec2 uv, float amplitude) {
    vec3 wave = textureLod(spectrum, uv / tileLength, 0.).rgb;
    float t = clamp((abs(uv.x) - 6.) * .5, 0., 1.);
    vec3 result = amplitude * (1. - t * t * (3. - 2. * t)) * wave;
    result.y -= amplitude * wave.x * 3. * t * (1. - t) * sign(uv.x);
    return result;
}
