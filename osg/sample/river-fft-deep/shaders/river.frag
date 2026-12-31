#version 330 compatibility

// x 流动距离 (m)，y 几何波幅 (m)，z 细波强度，w 太阳高度角 (rad)
uniform vec4 waves;
uniform bool bed;
uniform bool flatSurface;
uniform float visibility; // 水下能见度 (m)
uniform float whitecaps;

in vec3 position;
in vec4 channel;
in vec3 direction;
in vec2 slope;
out vec4 color;

#include "waves.glsl"

struct Surface {
    vec3 normal;
    float streak;
    float foam;
    float blur;
};

// 三维值噪声与带像素过滤的 FBM
float hash3(vec3 p) {
    p = fract(p * vec3(.1031, .1030, .0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}

float valueNoise3(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    f = f * f * (3. - 2. * f);
    const vec3 x = vec3(1, 0, 0), y = vec3(0, 1, 0), z = vec3(0, 0, 1);
    return mix(mix(mix(hash3(i), hash3(i + x), f.x), mix(hash3(i + y), hash3(i + x + y), f.x), f.y),
               mix(mix(hash3(i + z), hash3(i + x + z), f.x),
                   mix(hash3(i + y + z), hash3(i + x + y + z), f.x), f.y),
               f.z);
}

float fbm(vec3 p, int layers, float footprint) {
    float h = 0., a = .5;
    for (int i = 0; i < layers; ++i) {
        // 逐层滤除小于像素的噪声，保留各层的平均亮度。
        float weight = 1. - smoothstep(.35, 1., footprint);
        if (weight == 0.) break;
        h += a * weight * (valueNoise3(p) - .5);
        footprint *= 2.;
        p.xy = mat2(1.6, 1.2, -1.2, 1.6) * p.xy;
        p.z *= 2.;
        a *= .5;
    }
    return h + (1. - exp2(-float(layers))) * .5;
}

// 水面反射与水下折射共用的天空。按像素角宽过滤云层和太阳高光。
vec3 sky(vec3 d, float blur) {
    float sunAngle = waves.w;
    vec3 sun = vec3(.32, .9474175, 0) * cos(sunAngle) + vec3(0, 0, sin(sunAngle));
    float day = smoothstep(.01, .38, sunAngle);
    float z = max(d.z, 0.);
    float r = length(d - sun);
    vec3 light = mix(vec3(1, .36, .1), vec3(1, .94, .8), day);
    vec3 horizon = mix(vec3(1.16, .46, .20), vec3(.75, 1.03, 1.36), day);
    vec3 c = mix(horizon, vec3(.018, .135, .44), 1. - exp(-6.5 * z));
    c += light * (.32 * exp(-3. * r) + 1.8 * exp(-14. * r));
    vec2 uv = d.xy / (z + .055);
    float cloud = smoothstep(.50, .76, fbm(vec3(uv * 1.1, 3.4), 5, blur * 1.1 / (z + .055))) *
                  smoothstep(.025, .19, z);
    c = mix(c, mix(vec3(.34, .37, .48), light * 1.9, cloud), cloud * .83);
    float radius = sqrt(.0001 + blur * blur);
    float disk = .007 / (radius * radius) * (1. - smoothstep(.75 * radius, 1.25 * radius, r));
    float halo = 24. * exp(-66. * r) / (1. + 1200. * blur * blur);
    return c + light * (disk + halo) * (1. - cloud);
}

vec3 throughWater(vec3 light, float path, float depth) {
    vec3 transmission = exp(-vec3(3.7, 1.65, 1.4) * path / visibility);
    vec3 haze = vec3(.009, .155, .19) * exp(-.16 * depth) * (.38 + .62 * sin(waves.w));
    return mix(haze, light, transmission);
}

// 焦散随水流移动，河床纹理固定在河道坐标中。
float caustics(vec2 p) {
    float t = waves.x * .37;
    p.y -= .6 * t;
    p += .32 * sin(p.yx * 2.1 + t) + .19 * cos(p * 3.2 - t);
    float a = sin(3.7 * p.x + 1.9 * p.y + t) + sin(4.3 * p.y - .8 * t) + cos(2.9 * (p.x - p.y));
    return exp(-13. * a * a);
}

vec3 shadeBed(float path, float eyeDepth) {
    vec2 uv = channel.xy;
    float footprint = max(length(dFdx(uv)), length(dFdy(uv)));
    float grain = fbm(vec3(uv * 1.8, 3.), 5, footprint * 1.8);
    if (position.z >= 0.) {
        float grass = smoothstep(8.3, 10., abs(uv.x) + grain);
        vec3 bank = mix(vec3(.36, .26, .14), vec3(.07, .16, .047), grass);
        return bank * (.36 + grain * 1.25);
    }

    float depth = -position.z;
    float light = caustics(uv + vec2(.35, .16) * depth) * (1. - smoothstep(.06, .35, footprint));
    vec3 sand = mix(vec3(.09, .085, .055), vec3(.72, .61, .39), smoothstep(.23, .75, grain));
    vec3 litSand = sand * exp(-vec3(.39, .16, .12) * depth) * (.32 + sin(waves.w) * (1. + 2.8 * light));
    return throughWater(litSand, path, eyeDepth);
}

vec2 flowCoordinates(vec2 uv, float travel) {
    uv.y -= travel;
    vec3 drift = vec3(uv * vec2(.24, .13), .045 * travel);
    vec2 eddy = vec2(valueNoise3(drift), valueNoise3(drift + vec3(7., 13., 2.))) - .5;
    return uv + eddy * vec2(1.35, 1.9);
}

// 两侧共用法线和泡沫。在正反面分支之前求屏幕导数。
Surface sampleSurface(float span, float rayWidth) {
    vec2 current = flowCoordinates(channel.xy, waves.x);
    vec2 st = current * vec2(.92, .65);
    float pixel = max(.55 * span, max(length(dFdx(st)), length(dFdy(st))));
    vec3 detail = texture(spectrum, st * 3.7 / tileLength).rgb;
    vec2 gradient = detail.yz * vec2(.92, .65);

    vec2 right = normalize(channel.zw);
    mat2 basis = mat2(right, vec2(-right.y, right.x));
    float resolved = 1. - smoothstep(.5, 3., span);
    Surface water;
    vec2 waveSlope = slope;
    if (flatSurface) {
        vec2 uv = channel.xy - vec2(0, waves.x);
        waveSlope = surfaceWave(uv, waves.y).yz;
    }
    water.normal = normalize(vec3(-basis * (waveSlope * resolved + waves.z * gradient), 1));
    water.blur = rayWidth + .055 * smoothstep(.04, 1.2, span);
    water.streak = fbm(vec3(current * vec2(.68, .18), 1.2 + .025 * waves.x), 4, pixel * .7);
    // Match the displacement coordinates so whitecaps stay on the moving crests.
    vec2 crestUV = (channel.xy - vec2(0., waves.x)) / tileLength;
    float crest = texture(spectrum, crestUV).a;
    float grain = fbm(vec3(current * vec2(2.8, 6.), detail.x), 3, 4.*pixel);
    float breaking = crest * waves.y * (1.-smoothstep(6.,8.,abs(channel.x)));
    float cap = smoothstep(.043,.09,breaking);
    cap *= smoothstep(.42,.68,grain + .14*detail.x);
    water.foam = whitecaps * cap * resolved;
    return water;
}

vec3 shadeFromAir(Surface water, vec3 ray) {
    float cosI = clamp(dot(-ray, water.normal), 0., 1.);
    float fresnel = .035 + .965 * pow(1. - cosI, 5.);
    float shallows = smoothstep(4., 8., abs(channel.x));
    vec3 base = mix(vec3(.008, .085, .11), vec3(.075, .32, .24), shallows);
    vec3 reflected = sky(reflect(ray, water.normal), water.blur);
    vec3 lit = mix(base * (.56 + water.streak), reflected, fresnel);
    return mix(lit, vec3(.8, .98, 1.), .75 * water.foam);
}

vec3 shadeFromWater(Surface water, vec3 ray, float path, float eyeDepth) {
    // 全反射时 refract 返回零向量，此时反射权重为 1。
    vec3 air = refract(ray, -water.normal, 1.333);
    float cosI = clamp(dot(ray, water.normal), 0., 1.);
    float cosT = max(dot(air, water.normal), 0.);
    float reflection = .02 + .98 * pow(1. - min(cosI, cosT), 5.);
    vec3 reflectedBed = vec3(.018, .105, .092) * (.6 + .7 * water.streak);
    vec3 lit = mix(sky(air, water.blur), reflectedBed, reflection);
    lit = mix(lit, vec3(.55, .8, .78), water.foam * .6);
    return throughWater(lit, path, eyeDepth);
}

vec3 shadeSurface(float path, float eyeZ) {
    vec3 ray = normalize(direction);
    // 在平均水面上估算像素覆盖长度，避免掠射时受三角形朝向影响。
    float rayWidth = max(length(dFdx(ray)), length(dFdy(ray)));
    float span = path * rayWidth / max(abs(ray.z), .025);
    Surface water = sampleSurface(span, rayWidth);
    vec3 above = shadeFromAir(water, ray);
    if (flatSurface) {
        if (gl_FrontFacing) return above;
        return shadeFromWater(water, ray, path, max(0., -eyeZ));
    }
    float grazing = (1. - smoothstep(.008, .065, abs(ray.z))) * smoothstep(.16, 1.1, span);
    if (gl_FrontFacing && grazing <= 0.) return above;

    // 水线附近同一像素可能覆盖多个正反面，用相机高度平滑过渡。
    vec3 below = shadeFromWater(water, ray, path, max(0., -eyeZ));
    float width = max(2. * rayWidth * path, .55 * waves.y);
    float coverage = smoothstep(-width, width, -eyeZ);
    float underwater = mix(gl_FrontFacing ? 0. : 1., coverage, grazing);
    return mix(above, below, underwater);
}

void main() {
    float eyeZ = position.z - direction.z;
    float path = length(direction);
    vec3 radiance = bed ? shadeBed(path, max(0., -eyeZ)) : shadeSurface(path, eyeZ);
    color = vec4(pow(1. - exp(-1.35 * radiance), vec3(1. / 2.2)), 1);
}
