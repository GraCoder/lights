#version 450

layout(binding = 0) uniform MVP
{
  vec4 eye;
  mat4 proj;
  mat4 view;
} mvp;

layout(location = 0) in vec3 attr_pos;
layout(location = 1) in vec3 attr_norm;
layout(location = 2) in vec2 attr_uv;

layout(location = 0) out vec3 vp_pos;
layout(location = 1) out vec3 vp_norm;
layout(location = 2) out vec2 vp_uv;
layout(location = 3) out vec3 vp_suv; 

layout(set = 3, binding = 0) uniform ShadowMatrix{
  // xyz：从场景指向方向光源的单位方向；w 是 PCF/VSM 的过滤模式开关。
  vec4 light;

  // 方向光相机的正交投影矩阵。本 Shader 不单独读取。
  mat4 proj;

  // 世界空间到方向光观察空间的 View 矩阵。本 Shader 不单独读取。
  mat4 view;

  // proj * view，将世界坐标转换到光源裁剪空间。
  mat4 mvp;

  // 算法专用参数。本顶点 Shader 不读取；PCF 与 VSM 的具体含义见各自 frag。
  vec4 options;
} shadow_matrix;


layout(push_constant) uniform Transform
{
  mat4 m;
}
transform;

void main(void)
{
  vec4 pos = transform.m * vec4(attr_pos, 1.0);
  gl_Position = mvp.proj * mvp.view * pos;

  {
    vec4 suv = shadow_matrix.mvp * pos;
    suv /= suv.w;
    vp_suv = suv.xyz;
  }

  vp_uv = attr_uv;
  vp_pos = pos.xyz / pos.w;
  
  vec4 norm = transform.m * vec4(attr_norm, 0);
  vp_norm = norm.xyz;
}
