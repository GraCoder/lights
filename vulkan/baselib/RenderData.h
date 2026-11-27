#pragma once

#include "tvec.h"
#include "VulkanTexture.h"

struct MVP {
  tg::vec4 eye;
  tg::mat4 prj;
  tg::mat4 view;
};

struct Transform{
  tg::mat4 m;
};

struct ParallelLight{
  tg::vec4 lightDir;
  tg::vec4 lightColor;
};

struct PointLight{
  tg::vec4 lightPos;
  tg::vec4 lightColor;
};

struct alignas(64) PBRBase {
  float   ao;
  float   metallic;
  float   roughness;
  int     place;
  tg::vec4 albedo;
};

struct Material{
  bool          cull;
  PBRBase       pbrdata;
  std::shared_ptr<VulkanTexture> albedoTex;
};

struct ShadowMatrix {
  // xyz：从场景/表面指向阴影光源的单位方向。
  // w：阴影技术自定义控制量。PCF/VSM 中作为过滤开关；Basic 中未使用。
  tg::vec4 light;

  // 阴影光照相机的投影矩阵。当前方向光阴影使用正交投影。
  tg::mat4 prj;

  // 从世界空间转换到阴影光照相机观察空间的 View 矩阵。
  tg::mat4 view;

  // 光照相机的 View-Projection 组合矩阵，即 prj * view。
  // Basic/PCF/VSM 使用它将世界坐标转换到光源裁剪空间。
  tg::mat4 mvp;

  // 各阴影算法复用的参数，含义不能跨算法解释：
  // PCF: x=固定 receiver bias（世界单位），y=法线偏移缩放系数，
  //      z=一个 Shadow Map texel 对应的世界尺寸，w=未使用。
  // VSM: x=最小方差，y=漏光抑制阈值，z=未使用，w=未使用。
  // Basic: 当前未使用，固定 bias 直接定义在 fragment shader 中。
  tg::vec4 options;
};
