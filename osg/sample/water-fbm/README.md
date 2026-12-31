# water-fbm · 程序化水面

![默认视角实机截图](preview.jpg)

与相邻的 volume-cloud 使用相同的 OSG 和 ImGui 分支，要求 OpenGL 3.3 兼容上下文。着色器从源码目录加载，修改后重启示例即可。

## 本机运行

~~~powershell
$build = 'C:/Users/t/dev/0/lights'
& D:/02_SDK/cmake/bin/cmake.exe --build $build --config Release --target water-fbm
$env:PATH = 'D:/04_Dev/osg/0/osg/bin;D:/02_SDK/vcpkg/installed/x64-windows/bin;' + $env:PATH
& "$build/bin/Release/water-fbm.exe"
~~~

## 操作与验证

使用 OSG TrackballManipulator。左键旋转、中键平移、右键或滚轮缩放，空格回到初始位置。F1 隐藏面板。勾选水面线框并调整几何波幅，可以直接观察波峰和栈桥桩的交线变化。取消显示栈桥后只保留水面节点。

![左侧为整体网格，右侧为线框及独立栈桥](mesh.jpg)

默认使用平面 FBM，--dense 启用几何波浪。加 --overview 查看完整边界，--wire 显示线框，--flat 将顶点位移归零，--no-pier 隐藏栈桥。默认使用有限差分，--derivatives 切换屏幕导数。加 --capture frame.ppm --time 2 可在指定动画时间截图。

## 接入场景

createWater() 返回一个独立的 osg::Geode。网格边长 4096 米，1024 × 1024 格，每格两个三角形，局部 Z 轴向上。水面与栈桥是同一 Group 下的两个子节点，使用同一相机和深度缓冲。水面程序和参数只挂在水面节点。没有背景绘制或额外相机。

接入时将水面加入已有场景，保留 main.cpp 中对 waves、elevation、amplitude、irregularity 的初始化和更新，沿用宿主的相机、操作器和背景。可用 MatrixTransform 平移水面或替换为水平湖面三角网。噪声和反射环境使用模型局部坐标。替换网格时应按最大位移扩大包围盒。

water.vert 叠加三组行进波并计算坡度，water.frag 使用 FBM 补充细波法线和菲涅尔反射。GPU 位移参与光栅化和深度测试，CPU 拾取仍使用原始平面。水面不透明，反射来自程序化天空，未采样场景物体。

## 波浪与缩放

波形扰动（--irregularity，默认 0.8）控制波峰弯曲程度，设为 0 恢复直线波峰。顶点位移和法线始终使用同一组行进波。

缩放时网格密度和几何法线保持不变。片元着色器按每个像素覆盖的噪声网格数逐层过滤 FBM 细纹。每层从每像素 0.35 格开始衰减，到 1 格时完全滤除。
