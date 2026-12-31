#version 330 compatibility
uniform sampler2D spectrum;
uniform float tileLength;
uniform float amplitude;
uniform bool flatSurface;
out vec3 direction;
out vec2 surfaceXY;
void main() {
    vec4 p = gl_Vertex;
    surfaceXY = p.xy;
    if (!flatSurface) p.z += amplitude * textureLod(spectrum, surfaceXY / tileLength, 0.).r;
    direction = p.xyz - gl_ModelViewMatrixInverse[3].xyz;
    gl_Position = gl_ModelViewProjectionMatrix * p;
}
