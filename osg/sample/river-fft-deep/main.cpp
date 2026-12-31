#include "../FftWaves.h"
#include <osg/PolygonMode>
#include <osg/Multisample>
#include <osg/DisplaySettings>
#include <osg/Group>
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
struct Capture : osg::Camera::DrawCallback {
    mutable osg::ref_ptr<osg::Image> image = new osg::Image;
    void operator()(osg::RenderInfo& info) const override {
        auto vp = info.getCurrentCamera()->getViewport();
        image->readPixels(0,0,vp->width(),vp->height(),GL_RGB,GL_UNSIGNED_BYTE,1);
    }
};

struct Controls : osgGA::GUIEventHandler {
    static constexpr float reference = .065f;
    static constexpr float maxAmplitude = .2f;
    WaveControls wave{reference};
    float speed = 2.4f, elevation = .45f;
    int view = 0, surfaceMode = 1;
    float visibility = 16.f;
    bool panel = true, wire = false, pause = false, msaa = true;
    bool handle(const osgGA::GUIEventAdapter& e, osgGA::GUIActionAdapter&) override {
        using Event = osgGA::GUIEventAdapter;
        switch (e.getEventType()) {
        case Event::FRAME:
            if (!panel) break;
            ImGui::SetNextWindowPos({16,16}, ImGuiCond_FirstUseEver);
            if (ImGui::Begin("FFT 深水河流    F1 显示 / 隐藏", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::PushItemWidth(200);
                if (ImGui::Button("水面上方  1")) view = 1;
                ImGui::SameLine();
                if (ImGui::Button("潜入水下  2")) view = 2;
                ImGui::SameLine();
                if (ImGui::Button("仰看水面  3")) view = 3;
                if (ImGui::Button("水线视角  4")) view = 4;
                ImGui::RadioButton("平面 FFT", &surfaceMode, 0);
                ImGui::SameLine();
                ImGui::RadioButton("几何 FFT", &surfaceMode, 1);
                ImGui::TextDisabled("%s", surfaceMode ? "水面 307,200 三角形 · 顶点起伏" : "水面 4,800 三角形 · 仅法线起伏");
                ImGui::SliderFloat("水下能见度", &visibility, 3, 40, "%.1f m");
                ImGui::SliderFloat("流速", &speed, -6, 6, "%.2f m/s");
                ImGui::SliderFloat("波幅", &wave.amplitude, 0, maxAmplitude, "%.3f m", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat("风力", &wave.wind, 0, 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderAngle("太阳高度", &elevation, 0, 80);
                ImGui::Checkbox("开启抗锯齿 (4x MSAA)", &msaa);
                ImGui::Checkbox("网格线框", &wire);
                ImGui::SameLine();
                ImGui::Checkbox("暂停", &pause);
                ImGui::TextDisabled("左键旋转    中键平移    右键缩放    空格复位");
                ImGui::PopItemWidth();
            }
            ImGui::End();
            break;
        case Event::KEYDOWN:
            if (e.getKey() >= '1' && e.getKey() <= '4') view = e.getKey() - '0';
            if (e.getKey() == Event::KEY_F1) panel = !panel;
            break;
        default: break;
        }
        return false;
    }
};

std::string shaderSource(const char* name) {
    auto path = std::filesystem::path(__FILE__).parent_path() / "shaders" / name;
    std::ifstream file(path);
    if (!file) throw std::runtime_error(path.string());
    return std::string(std::istreambuf_iterator<char>(file), {});
}

osg::Shader* loadShader(osg::Shader::Type type, const char* name) {
    auto source = shaderSource(name);
    const std::string include = R"(#include "waves.glsl")";
    auto offset = source.find(include);
    if (offset != std::string::npos) source.replace(offset, include.size(), shaderSource("waves.glsl"));
    return new osg::Shader(type, source);
}

enum class Mesh { Bed, Flat, Waves };

osg::Geometry* riverMesh(Mesh kind) {
    const bool bed = kind == Mesh::Bed;
    const bool flat = kind == Mesh::Flat;
    const unsigned rows = 2400, cols = bed ? 96 : (flat ? 1 : 64), stride = cols + 1;
    auto points = new osg::Vec3Array;
    auto flow = new osg::Vec4Array;
    auto indices = new osg::DrawElementsUInt(GL_TRIANGLES);
    float distance = 0;
    osg::Vec2 previous;
    for (unsigned i=0; i<=rows; ++i) {
        float y = .25f*i - 300.f;
        osg::Vec2 center(32*std::sin(.039f*y)+6*std::sin(.068f*y), y);
        float dx = 32*.039f*std::cos(.039f*y)+6*.068f*std::cos(.068f*y);
        osg::Vec2 right(1,-dx);
        right.normalize();
        if (i) distance += (center-previous).length();
        previous = center;
        for (unsigned j=0; j<=cols; ++j) {
            float x = (flat ? 16.f : .25f)*j - (bed ? 12.f : 8.f);
            auto p = center + right*x;
            float bank = std::max(0.f,std::abs(x)-8.f);
            float z = bank*(.32f+.08f*std::sin(.35f*distance+x));
            if (bed && std::abs(x)<8.f) {
                float u = x/8.f;
                float depth = 6.f + .55f*std::sin(.12f*distance) + .22f*std::sin(1.8f*x+.41f*distance);
                z = -depth*(1.f-u*u);
            }
            points->push_back({p.x(),p.y(),z});
            // Cross-stream offset, centreline arc length and local right vector.
            flow->push_back({x,distance,right.x(),right.y()});
            if (i==rows || j==cols) continue;
            unsigned k = i*stride+j;
            for (auto id : {k,k+1,k+stride,k+stride,k+1,k+stride+1}) indices->push_back(id);
        }
    }
    auto mesh = new osg::Geometry;
    mesh->setUseDisplayList(false);
    mesh->setUseVertexBufferObjects(true);
    mesh->setVertexArray(points);
    mesh->setTexCoordArray(0,flow);
    mesh->addPrimitiveSet(indices);
    mesh->setInitialBound(osg::BoundingBox(-54,-312,-7.f,54,312,2));
    auto state = mesh->getOrCreateStateSet();
    state->addUniform(new osg::Uniform("bed", bed));
    state->addUniform(new osg::Uniform("flatSurface", flat));
    return mesh;
}
}

int main(int argc, char** argv) {
    osg::ArgumentParser args(&argc,argv);
    bool check = args.read("--check-modes");
    osg::DisplaySettings::instance()->setNumMultiSamples(4);
    osgViewer::GuiViewer viewer;
    viewer.getImGuiHandler()->setFont("C:/Windows/Fonts/simhei.ttf");
    ImGui::GetIO().IniFilename = nullptr;
    viewer.setThreadingModel(osgViewer::Viewer::SingleThreaded);
    viewer.setUpViewInWindow(40,40,1280,720);
    auto camera = viewer.getCamera();
    // Keep nearby crests in front of the near plane when crossing the surface.
    camera->setNearFarRatio(0.00002);
    camera->setClearColor({.15f,.21f,.23f,1});
    auto ui = new Controls;
    args.read("--wind", ui->wave.wind);
    args.read("--amplitude", ui->wave.amplitude);
    ui->wave.wind = std::clamp(ui->wave.wind, 0.f, 100.f);
    ui->wave.amplitude = std::clamp(ui->wave.amplitude, 0.f, Controls::maxAmplitude);
    std::string path;
    bool capture = args.read("--capture",path);
    args.read("--view",ui->view);
    ui->panel = !check && !capture;
    ui->pause = capture;
    osg::ref_ptr<Capture> shot = new Capture;
    if (capture) camera->addFinalDrawCallback(shot);
    viewer.addEventHandler(ui);
    auto river = new osg::Geode;
    river->addDrawable(riverMesh(Mesh::Bed));
    osg::ref_ptr<osg::Geometry> surfaces[] = {riverMesh(Mesh::Flat), riverMesh(Mesh::Waves)};
    river->addDrawable(surfaces[ui->surfaceMode].get());
    auto state = river->getOrCreateStateSet();
    auto program = new osg::Program;
    program->addShader(loadShader(osg::Shader::VERTEX,"river.vert"));
    program->addShader(loadShader(osg::Shader::FRAGMENT,"river.frag"));
    state->setAttributeAndModes(program);
    auto waves = state->getOrCreateUniform("waves", osg::Uniform::FLOAT_VEC4);
    auto whitecaps = state->getOrCreateUniform("whitecaps", osg::Uniform::FLOAT);
    FftWaves fft(*state, 32.f, 3.2f);
    state->setMode(GL_CULL_FACE,osg::StateAttribute::OFF);
    auto visibility = state->getOrCreateUniform("visibility",osg::Uniform::FLOAT);
    auto mode = new osg::PolygonMode;
    state->setAttributeAndModes(mode);
    viewer.setSceneData(river);
    auto manip = new osgGA::TrackballManipulator;
    manip->setHomePosition({-26,-17,14},{0,0,0},{0,0,1},false);
    manip->setMinimumDistance(.1);
    viewer.setCameraManipulator(manip);
    viewer.realize();
    if (!viewer.isRealized()) return 1;
    auto timer = osg::Timer::instance();
    auto last = timer->tick();
    double travel = 0, elapsed = 0;
    int frame = 0;
    while (!viewer.done()) {
        if (check) {
            if (frame == 8) return 0;
            ui->view = frame / 2 + 1;
            ui->surfaceMode = frame++ % 2;
        }
        auto now = timer->tick();
        if (!ui->pause) {
            double dt = std::min(.1,timer->delta_s(last,now));
            travel += ui->speed * dt;
            elapsed += dt;
        }
        last = now;
        auto surface = surfaces[ui->surfaceMode].get();
        if (river->getDrawable(1) != surface) river->setDrawable(1, surface);
        state->setMode(GL_MULTISAMPLE_ARB,ui->msaa ? osg::StateAttribute::ON : osg::StateAttribute::OFF);
        mode->setMode(osg::PolygonMode::FRONT_AND_BACK,ui->wire ? osg::PolygonMode::LINE : osg::PolygonMode::FILL);
        waves->set(osg::Vec4(float(travel),ui->wave.amplitude,.085f*ui->wave.ripple(Controls::reference),ui->elevation));
        whitecaps->set(ui->wave.foam(Controls::reference));
        fft.update(elapsed, ui->wave.windFactor());
        visibility->set(ui->visibility);
        switch (ui->view) {
        case 1: manip->home(0.0); break;
        case 2: manip->setTransformation({-5,-3,-2.8},{3,1.8,-3.65},{0,0,1}); break;
        case 4: manip->setTransformation({-5,-3,.015},{3,1.8,0},{0,0,1}); break;
        case 3: manip->setTransformation({0,0,-4.5},{2,1,0},{0,0,1}); break;
        }
        ui->view = 0;
        viewer.frame();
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
