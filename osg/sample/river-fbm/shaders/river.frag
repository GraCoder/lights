#version 330 compatibility
in vec4 channel;
in vec3 direction;
in vec2 slope;
uniform vec4 waves;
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
    vec3 sun = vec3(.32,.9474175,0)*cos(waves.w) + vec3(0,0,sin(waves.w));
    float day = smoothstep(.01,.38,waves.w);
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
void main() {
    vec2 uv = channel.xy - vec2(0,waves.x);
    float edge = abs(uv.x);
    vec3 drift = vec3(uv*vec2(.24,.13),.045*waves.x);
    vec2 eddy = vec2(valueNoise3(drift),valueNoise3(drift+vec3(7.,13.,2.)))-.5;
    vec2 current = uv + eddy*vec2(1.35,1.9);
    vec2 st = current*vec2(.92,.65);
    float pixel = max(length(dFdx(st)),length(dFdy(st)));
    vec3 p = vec3(st,.035*waves.x);
    float h = fbm(p,4,pixel);
    vec2 dh = vec2(fbm(p+vec3(.04,0,0),4,pixel)-h,
                   fbm(p+vec3(0,.04,0),4,pixel)-h)/.04;
    vec2 right = normalize(channel.zw);
    mat2 basis = mat2(right,vec2(-right.y,right.x));
    vec3 n = normalize(vec3(-basis*(slope+waves.z*dh),1));
    vec3 v = normalize(direction);
    float fresnel = .035+.965*pow(1.-clamp(dot(-v,n),0.,1.),5.);
    float streak = fbm(vec3(current*vec2(.68,.18),1.2+.025*waves.x),4,pixel*.7);
    float shallows = smoothstep(4.,8.,edge);
    vec3 base = mix(vec3(.008,.085,.11),vec3(.075,.32,.24),shallows);
    vec3 c = mix(base*(.56+streak),sky(reflect(v,n)),fresnel);
    float foam = smoothstep(.61,.79,streak+.24*(h-.5)+.15*smoothstep(7.,8.,edge));
    c = mix(c,vec3(.8,.98,1.),.75*foam);
    // Shore detail stays fixed in the unadvected coordinates.
    float grain = fbm(vec3(channel.xy*.8,3.),4,max(length(dFdx(channel.xy)),length(dFdy(channel.xy)))*.8);
    vec3 bank = mix(vec3(.36,.26,.14),vec3(.07,.16,.047),smoothstep(8.3,10.,edge+grain));
    if (edge>8.) c = bank*(.36+grain*1.25);
    color = vec4(pow(1.-exp(-1.35*c),vec3(1./2.2)),1);
}
