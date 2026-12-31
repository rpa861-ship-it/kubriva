// SceneForge — software 3D renderer (headless, deterministic)
#pragma once
#include "scene.hpp"

namespace sf {

struct Image {
    int width = 0, height = 0;
    std::vector<uint8_t> rgb;  // width * height * 3
    std::vector<uint8_t> pixel(int x, int y) const {
        size_t o = ((size_t)y * width + x) * 3;
        return {rgb[o], rgb[o + 1], rgb[o + 2]};
    }
};

struct RenderRequest {
    int width = 0;   // 0 = use scene.render.width
    int height = 0;  // 0 = use scene.render.height
    int ssaa = 0;    // 0 = use scene.render.ssaa
    double time = 0.0;
    bool hasCamera = false;
    CameraSettings camera;  // used when hasCamera == true
};

Image renderScene(const Scene& scene, const RenderRequest& req);

}  // namespace sf
