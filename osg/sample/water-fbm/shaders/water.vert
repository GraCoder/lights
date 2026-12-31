#version 330 compatibility
uniform vec4 waves;
uniform float amplitude;
uniform float irregularity;
out vec3 direction;
out vec2 surfaceXY;
out vec3 surfaceNormal;

// Long waves displace the mesh. The gradient follows the same phase as height.
void swell(vec2 k, vec2 bend, float weight, inout float height, inout vec2 gradient) {
    float phase = dot(k,gl_Vertex.xy) - sqrt(9.81*length(k))*waves.y;
    float offset = dot(bend,gl_Vertex.xy) + .19*waves.y;
    phase += 2.4*irregularity*sin(offset);
    vec2 localK = k + 2.4*irregularity*cos(offset)*bend;
    height += weight*sin(phase);
    gradient += weight*cos(phase)*localK;
}
void main() {
    float h = 0.;
    vec2 gradient = vec2(0);
    if (amplitude > 0.) {
        swell(vec2(.06,.11),vec2(-.032,.019),.55,h,gradient);
        swell(vec2(-.15,.08),vec2(.024,.041),.3,h,gradient);
        swell(vec2(.09,.23),vec2(.052,-.012),.15,h,gradient);
    }
    vec4 p = gl_Vertex;
    p.z += amplitude*h;
    surfaceXY = p.xy;
    surfaceNormal = vec3(-amplitude*gradient,1);
    direction = p.xyz - gl_ModelViewMatrixInverse[3].xyz;
    gl_Position = gl_ModelViewProjectionMatrix*p;
}
