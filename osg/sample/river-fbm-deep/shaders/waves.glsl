uniform float waveTime;

float hash(vec2 p) {
    vec3 q = fract(p.xyx * vec3(.1031, .1030, .0973));
    q += dot(q, q.yzx + 33.33);
    return 2. * fract((q.x + q.y) * q.z) - 1.;
}

// 每个采样点有独立的相位和频率，让波峰在随水流移动时起伏。
float heightAt(vec2 cell, float phase) {
    float rate = 1. + .32 * hash(cell + vec2(7.3, 19.1));
    return sin(phase * rate + 3.141593 * hash(cell));
}

// 返回高度和解析梯度，梯度通过链式法则转回河道坐标。
vec3 swell(vec2 uv, mat2 transform, float phase) {
    vec2 p = transform * uv;
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3. - 2. * f);
    float a = heightAt(i, phase), b = heightAt(i + vec2(1, 0), phase);
    float c = heightAt(i + vec2(0, 1), phase), d = heightAt(i + vec2(1, 1), phase);
    vec2 rows = mix(vec2(a, c), vec2(b, d), u.x);
    vec2 grad = 6. * f * (1. - f) * vec2(mix(b - a, d - c, u.y), rows.y - rows.x);
    return vec3(mix(rows.x, rows.y, u.y), grad * transform);
}

vec3 surfaceWave(vec2 uv, float travel, float amplitude) {
    // 波幅增大时限制中短波的权重，避免波峰过尖。
    float steep = smoothstep(.065, .2, amplitude);
    vec3 longWave = swell(uv, mat2(.18, .09, -.06, .34), 1.65 * waveTime);
    vec3 middleWave = swell(uv + vec2(17., .09 * travel), mat2(.36, -.27, .19, .60), 2.65 * waveTime);
    vec3 shortWave = swell(uv - vec2(9., .07 * travel), mat2(.58, .38, -.31, .91), 3.85 * waveTime);
    vec3 wave = .65 * longWave + mix(.34, .25, steep) * middleWave + mix(.14, .07, steep) * shortWave;

    // 距中心线 6 到 8 米之间平滑收波，坡度也要计入衰减函数的导数。
    float t = clamp((abs(uv.x) - 6.) * .5, 0., 1.);
    float weight = amplitude * (1. - t * t * (3. - 2. * t));
    vec3 result = weight * wave;
    result.y -= amplitude * wave.x * 3. * t * (1. - t) * sign(uv.x);
    return result;
}

