#version 330 compatibility

// x 流动距离 (m)，y 几何波幅 (m)，z 细波强度，w 太阳高度角 (rad)
uniform vec4 waves;
uniform bool bed;
uniform bool flatSurface;

out vec3 position;
out vec4 channel;   // xy 横向偏移和中心线弧长 (m)，zw 河道向右的单位向量
out vec3 direction; // 相机指向顶点，保留长度
out vec2 slope;     // 沿河道横向和纵向的高度偏导

#include "waves.glsl"

void main() {
    channel = gl_MultiTexCoord0;
    vec4 vertex = gl_Vertex;
    slope = vec2(0.);
    if (!bed && !flatSurface) {
        vec2 uv = channel.xy - vec2(0, waves.x);
        vec3 wave = surfaceWave(uv, waves.x, waves.y);
        vertex.z += wave.x;
        slope = wave.yz;
    }
    position = vertex.xyz;
    direction = position - gl_ModelViewMatrixInverse[3].xyz;
    gl_Position = gl_ModelViewProjectionMatrix * vertex;
}
