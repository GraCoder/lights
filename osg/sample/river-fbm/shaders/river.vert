#version 330 compatibility
uniform vec4 waves; // travel, amplitude, ripple strength, sun angle
out vec4 channel;
out vec3 direction;
out vec2 slope;

float hash(vec2 p) {
    vec3 q = fract(p.xyx * vec3(.1031,.1030,.0973));
    q += dot(q,q.yzx+33.33);
    return 2.*fract((q.x+q.y)*q.z)-1.;
}

// Value noise and its analytic gradient in river coordinates.
vec3 swell(vec2 uv, mat2 transform) {
    vec2 p = transform*uv;
    vec2 i = floor(p), f = fract(p);
    vec2 u = f*f*(3.-2.*f);
    float a = hash(i), b = hash(i+vec2(1,0));
    float c = hash(i+vec2(0,1)), d = hash(i+vec2(1,1));
    vec2 rows = mix(vec2(a,c),vec2(b,d),u.x);
    vec2 grad = 6.*f*(1.-f)*vec2(mix(b-a,d-c,u.y),rows.y-rows.x);
    return vec3(mix(rows.x,rows.y,u.y),grad*transform);
}

void main() {
    channel = gl_MultiTexCoord0;
    vec2 uv = channel.xy - vec2(0,waves.x);
    // Oblique layers drift at slightly different speeds to break up long crests.
    vec3 wave = .68*swell(uv,mat2(.18,.09,-.06,.38))
              + .41*swell(uv+vec2(17.,.09*waves.x),mat2(.36,-.31,.19,.72))
              + .21*swell(uv-vec2(9.,.07*waves.x),mat2(.64,.45,-.35,1.19));
    float t = clamp((abs(uv.x)-6.)*.5,0.,1.);
    float w = waves.y*(1.-t*t*(3.-2.*t));
    vec4 p = gl_Vertex;
    p.z += w*wave.x;
    slope = w*wave.yz;
    slope.x -= waves.y*wave.x*3.*t*(1.-t)*sign(uv.x);
    direction = p.xyz - gl_ModelViewMatrixInverse[3].xyz;
    gl_Position = gl_ModelViewProjectionMatrix*p;
}
