#include <osg/PolygonMode>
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
struct Controls : osgGA::GUIEventHandler {
    float speed = 2.4f, amplitude = .065f, strength = .085f, elevation = .45f;
    bool panel = true, wire = false, pause = false;
    bool handle(const osgGA::GUIEventAdapter& e, osgGA::GUIActionAdapter&) override {
        using Event = osgGA::GUIEventAdapter;
        switch (e.getEventType()) {
        case Event::FRAME:
            if (!panel) break;
            ImGui::SetNextWindowPos({16,16}, ImGuiCond_FirstUseEver);
            if (ImGui::Begin("FBM 河流    F1 显示 / 隐藏", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::PushItemWidth(200);
                ImGui::SliderFloat("流速", &speed, -6, 6, "%.2f m/s");
                ImGui::SliderFloat("几何波幅", &amplitude, 0, .2f, "%.3f m");
                ImGui::SliderFloat("波纹强度", &strength, 0, .25f);
                ImGui::SliderAngle("太阳高度", &elevation, 0, 80);
                ImGui::Checkbox("网格线框", &wire);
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

osg::Shader* loadShader(osg::Shader::Type type, const char* name) {
    auto path = std::filesystem::path(__FILE__).parent_path() / "shaders" / name;
    std::ifstream file(path);
    if (!file) throw std::runtime_error(path.string());
    return new osg::Shader(type, std::string(std::istreambuf_iterator<char>(file), {}));
}

osg::Geometry* riverMesh() {
    constexpr unsigned rows = 2400, cols = 96, stride = cols + 1;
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
            float x = .25f*j - 12.f;
            auto p = center + right*x;
            float bank = std::max(0.f,std::abs(x)-8.f);
            points->push_back({p.x(),p.y(),bank*(.32f+.08f*std::sin(.35f*distance+x))});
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
    mesh->setInitialBound(osg::BoundingBox(-54,-312,-.25f,54,312,2));
    return mesh;
}
}

int main() {
    osgViewer::GuiViewer viewer;
    viewer.getImGuiHandler()->setFont("C:/Windows/Fonts/simhei.ttf");
    ImGui::GetIO().IniFilename = nullptr;
    viewer.setThreadingModel(osgViewer::Viewer::SingleThreaded);
    viewer.setUpViewInWindow(40,40,1280,720);
    auto camera = viewer.getCamera();
    camera->setClearColor({.15f,.21f,.23f,1});
    auto ui = new Controls;
    viewer.addEventHandler(ui);
    auto river = new osg::Geode;
    river->addDrawable(riverMesh());
    auto state = river->getOrCreateStateSet();
    auto program = new osg::Program;
    program->addShader(loadShader(osg::Shader::VERTEX,"river.vert"));
    program->addShader(loadShader(osg::Shader::FRAGMENT,"river.frag"));
    state->setAttributeAndModes(program);
    auto waves = state->getOrCreateUniform("waves", osg::Uniform::FLOAT_VEC4);
    auto mode = new osg::PolygonMode;
    state->setAttributeAndModes(mode);
    viewer.setSceneData(river);
    auto manip = new osgGA::TrackballManipulator;
    manip->setHomePosition({0,-138,128},{0,0,0},{0,0,1},false);
    manip->setMinimumDistance(.1);
    viewer.setCameraManipulator(manip);
    viewer.realize();
    if (!viewer.isRealized()) return 1;
    auto timer = osg::Timer::instance();
    auto last = timer->tick();
    double travel = 0;
    while (!viewer.done()) {
        auto now = timer->tick();
        if (!ui->pause) travel += ui->speed * std::min(.1,timer->delta_s(last,now));
        last = now;
        mode->setMode(osg::PolygonMode::FRONT_AND_BACK,ui->wire ? osg::PolygonMode::LINE : osg::PolygonMode::FILL);
        waves->set(osg::Vec4(float(travel),ui->amplitude,ui->strength,ui->elevation));
        viewer.frame();
    }
    return 0;
}

