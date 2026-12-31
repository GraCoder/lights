#version 330 compatibility
out vec3 direction;
flat out vec3 eye;
out vec2 uv;
void main() {
    uv = gl_Vertex.xy*.5+.5;
    vec4 view = gl_ProjectionMatrixInverse * vec4(gl_Vertex.xy, -1., 1.);
    direction = mat3(gl_ModelViewMatrixInverse) * view.xyz;
    eye = gl_ModelViewMatrixInverse[3].xyz;
    gl_Position = vec4(gl_Vertex.xy, 1., 1.);
}
