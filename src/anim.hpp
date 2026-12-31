// SceneForge — animation sampling & evaluation
#pragma once
#include "scene.hpp"

namespace sf {

struct Pose {
    Vec3 position{0, 0, 0};
    Quat rotation = Quat::identity();
    Vec3 scale{1, 1, 1};
    Vec3 color{0.6f, 0.6f, 0.6f};
    Vec3 emissive{0, 0, 0};
    float opacity = 1.0f;
    float intensity = 1.0f;
    float visible = 1.0f;  // 0..1, sampled: >= 0.5 means visible
};

void basePose(const Scene& scene, int nodeIdx, Pose& out);

struct LayerInfo {
    const Clip* clip = nullptr;
    float start = 0.0f;
    float fadeIn = 0.0f;
    float fadeOutStart = -1.0f;
    float fadeOutDur = 0.0f;
};

// Layers active at absolute time `time` (stateless, deterministic).
std::vector<LayerInfo> activeLayers(const Scene& scene, double time);
// Clip-local time for a given layer at absolute time.
float layerLocalTime(const LayerInfo& layer, double time);
float sampleTime(const Clip& clip, float localTime);

// Pose for a single clip at clip-local time (for a single node).
void sampleTrackPose(const Clip& clip, float localTime, const Scene& scene, int nodeIdx, Pose& out);
// Pose for every node for a single clip at clip-local time (base pose + clip tracks).
void sampleClip(const Clip& clip, float localTime, const Scene& scene, std::vector<Pose>& outPoses);

// Evaluate full scene (timeline, crossfades) at absolute time.
void evaluatePose(const Scene& scene, double time, std::vector<Pose>& outPoses);

// World matrices from poses. Safe for arbitrary node ordering.
void computeWorld(const Scene& scene, const std::vector<Pose>& poses, std::vector<Mat4>& outWorld);

}  // namespace sf
