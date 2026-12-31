#include "VCloudNode.h"
#include <osgViewer/GuiViewer>
#include <osgViewer/ImGuiHandler>
#include <osgViewer/imgui/imgui.h>
#include <osgViewer/ViewerEventHandlers>
#include <algorithm>
#include <cmath>
#include <set>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>
#include <osg/GLExtensions>

namespace {
class Controls : public osgGA::GUIEventHandler {
public:
    Controls() { selectCloud(0); }
    int cloudType = 0;
    float yaw = 0, pitch = .28f, coverage, elevation = .32f;
    int quality = 96;
    bool paused = false;
    bool panel = true;
    bool temporal = true;
    float speed = .65f, windSpeed = 34.2f, base, thickness, extinction;
    osg::Vec3d eye{0, 0, .12}; // km

    void selectCloud(int index) {
        cloudType = index;
        const auto& p = presets[index];
        coverage = p.coverage;
        base = p.base;
        thickness = p.thickness;
        extinction = p.extinction;
    }

    int intervals() const {
        const auto& p = presets[cloudType];
        return std::clamp(int(std::ceil(quality*p.defaultSteps/96.f)),p.minSteps,p.maxSteps);
    }

    CloudFrame frame(float distance) const {
        osg::Vec3 direction(11,3,0);
        direction.normalize();
        return {presets[cloudType].id, {base,thickness,extinction}, coverage,elevation,
                intervals(), direction*distance, temporal};
    }

    void reset() {
        eye.set(0,0,.12);
        selectCloud(0);
        yaw = 0; pitch = .28f; elevation = .32f;
        speed = .65f; windSpeed = 34.2f; quality = 96; paused = false;
    }

    void drawPanel() {
        if (!panel) return;
        ImGui::SetNextWindowPos({16,16}, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({350, 0}, ImGuiCond_Always);
        ImGui::SetNextWindowSizeConstraints({300, 80}, {420, std::max(100.f, ImGui::GetIO().DisplaySize.y-32)});
        ImGui::SetNextWindowBgAlpha(.91f);
        if (ImGui::Begin("体积云    F1 显示 / 隐藏", nullptr, ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::PushItemWidth(210);
            if (ImGui::BeginCombo("云类型", presets[cloudType].label)) {
                for (int i=0; i<int(std::size(presets)); ++i) {
                    if (ImGui::Selectable(presets[i].label, i==cloudType)) selectCloud(i);
                    if (i==cloudType) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            const char* zone = eye.z()<base ? "云层下方" : eye.z()>base+thickness ? "云层上方" : "云层内部";
            ImGui::TextColored({.52f,.84f,1.f,1.f}, "%s    高度 %.0f m", zone, eye.z()*1000.);
            ImGui::Text("云底 %.0f m    云顶 %.0f m", base*1000., (base+thickness)*1000.);
            ImGui::Separator();
            ImGui::SliderFloat("云量", &coverage, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat("云底高度", &base, .1f, 12, "%.2f km", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat("云层厚度", &thickness, .2f, 10, "%.2f km", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat("消光系数", &extinction, .1f, 15, "%.1f / km", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderAngle("太阳高度", &elevation, 1, 86, "%.1f deg", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat("风速", &windSpeed, 0, 120, "%.1f m/s", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderInt("采样质量", &quality, 24, 160, "%d", ImGuiSliderFlags_AlwaysClamp);
            ImGui::Text("主射线区间预算 %d", intervals());
            ImGui::SliderFloat("飞行速度", &speed, .05f, 3, "%.2f km/s", ImGuiSliderFlags_AlwaysClamp);
            ImGui::Checkbox("75% 分辨率 + 时域滤波", &temporal);
            ImGui::Checkbox("暂停风场", &paused);
            ImGui::SameLine();
            if (ImGui::Button("恢复默认")) reset();
            ImGui::Separator();
            ImGui::TextDisabled("WASD 移动    E / C 升降");
            ImGui::TextDisabled("Shift 加速    拖动旋转视角");
            ImGui::PopItemWidth();
        }
        ImGui::End();
    }

    void update(osg::Camera& camera, double dt) {
        const osg::Vec3d right(std::cos(yaw), -std::sin(yaw), 0);
        const osg::Vec3d forward(-right.y()*std::cos(pitch), right.x()*std::cos(pitch), std::sin(pitch));
        const osg::Vec3d vertical(0, 0, 1);
        auto held = [&](int key) { return int(keys.count(key)); };
        auto move = forward*(held('w')-held('s')) + right*(held('d')-held('a'))
                  + vertical*(held('e')-held('c'));
        if (move.normalize() > 0) eye += move * (dt * speed * (fast ? 3.0/.65 : 1.));
        eye.z() = std::max(.002, eye.z());
        camera.setViewMatrixAsLookAt(eye, eye+forward, right^forward);
    }

    bool handle(const osgGA::GUIEventAdapter& e, osgGA::GUIActionAdapter&) override {
        using Event = osgGA::GUIEventAdapter;
        switch (e.getEventType()) {
        case Event::FRAME:
            drawPanel();
            return false;
        case Event::PUSH:
            looking = !ImGui::GetIO().WantCaptureMouse;
            if (!looking) return false;
            [[fallthrough]];
        case Event::DRAG:
            if (!looking) return false;
            if (e.getEventType() == Event::DRAG) {
                yaw -= (e.getXnormalized() - x) * .85f;
                pitch = std::clamp(pitch - (e.getYnormalized() - y) * .55f, -1.5707963f, 1.5707963f);
            }
            x = e.getXnormalized();
            y = e.getYnormalized();
            return true;
        case Event::KEYUP:
        case Event::KEYDOWN: {
            if (e.getEventType()==Event::KEYDOWN && e.getKey()==Event::KEY_F1) {
                panel = !panel;
                return true;
            }
            if (e.getEventType()==Event::KEYDOWN && ImGui::GetIO().WantCaptureKeyboard) return false;
            fast = (e.getModKeyMask() & Event::MODKEY_SHIFT) != 0;
            int key = e.getUnmodifiedKey();
            if (!key) key = e.getKey();
            if (key >= 'A' && key <= 'Z') key += 'a'-'A';
            if (key=='w' || key=='s' || key=='a' || key=='d' || key=='e' || key=='c') {
                if (e.getEventType()==Event::KEYDOWN) keys.insert(key);
                else keys.erase(key);
                return true;
            }
            if (e.getEventType()==Event::KEYUP) return false;
            if (key >= '1' && key < '1'+int(std::size(presets))) {
                selectCloud(key-'1');
                return true;
            }
            switch (e.getKey()) {
            case Event::KEY_Left: coverage = std::max(0.f, coverage - .04f); break;
            case Event::KEY_Right: coverage = std::min(1.f, coverage + .04f); break;
            case Event::KEY_Down: elevation = std::max(.015f, elevation - .04f); break;
            case Event::KEY_Up: elevation = std::min(1.5f, elevation + .04f); break;
            case ' ': paused = !paused; break;
            case 'q': quality = quality == 96 ? 160 : (quality == 160 ? 56 : 96); break;
            case 'r': reset(); break;
            default: return false;
            }
            return true;
        }
        default: return false;
        }
    }
private:
    std::set<int> keys;
    bool fast = false;
    bool looking = false;
    float x = 0, y = 0;
};

// Benchmark only. Synchronize after drawing so swap/presentation is excluded.
struct DrawTimer : osg::Camera::DrawCallback {
    mutable GLuint id = 0;
    mutable double ms = 0;
    void operator()(osg::RenderInfo& info) const override {
        auto gl = osg::GLExtensions::Get(info.getContextID(), true);
        if (!gl->glGetQueryObjectui64v) return;
        constexpr GLenum elapsed = 0x88BF; // GL_TIME_ELAPSED
        if (!id) {
            gl->glGenQueries(1, &id);
            gl->glBeginQuery(elapsed, id);
        } else {
            gl->glEndQuery(elapsed);
            GLuint64 ns = 0;
            gl->glGetQueryObjectui64v(id, GL_QUERY_RESULT, &ns);
            gl->glDeleteQueries(1, &id);
            id = 0;
            ms = double(ns)*1e-6;
        }
    }
};

struct Capture : osg::Camera::DrawCallback {
    mutable osg::ref_ptr<osg::Image> image = new osg::Image;
    void operator()(osg::RenderInfo& info) const override {
        auto vp = info.getCurrentCamera()->getViewport();
        image->readPixels(0, 0, vp->width(), vp->height(), GL_RGB, GL_UNSIGNED_BYTE);
    }
};
}

int main(int argc, char** argv) {
    osg::ArgumentParser args(&argc, argv);
    std::string path;
    bool capture = args.read("--capture", path);
    int sequence = 1;
    args.read("--frames",sequence);
    if (sequence<1 || (sequence>1 && !capture)) return 1;
    bool benchmark = args.read("--benchmark");
    bool checkModes = args.read("--check-modes");
    bool moving = args.read("--motion");
    bool windOnly = args.read("--wind-only");
    bool turnOnly = args.read("--turn-only");
    // Fixed heading and frozen wind isolate sampling changes under translation.
    float forwardSpeed = 0;
    bool forwardTest = args.read("--forward", forwardSpeed);
    if (int(moving)+int(forwardTest)+int(windOnly)+int(turnOnly)>1 ||
        ((windOnly || turnOnly || forwardTest) && !capture)) return 1;
    osgViewer::GuiViewer viewer;
    viewer.getImGuiHandler()->setFont("C:/Windows/Fonts/simhei.ttf");
    ImGui::GetIO().IniFilename = nullptr;
    viewer.setThreadingModel(osgViewer::Viewer::SingleThreaded);
    int width=1280, height=720;
    args.read("--size",width,height);
    if (width<1 || height<1) return 1;
    viewer.setUpViewInWindow(40, 40, width, height);
    auto camera = viewer.getCamera();
    camera->setComputeNearFarMode(osg::CullSettings::DO_NOT_COMPUTE_NEAR_FAR);
    camera->setProjectionMatrixAsPerspective(57.62, double(width)/height, .001, 150.);
    osg::ref_ptr<Controls> controls = new Controls;
    controls->temporal = !args.read("--native");
    std::string type;
    if (args.read("--type", type)) {
        auto found = std::find_if(std::begin(presets), std::end(presets),
                                  [&](const CloudPreset& p) { return type == p.id; });
        if (found == std::end(presets)) {
            std::cerr << "Unknown cloud type: " << type << std::endl;
            return 1;
        }
        controls->selectCloud(int(found-std::begin(presets)));
    }
    controls->panel = (!capture && !benchmark && !checkModes) || args.read("--show-ui");
    args.read("--coverage", controls->coverage);
    args.read("--quality", controls->quality);
    controls->quality = std::clamp(controls->quality,24,160);
    args.read("--sun", controls->elevation);
    controls->elevation = std::clamp(controls->elevation,.015f,1.5f);
    args.read("--yaw", controls->yaw);
    args.read("--pitch", controls->pitch);
    args.read("--eye", controls->eye.x(), controls->eye.y(), controls->eye.z());
    viewer.addEventHandler(controls);
    auto stats = new osgViewer::StatsHandler;
    stats->setKeyEventTogglesOnScreenStats(osgGA::GUIEventAdapter::KEY_F3);
    viewer.addEventHandler(stats);
    auto sky = new VCloudNode;
    viewer.setSceneData(sky);
    osg::ref_ptr<Capture> shot;
    if (capture) shot = new Capture;
    if (!camera->getGraphicsContext()) return 1;
    viewer.realize();
    if (!viewer.isRealized()) return 1;
    if (checkModes) {
        shot = new Capture;
        controls->update(*camera,0.);
        sky->update(*camera,controls->frame(0));
        viewer.frame();
        camera->addFinalDrawCallback(shot);
        for (int i=0; i<int(std::size(presets)); ++i) {
            controls->selectCloud(i);
            std::vector<unsigned char> reference[2];
            for (bool temporal : {false,true,false,true}) {
                controls->temporal = temporal;
                sky->update(*camera,controls->frame(0));
                viewer.frame();
                if (viewer.done() || !shot->image->valid()) return 1;
                auto data = shot->image->data();
                auto size = shot->image->getTotalSizeInBytes();
                auto& pixels = reference[temporal];
                if (pixels.empty()) pixels.assign(data,data+size);
                else if (pixels.size()!=size || !std::equal(pixels.begin(),pixels.end(),data)) {
                    std::cerr << "Unstable mode switch for " << presets[i].id << std::endl;
                    return 2;
                }
            }
        }
        return 0;
    }
    if (benchmark) {
        auto viewport = camera->getViewport();
        std::cout << viewport->width() << "x" << viewport->height()
                  << (controls->temporal ? " temporal" : " native")
                  << (moving ? " moving" : " static") << std::endl;
        auto timer = new DrawTimer;
        sky->firstPass()->addPreDrawCallback(timer);
        camera->addPostDrawCallback(timer);
        const auto initialEye = controls->eye;
        const float initialYaw = controls->yaw;
        for (int i=0; i<int(std::size(presets)); ++i) {
            controls->selectCloud(i);
            std::vector<double> times;
            for (int frame=-12; frame<80; ++frame) {
                float t = moving ? (frame+12)/60.f : 0.f;
                controls->eye = initialEye + osg::Vec3d(.5*t,.25*t,.3*t);
                controls->yaw = initialYaw + .35f*t;
                controls->update(*camera,0.);
                sky->update(*camera,controls->frame(.001f*controls->windSpeed*t));
                viewer.frame();
                if (viewer.done()) return 1;
                if (frame>=0) times.push_back(timer->ms);
            }
            std::sort(times.begin(),times.end());
            if (times[40]<=0) { std::cerr << "GPU timer unavailable" << std::endl; return 1; }
            std::cout << presets[i].id << " GPU median ms " << times[40] << " p95 ms " << times[75] << std::endl;
        }
        return 0;
    }
    std::cout << "F1: panel  Drag: look  WASD: fly  E/C: rise/descend  Shift: fast  Left/Right: coverage  Up/Down: sun  Space: pause wind  Q: quality  R: reset  F3: stats" << std::endl;

    double windDistance = 0;
    auto timer = osg::Timer::instance();
    auto last = timer->tick();
    while (!viewer.done()) {
        auto now = timer->tick();
        double dt = std::min(timer->delta_s(last, now), .1);
        if (!controls->paused && !capture) windDistance += dt * controls->windSpeed * .001;
        last = now;
        controls->update(*camera, dt);
        if (capture) {
            // End a short camera move at the requested pose for reference comparisons.
            const auto endEye = controls->eye;
            const float endYaw = controls->yaw;
            for (int i=(controls->temporal ? 12 : 1); i>0; --i) {
                if (moving || turnOnly) {
                    if (moving) controls->eye = endEye-osg::Vec3d(.5,.25,.3)*(i/60.);
                    controls->yaw = endYaw-.35f*i/60.f;
                    controls->update(*camera,0.);
                }
                sky->update(*camera,controls->frame((moving || windOnly) ? -.001f*controls->windSpeed*i/60.f : 0.f));
                viewer.frame();
            }
            controls->eye = endEye;
            controls->yaw = endYaw;
            controls->update(*camera,0.);
            camera->addFinalDrawCallback(shot);
        }
        sky->update(*camera,controls->frame(float(windDistance)));
        viewer.frame();
        if (!capture) continue;
        std::ofstream file(path, std::ios::binary);
        const auto origin = controls->eye;
        const auto heading = controls->yaw;
        for (int frame=0; frame<sequence; ++frame) {
            if (frame>0) {
                double t = moving ? frame/60. : 0.;
                controls->eye = forwardTest ? origin+osg::Vec3d(0,forwardSpeed*frame/60.,0)
                                            : origin+osg::Vec3d(.5,.25,.3)*t;
                controls->yaw = heading + .35*(turnOnly ? frame/60. : t);
                controls->update(*camera,0.);
                double windTime = windOnly ? frame/60. : t;
                sky->update(*camera,controls->frame(float(.001*controls->windSpeed*windTime)));
                viewer.frame();
                if (viewer.done()) return 1;
            }
            auto img = shot->image.get();
            if (!img->valid()) return 2;
            file << "P6 " << img->s() << ' ' << img->t() << " 255" << char(10);
            for (int y = img->t()-1; y >= 0; --y)
                file.write(reinterpret_cast<const char*>(img->data(0,y)), img->s()*3);
            if (!file) return 3;
        }
        return 0;
    }
    return 0;
}
