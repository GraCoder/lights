#pragma once
#include <osg/Vec3>
#include <string>
#include <algorithm>
#include <cmath>

// Each preset ID selects its own <id>.frag program.
struct CloudPreset {
    const char* id;
    const char* label;
    int minSteps, defaultSteps, maxSteps;
    float coverage, base, thickness, extinction;

    int intervals(int quality) const {
        return std::clamp(int(std::ceil(quality*defaultSteps/96.f)),minSteps,maxSteps);
    }
};
inline constexpr CloudPreset presets[] = {
    {"cumulus",   "积云", 36,144,240,   .52f, 1.35f, 3.25f, 6.f},
    {"stratus",   "层云", 12,18,30,   .65f,  .75f,  .85f, 4.f},
    {"cirrus",    "卷云", 8,24,40,   .53f, 7.00f, 1.20f, 1.8f},
    {"congestus", "浓积云", 24,96,160, .49f, 1.10f, 6.50f, 7.f}
};

struct CloudFrame {
    std::string id;
    osg::Vec3 layer; // base, thickness (km), extinction (1/km)
    float coverage, elevation;
    int primarySteps;
    osg::Vec3 windOffset;
    bool temporal;

    bool sameMedium(const CloudFrame& other) const {
        return id==other.id && layer==other.layer && coverage==other.coverage &&
               elevation==other.elevation && primarySteps==other.primarySteps;
    }
};
