#version 330 compatibility
in vec2 surfaceXY;
uniform sampler2D spectrum;
uniform float tileLength;
uniform float strength;
uniform float whitecaps;
uniform float amplitude;
uniform float elevation;
in vec3 direction;
out vec4 color;

float hash3(vec3 p) {
    p = fract(p * vec3(.1031,.1030,.0973));
    p += dot(p,p.yxz+33.33);
    return fract((p.x+p.y)*p.z);
}
float valueNoise3(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    f = f*f*(3.-2.*f);
    const vec3 x=vec3(1,0,0), y=vec3(0,1,0), z=vec3(0,0,1);
    return mix(mix(mix(hash3(i),hash3(i+x),f.x),mix(hash3(i+y),hash3(i+x+y),f.x),f.y),
               mix(mix(hash3(i+z),hash3(i+x+z),f.x),mix(hash3(i+y+z),hash3(i+x+y+z),f.x),f.y),f.z);
}
float fbm(vec3 p, int layers, float footprint) {
    float h=0., a=.5;
    for(int i=0;i<layers;++i) {
        // Each octave doubles the number of noise cells covered by a pixel.
        float weight = 1. - smoothstep(.35, 1., footprint);
        if (weight == 0.) break;
        h += a*weight*(valueNoise3(p)-.5);
        footprint *= 2.;
        p.xy = mat2(1.6,1.2,-1.2,1.6)*p.xy;
        p.z *= 2.;
        a *= .5;
    }
    return h + (1. - exp2(-float(layers))) * .5;
}

// Local environment for specular reflection only.
vec3 sky(vec3 d) {
    vec3 sun = vec3(.32,.9474175,0)*cos(elevation) + vec3(0,0,sin(elevation));
    float day = smoothstep(.01,.38,elevation);
    float z = max(d.z,0.);
    float r = length(d-sun);
    vec3 light = mix(vec3(1,.36,.1),vec3(1,.94,.8),day);
    vec3 horizon = mix(vec3(1.16,.46,.20),vec3(.75,1.03,1.36),day);
    vec3 c = mix(horizon,vec3(.018,.135,.44),1.-exp(-6.5*z));
    c += light * (.32*exp(-3.*r)+1.8*exp(-14.*r));
    vec2 uv = d.xy / (z+.055);
    float cloud = smoothstep(.50,.76,fbm(vec3(uv*1.1,3.4),5,0.))*smoothstep(.025,.19,z);
    c = mix(c, mix(vec3(.34,.37,.48),light*1.9,cloud),cloud*.83);
    return c + light*(70.*(1.-smoothstep(.009,.011,r)) + 24.*exp(-66.*r))*(1.-cloud);
}
vec3 water(vec3 v) {
    vec2 uv = surfaceXY / tileLength;
    vec4 wave = texture(spectrum, uv);
    vec2 slope = wave.gb;
    // Rotate the short waves to avoid aligned repeating highlights.
    mat2 rotation = mat2(.8,.6,-.6,.8);
    vec3 shortWave = texture(spectrum, rotation * uv * 5.3).rgb;
    vec2 detail = shortWave.gb * rotation;
    vec3 n = normalize(vec3(-(amplitude * slope + strength * .24 * detail), 1.));
    if (!gl_FrontFacing) n = -n;
    vec3 reflected = reflect(v,n);
    float F = .02+.98*pow(1.-clamp(dot(-v,n),0.,1.),5.);
    vec3 lit = mix(vec3(0,.005,.02),sky(reflected),F);
    float footprint = max(length(dFdx(surfaceXY)), length(dFdy(surfaceXY)));
    float grain = fbm(vec3(surfaceXY * vec2(.8,1.8), shortWave.r), 3, 1.3*footprint);
    // Only steep crests break. Noise can fragment the cap but cannot create one.
    float breaking = wave.a * amplitude;
    float foam = smoothstep(.31,.72,breaking);
    foam *= smoothstep(.42,.68,grain + .14*shortWave.r);
    foam *= 1.-smoothstep(.35,1.8,footprint);
    return mix(lit, max(lit,vec3(1.65,1.8,1.85)), whitecaps * foam);
}
void main() {
    vec3 v = normalize(direction);
    vec3 c = water(v);
    color = vec4(pow(1.-exp(-1.35*c),vec3(1./2.2)),1);
}
