#include "../FftWaves.h"
#include <osg/PolygonMode>
#include <osg/ShapeDrawable>
#include <osgGA/TrackballManipulator>
#include <osg/Geode>
#include <osg/Geometry>
#include <osg/Program>
#include <osgViewer/GuiViewer>
#include <osgViewer/ImGuiHandler>
#include <osgViewer/imgui/imgui.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace {
struct Controls : osgGA::GUIEventHandler {
    static constexpr float reference = .55f;
    static constexpr float maxAmplitude = 2.f;
    WaveControls wave{reference};
    int waterMode = 1;
    bool pause = false, panel = true, pier = true, wire = false;
    float speed = 1, elevation = .16f;


    bool handle(const osgGA::GUIEventAdapter& e, osgGA::GUIActionAdapter&) override {
        using Event = osgGA::GUIEventAdapter;
        switch (e.getEventType()) {
        case Event::FRAME:
            if (!panel) break;
            ImGui::SetNextWindowPos({16,16}, ImGuiCond_FirstUseEver);
            if (ImGui::Begin("FFT 水面    F1 显示 / 隐藏", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::PushItemWidth(200);
                ImGui::RadioButton("平面 FFT", &waterMode, 0);
                ImGui::SameLine();
                ImGui::RadioButton("几何波浪 + FFT", &waterMode, 1);
                ImGui::TextDisabled("%s", waterMode ? "1,050,625 顶点 / 2,097,152 三角形" : "4 顶点 / 2 三角形");
                ImGui::Separator();
                ImGui::SliderFloat("波幅", &wave.amplitude, 0, maxAmplitude, "%.3f m", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat("风力", &wave.wind, 0, 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat("时间倍率", &speed, 0, 5);
                ImGui::SliderAngle("太阳高度", &elevation, 0, 80);
                ImGui::Checkbox("显示栈桥", &pier);
                ImGui::SameLine();
                ImGui::Checkbox("水面线框", &wire);
                ImGui::SameLine();
                ImGui::Checkbox("暂停", &pause);
                ImGui::TextDisabled("左键旋转    中键平移    右键缩放    空格复位");
                ImGui::PopItemWidth();
            }
            ImGui::End();
            break;
        case Event::KEYDOWN:
            if (e.getKey() == Event::KEY_F1) panel = !panel;
            break;
        default: break;
        }
        return false;
    }
};

struct Capture : osg::Camera::DrawCallback {
    mutable osg::ref_ptr<osg::Image> image = new osg::Image;
    void operator()(osg::RenderInfo& info) const override {
        auto vp = info.getCurrentCamera()->getViewport();
        image->readPixels(0,0,vp->width(),vp->height(),GL_RGB,GL_UNSIGNED_BYTE,1);
    }
};

osg::Shader* loadShader(osg::Shader::Type type, const char* name) {
    auto path = std::filesystem::path(__FILE__).parent_path() / "shaders" / name;
    std::ifstream file(path);
    if (!file) throw std::runtime_error(path.string());
    return new osg::Shader(type, std::string(std::istreambuf_iterator<char>(file), {}));
}

osg::Geometry* createMesh(bool dense) {
    constexpr float radius = 512.f;
    const unsigned cells = dense ? 1024 : 1, stride = cells + 1;
    const float spacing = 2 * radius / cells;
    auto vertices = new osg::Vec3Array;
    auto triangles = new osg::DrawElementsUInt(GL_TRIANGLES);
    vertices->reserve(stride * stride);
    triangles->reserve(6 * cells * cells);
    for (unsigned y=0; y<=cells; ++y) {
        for (unsigned x=0; x<=cells; ++x) {
            vertices->push_back({x*spacing-radius, y*spacing-radius, 0});
            if (x==cells || y==cells) continue;
            unsigned i = y*stride + x;
            for (auto index : {i,i+1,i+stride, i+stride,i+1,i+stride+1})
                triangles->push_back(index);
        }
    }
    auto mesh = new osg::Geometry;
    mesh->setUseDisplayList(false);
    mesh->setUseVertexBufferObjects(true);
    mesh->setVertexArray(vertices);
    mesh->addPrimitiveSet(triangles);
    // Include the maximum vertex displacement in OSG's CPU culling bounds.
    if (dense) mesh->setInitialBound(osg::BoundingBox(-radius,-radius,-5,radius,radius,5));
    return mesh;
}

osg::Geode* createWater() {
    auto node = new osg::Geode;
    node->addDrawable(createMesh(false));
    auto program = new osg::Program;
    program->addShader(loadShader(osg::Shader::VERTEX,"water.vert"));
    program->addShader(loadShader(osg::Shader::FRAGMENT,"water.frag"));
    node->getOrCreateStateSet()->setAttributeAndModes(program);
    return node;
}

// Ordinary opaque geometry crossing the waterline, with no water shader state.
osg::Geode* createPier() {
    auto node = new osg::Geode;
    auto box = [node](float x,float y,float z,float w,float d,float h,osg::Vec4 color) {
        auto shape = new osg::ShapeDrawable(new osg::Box({x,y,z},w,d,h));
        shape->setColor(color);
        node->addDrawable(shape);
    };
    for (int i=0; i<60; ++i)
        box(-11,-39+i*.8f,1.7f,5,.77f,.32f,{.68f,.46f,.28f,1});
    for (float x : {-13.3f,-8.7f}) {
        box(x,-15,1.3f,.4f,48,.5f,{.34f,.22f,.15f,1});
        for (int y=-39; y<=9; y+=6) {
            box(x,y,-.5f,.55f,.55f,7,{.46f,.32f,.22f,1});
            box(x,y,3,.6f,.6f,.18f,{.93f,.87f,.7f,1});
        }
    }
    return node;
}
}

int main(int argc, char** argv) {
    osg::ArgumentParser args(&argc, argv);
    std::string path;
    bool capture = args.read("--capture", path);
    bool checkModes = args.read("--check-modes");
    osgViewer::GuiViewer viewer;
    viewer.getImGuiHandler()->setFont("C:/Windows/Fonts/simhei.ttf");
    ImGui::GetIO().IniFilename = nullptr;
    viewer.setThreadingModel(osgViewer::Viewer::SingleThreaded);
    viewer.setUpViewInWindow(40,40,1280,720);
    auto camera = viewer.getCamera();
    camera->setClearColor({.62f,.76f,.88f,1});
    auto ui = new Controls;
    args.read("--wind", ui->wave.wind);
    args.read("--amplitude", ui->wave.amplitude);
    ui->wave.wind = std::clamp(ui->wave.wind, 0.f, 100.f);
    ui->wave.amplitude = std::clamp(ui->wave.amplitude, 0.f, Controls::maxAmplitude);
    ui->panel = !capture && !checkModes;
    ui->waterMode = !checkModes && !args.read("--flat");
    ui->wire = args.read("--wire");
    ui->pier = !args.read("--no-pier");
    args.read("--sun", ui->elevation);
    viewer.addEventHandler(ui);

    auto scene = new osg::Group;
    auto water = createWater();
    osg::ref_ptr<osg::Drawable> plane = water->getDrawable(0), grid;
    auto pier = createPier();
    scene->addChild(water);
    scene->addChild(pier);
    auto state = water->getOrCreateStateSet();
    auto whitecaps = state->getOrCreateUniform("whitecaps", osg::Uniform::FLOAT);
    FftWaves fft(*state, 128.f, 9.f);
    auto strength = state->getOrCreateUniform("strength", osg::Uniform::FLOAT);
    auto sun = state->getOrCreateUniform("elevation", osg::Uniform::FLOAT);
    auto flat = state->getOrCreateUniform("flatSurface", osg::Uniform::BOOL);
    auto amplitude = state->getOrCreateUniform("amplitude", osg::Uniform::FLOAT);
    auto mode = new osg::PolygonMode;
    state->setAttributeAndModes(mode);
    viewer.setSceneData(scene);
    auto manip = new osgGA::TrackballManipulator;
    manip->setHomePosition({0,-54,12},{0,0,0},{0,0,1},false);
    if (args.read("--overview")) manip->setHomePosition({1050,-1900,1800},{0,0,0},{0,0,1},false);
    manip->setMinimumDistance(.01);
    viewer.setCameraManipulator(manip);
    viewer.realize();
    if (!viewer.isRealized()) return 1;
    osg::ref_ptr<Capture> shot = new Capture;
    if (capture || checkModes) camera->addFinalDrawCallback(shot);
    osg::ref_ptr<osg::Image> reference;
    auto timer = osg::Timer::instance();
    auto last = timer->tick();
    double time = 0;
    args.read("--time", time);
    while (!viewer.done()) {
        auto now = timer->tick();
        if (!capture && !checkModes && !ui->pause) time += ui->speed * std::min(.1, timer->delta_s(last,now));
        last = now;
        pier->setNodeMask(ui->pier ? ~0u : 0u);
        mode->setMode(osg::PolygonMode::FRONT_AND_BACK, ui->wire ? osg::PolygonMode::LINE : osg::PolygonMode::FILL);
        if (ui->waterMode && !grid) grid = createMesh(true);
        auto selected = ui->waterMode ? grid.get() : plane.get();
        if (water->getDrawable(0) != selected) water->setDrawable(0, selected);
        flat->set(!ui->waterMode);
        amplitude->set(ui->wave.amplitude);
        whitecaps->set(ui->wave.foam(Controls::reference));
        fft.update(time, ui->wave.windFactor());
        strength->set(ui->wave.ripple(Controls::reference));
        sun->set(ui->elevation);
        viewer.frame();
        if (checkModes) {
            if (!shot->image->valid()) return 2;
            if (!reference) {
                reference = new osg::Image(*shot->image, osg::CopyOp::DEEP_COPY_ALL);
                ui->waterMode = 1;
            } else {
                auto begin = reference->data();
                bool same = std::equal(begin, begin + reference->getTotalSizeInBytes(), shot->image->data());
                if (!ui->waterMode) return same ? 0 : 4;
                if (same) return 5;
                ui->waterMode = 0;
            }
            continue;
        }
        if (capture) {
            auto im = shot->image;
            if (!im->valid()) return 2;
            std::ofstream out(path,std::ios::binary);
            out << "P6 " << im->s() << ' ' << im->t() << " 255" << std::endl;
            for (int y=im->t()-1; y>=0; --y) out.write(reinterpret_cast<char*>(im->data(0,y)),3*im->s());
            return out ? 0 : 3;
        }
    }
    return 0;
}
