#pragma once
#include "CloudSettings.h"
#include <osg/Camera>
#include <osg/Program>
#include <osg/Texture2D>
#include <map>
#include <string>

class VCloudNode : public osg::Group {
public:
    VCloudNode();
    void update(const osg::Camera& camera, const CloudFrame& input);
    osg::Camera* firstPass() const { return march.camera; }
private:
    void updateMedium(const CloudFrame& input);
    void resizeTargets(int w, int h, bool temporal);
    void resolve(const osg::Camera& camera, const osg::Vec3& windDelta, bool valid);

    struct Pass {
        osg::Camera* camera;
        osg::StateSet* state;
        osg::ref_ptr<osg::Texture2D> outputs[2];
        void resize(int width, int height, bool withMoments = true);
        void release();
        void syncCamera(const osg::Camera& source);
    } march, history[2];
    osg::StateSet* composite;
    CloudFrame previous{};
    std::map<std::string, osg::ref_ptr<osg::Program>> cloudPrograms;
    osg::Matrixd lastVP;
    osg::Vec3d lastEye;
    int width = 0, height = 0;
    unsigned write = 0;
};
