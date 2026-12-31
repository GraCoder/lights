#include "VCloudNode.h"
#include <osg/Geometry>
#include <osg/Texture3D>
#include <osg/Depth>
#include <cmath>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

osg::ref_ptr<osg::Texture3D> makeNoise();

namespace {
osg::Shader* shader(osg::Shader::Type type, const char* name) {
    auto path = std::filesystem::path(__FILE__).parent_path() / "shaders" / name;
    std::ifstream stream(path);
    if (!stream) throw std::runtime_error("Missing shader: " + path.string());
    return new osg::Shader(type, std::string(std::istreambuf_iterator<char>(stream), {}));
}

osg::ref_ptr<osg::Program> makeProgram(const char* fragment) {
    osg::ref_ptr<osg::Program> program = new osg::Program;
    program->setName(fragment);
    program->addShader(shader(osg::Shader::VERTEX, "cloud.vert"));
    program->addShader(shader(osg::Shader::FRAGMENT, fragment));
    return program;
}

osg::StateSet* addPass(osg::Group& parent, const char* fragment) {
    auto quad = osg::createTexturedQuadGeometry({-1,-1,0}, {2,0,0}, {0,2,0});
    quad->setCullingActive(false);
    parent.addChild(quad);
    auto state = quad->getOrCreateStateSet();
    if (fragment) state->setAttributeAndModes(makeProgram(fragment));
    state->setMode(GL_DEPTH_TEST, osg::StateAttribute::OFF);
    return state;
}

osg::Camera* makePass(int order) {
    auto camera = new osg::Camera;
    camera->setReferenceFrame(osg::Transform::ABSOLUTE_RF);
    camera->setRenderOrder(osg::Camera::PRE_RENDER, order);
    camera->setRenderTargetImplementation(osg::Camera::FRAME_BUFFER_OBJECT);
    camera->setComputeNearFarMode(osg::CullSettings::DO_NOT_COMPUTE_NEAR_FAR);
    camera->setImplicitBufferAttachmentMask(0,0);
    camera->setCullingActive(false);
    camera->setClearMask(GL_COLOR_BUFFER_BIT);
    camera->setClearColor({0,0,0,0});
    return camera;
}

void bindInput(osg::StateSet* state, int unit, const char* name, osg::Texture* texture) {
    state->setTextureAttribute(unit,texture);
    state->getOrCreateUniform(name,osg::Uniform::SAMPLER_2D)->set(unit);
}
}

void VCloudNode::Pass::syncCamera(const osg::Camera& source) {
    camera->setViewMatrix(source.getViewMatrix());
    camera->setProjectionMatrix(source.getProjectionMatrix());
}

void VCloudNode::Pass::release() {
    camera->setNodeMask(0);
    for (int unit=0; unit<4; ++unit)
        state->removeTextureAttribute(unit,osg::StateAttribute::TEXTURE);
    for (int i=0; i<2; ++i) {
        camera->detach(i ? osg::Camera::COLOR_BUFFER1 : osg::Camera::COLOR_BUFFER0);
        outputs[i] = nullptr;
    }
    camera->dirtyAttachmentMap();
}

void VCloudNode::Pass::resize(int width, int height, bool withMoments) {
    if (!withMoments && outputs[1]) {
        camera->detach(osg::Camera::COLOR_BUFFER1);
        outputs[1] = nullptr;
    }
    camera->setViewport(0,0,width,height);
    for (int i=0; i<(withMoments ? 2 : 1); ++i) {
        auto tex = new osg::Texture2D;
        tex->setTextureSize(width,height);
        tex->setResizeNonPowerOfTwoHint(false);
        tex->setInternalFormat(i ? GL_RG16F : GL_RGBA16F_ARB);
        tex->setSourceFormat(i ? GL_RG : GL_RGBA);
        tex->setSourceType(GL_FLOAT);
        tex->setFilter(osg::Texture::MIN_FILTER,osg::Texture::LINEAR);
        tex->setFilter(osg::Texture::MAG_FILTER,osg::Texture::LINEAR);
        tex->setWrap(osg::Texture::WRAP_S,osg::Texture::CLAMP_TO_EDGE);
        tex->setWrap(osg::Texture::WRAP_T,osg::Texture::CLAMP_TO_EDGE);
        outputs[i] = tex;
        camera->attach(i ? osg::Camera::COLOR_BUFFER1 : osg::Camera::COLOR_BUFFER0,tex);
    }
    camera->dirtyAttachmentMap();
}

VCloudNode::VCloudNode() {
    setCullingActive(false);
    for (Pass* pass : {&march,&history[0],&history[1]}) {
        bool first = pass==&march;
        pass->camera = makePass(first ? 0 : 1);
        if (!first) pass->camera->setNodeMask(0);
        pass->state = addPass(*pass->camera, first ? nullptr : "resolve.frag");
        addChild(pass->camera);
    }
    composite = addPass(*this,"composite.frag");
    composite->setAttributeAndModes(new osg::Depth(osg::Depth::LEQUAL,0,1,false));
    auto noise = makeNoise();
    for (auto state : {march.state,composite}) {
        state->setTextureAttribute(0,noise);
        state->addUniform(new osg::Uniform("volume",0));
    }
}

void VCloudNode::updateMedium(const CloudFrame& input) {
    if (input.id != previous.id) {
        auto& program = cloudPrograms[input.id];
        if (!program) program = makeProgram((input.id + ".frag").c_str());
        march.state->setAttributeAndModes(program);
    }
    auto state = getOrCreateStateSet();
    state->getOrCreateUniform("coverage",osg::Uniform::FLOAT)->set(input.coverage);
    state->getOrCreateUniform("primarySteps",osg::Uniform::INT)->set(input.primarySteps);
    state->getOrCreateUniform("wind",osg::Uniform::FLOAT_VEC3)->set(input.windOffset);
    state->getOrCreateUniform("layer",osg::Uniform::FLOAT_VEC3)->set(input.layer);
    float elevation = input.elevation;
    float c = std::cos(elevation), z = std::sin(elevation);
    float day = std::clamp(z/.42f,0.f,1.f);
    day *= day*(3-2*day);
    state->getOrCreateUniform("sun",osg::Uniform::FLOAT_VEC3)->set(osg::Vec3(.435f*c,.90043045f*c,z));
    state->getOrCreateUniform("light",osg::Uniform::FLOAT_VEC3)->set(
        osg::Vec3(1.65f,.48f,.14f)*(1-day)+osg::Vec3(1.45f,1.32f,1.15f)*day);
    state->getOrCreateUniform("haze",osg::Uniform::FLOAT_VEC3)->set(
        osg::Vec3(.88f,.42f,.23f)*(1-day)+osg::Vec3(.64f,.88f,1.15f)*day);
}

void VCloudNode::resizeTargets(int w, int h, bool temporal) {
    width = w;
    height = h;
    int mw = temporal ? (3*w+3)/4 : w, mh = temporal ? (3*h+3)/4 : h;
    march.resize(mw,mh,temporal);
    if (!temporal) {
        if (previous.temporal)
            for (auto& pass : history) pass.release();
        bindInput(composite,1,"resolved",march.outputs[0]);
        return;
    }
    for (auto& pass : history) pass.resize(w,h);
    for (int i=0; i<2; ++i) {
        auto target = history[i].state;
        bindInput(target,0,"currentCloud",march.outputs[0]);
        bindInput(target,1,"currentMoments",march.outputs[1]);
        bindInput(target,2,"pastCloud",history[1-i].outputs[0]);
        bindInput(target,3,"pastDepth",history[1-i].outputs[1]);
    }
}

void VCloudNode::resolve(const osg::Camera& camera, const osg::Vec3& windDelta, bool valid) {
    auto& pass = history[write];
    pass.camera->setNodeMask(~0u);
    history[1-write].camera->setNodeMask(0);
    pass.syncCamera(camera);
    auto state = pass.state;
    state->getOrCreateUniform("validHistory",osg::Uniform::BOOL)->set(valid);
    state->getOrCreateUniform("previousVP",osg::Uniform::FLOAT_MAT4)->set(osg::Matrixf(lastVP));
    state->getOrCreateUniform("previousEye",osg::Uniform::FLOAT_VEC3)->set(osg::Vec3(lastEye));
    state->getOrCreateUniform("windDelta",osg::Uniform::FLOAT_VEC3)->set(windDelta);
    bindInput(composite,1,"resolved",pass.outputs[0]);
    lastEye=camera.getInverseViewMatrix().getTrans();
    lastVP=camera.getViewMatrix()*camera.getProjectionMatrix();
    write=1-write;
}

void VCloudNode::update(const osg::Camera& camera, const CloudFrame& input) {
    updateMedium(input);
    auto vp = camera.getViewport();
    int w = std::max(1,int(vp->width())), h = std::max(1,int(vp->height()));
    bool resized = w!=width || h!=height || input.temporal!=previous.temporal;
    if (resized) resizeTargets(w,h,input.temporal);
    march.syncCamera(camera);
    if (input.temporal) {
        bool valid = !resized && input.sameMedium(previous);
        resolve(camera,input.windOffset-previous.windOffset,valid);
    }
    previous = input;
}
