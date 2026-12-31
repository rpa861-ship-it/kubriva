// SceneForge — scene data model
#pragma once
#include "math.hpp"
#include "json.hpp"
#include <memory>
#include <string>
#include <vector>
#include <map>

namespace sf {

struct Vertex {
    Vec3 pos;
    Vec3 normal;
    Vec2 uv;
};

struct Mesh {
    std::vector<Vertex> verts;
    std::vector<uint32_t> indices;
    Vec3 aabbMin{0, 0, 0}, aabbMax{0, 0, 0};
    void computeBounds();
};

struct Material {
    Vec3 color{0.6f, 0.6f, 0.6f};  // linear RGB
    Vec3 emissive{0, 0, 0};        // linear RGB
    float metallic = 0.0f;
    float roughness = 0.5f;
    float opacity = 1.0f;
    bool doubleSided = false;
};

enum class LightType { None, Directional, Point, Spot };

struct Node {
    std::string id;
    int parent = -1;
    std::vector<int> children;
    Vec3 position;
    Quat rotation = Quat::identity();
    Vec3 scale{1, 1, 1};
    bool visible = true;
    bool isGltfWrapper = false;
    bool excludeFromAutoFrame = false;  // ground-like planes don't drive auto camera framing
    std::shared_ptr<Mesh> mesh;
    Material material;
    LightType lightType = LightType::None;
    Vec3 lightColor{1, 1, 1};
    float lightIntensity = 1.0f;
    float lightRange = 0.0f;   // point/spot light range, 0 = infinite
    bool lightShadow = false;
    Vec3 lightDirection{0, -1, 0};  // direction the light travels: world-space for directional, local (rotated by node) for spot
    float lightAngle = 45.0f;       // spot: outer cone half-angle in degrees (1..90)
    float lightPenumbra = 0.25f;    // spot: 0 = hard edge, 1 = smooth falloff from the cone axis
};

enum class LoopMode { Once, Loop, PingPong };
enum class Property { Position, Rotation, Scale, Color, Emissive, Opacity, Intensity, Visible };

// Easing identifiers
enum EasingId {
    EASE_LINEAR = 0, EASE_STEP,
    EASE_IN_QUAD, EASE_OUT_QUAD, EASE_IN_OUT_QUAD,
    EASE_IN_CUBIC, EASE_OUT_CUBIC, EASE_IN_OUT_CUBIC,
    EASE_IN_QUART, EASE_OUT_QUART, EASE_IN_OUT_QUART,
    EASE_IN_SINE, EASE_OUT_SINE, EASE_IN_OUT_SINE,
    EASE_IN_EXPO, EASE_OUT_EXPO, EASE_IN_OUT_EXPO,
    EASE_IN_BACK, EASE_OUT_BACK, EASE_IN_OUT_BACK,
    EASE_OUT_BOUNCE, EASE_OUT_ELASTIC,
    EASE_COUNT
};
const char* easingName(int id);
int easingFromName(const std::string& name);  // -1 if unknown
std::vector<std::string> easingNames();
float applyEasing(int id, float t);

struct AnimKey {
    float time = 0.0f;
    Vec4 value;          // xyz for vec3 / rgb, xyzw for rotation quaternion, x for scalar
    int easing = EASE_LINEAR;  // easing of the segment starting at this key
};

struct AnimTrack {
    int node = -1;
    Property prop = Property::Position;
    std::vector<AnimKey> keys;
};

struct Clip {
    std::string name;
    float duration = 1.0f;
    LoopMode loop = LoopMode::Loop;
    float speed = 1.0f;
    std::vector<AnimTrack> tracks;
};

enum class TimelineAction { Play = 0, Crossfade = 1, Stop = 2 };

struct TimelineEvent {
    float at = 0.0f;
    TimelineAction action = TimelineAction::Play;
    std::string clip;
    float duration = 0.3f;  // for crossfade
};

struct Animations {
    std::vector<Clip> clips;
    std::string autoplay;
    std::vector<TimelineEvent> timeline;
    const Clip* findClip(const std::string& name) const {
        for (auto& c : clips) if (c.name == name) return &c;
        return nullptr;
    }
};

struct RenderSettings {
    int width = 800;
    int height = 600;
    Vec3 background{0.02f, 0.02f, 0.035f};  // linear (converted from sRGB hex in loader)
    bool gradient = false;
    Vec3 gradientTop{0.03f, 0.05f, 0.1f};
    Vec3 gradientBottom{0.005f, 0.005f, 0.01f};
    int ssaa = 2;  // 1..4
    bool shadows = true;
    Vec3 ambient{1, 1, 1};       // linear
    float ambientIntensity = 0.22f;
    float exposure = 1.0f;
    bool environment = true;     // analytic studio environment reflections (IBL-lite)
    float envIntensity = 1.0f;
};

struct CameraSettings {
    bool autoFrame = true;
    bool targetSet = false;
    Vec3 position{5, 3.5f, 7};
    Vec3 target{0, 0.5f, 0};
    Vec3 up{0, 1, 0};
    float fov = 45.0f;
    float nearPlane = 0.1f;
    float farPlane = 500.0f;
    bool nearSet = false;
    bool farSet = false;
};

struct Scene {
    std::string name = "untitled";
    RenderSettings render;
    CameraSettings camera;
    std::vector<Node> nodes;
    Animations anim;
    std::string sourcePath;   // path of the loaded .json (for diagnostics)
    std::string baseDir;      // directory for resolving relative asset paths

    int findNode(const std::string& id) const {
        for (size_t i = 0; i < nodes.size(); i++) if (nodes[i].id == id) return (int)i;
        return -1;
    }
    int findChild(int parent, const std::string& id) const {
        if (parent < 0) return -1;
        for (int c : nodes[parent].children) if (nodes[c].id == id) return c;
        return -1;
    }
};

struct Diagnostic {
    bool error = true;
    std::string path;
    std::string message;
    std::string toString() const {
        std::string s = error ? "ERROR " : "WARN  ";
        if (!path.empty()) s += path + ": ";
        s += message;
        return s;
    }
};

struct LoadResult {
    bool ok = false;
    Scene scene;
    std::vector<Diagnostic> diags;
    int errorCount = 0, warningCount = 0;
};

// Load a scene from parsed JSON. baseDir is used to resolve gltf paths.
LoadResult loadSceneFromJson(const Json& root, const std::string& baseDir);
// Convenience: read file + parse + load.
LoadResult loadSceneFromFile(const std::string& path, std::string* outIoError = nullptr);

// glTF / GLB
bool importGlbFile(const std::string& absPath, Scene& scene, int parentIdx, std::vector<int>& addedNodes, std::string& error);
bool exportGlbFile(const Scene& scene, const std::string& absPath, float fps, std::string& error);

// Primitives (primitives.cpp)
Mesh makeBox(const Vec3& size);
Mesh makeSphere(float radius, int segments, int rings);
Mesh makePlane(float width, float height);
Mesh makeCylinder(float radiusTop, float radiusBottom, float height, int segments, bool caps);
Mesh makeCone(float radius, float height, int segments);
Mesh makeTorus(float radius, float tube, int segments, int tubeSegments);
Mesh makeCapsule(float radius, float height, int segments, int capSegments);
// Extrude a 2D polygon (XY plane) with optional holes along Z, centered at z=0.
// outer must have >=3 points, holes each >=3; winding is fixed automatically. bevel = chamfer size (0 = sharp).
Mesh makeExtrude(const std::vector<Vec2>& outer, const std::vector<std::vector<Vec2>>& holes, float depth, float bevel);
// Revolve a 2D profile [[r, y], ...] around the Y axis.
Mesh makeLathe(const std::vector<Vec2>& profile, int segments, bool smooth);
// Sweep a circle of radius `radius` along a 3D polyline.
Mesh makeSweep(const std::vector<Vec3>& points, float radius, int segments, bool closed, bool caps);
// Helical spring along Y: coil radius `radius`, wire radius `tube`, total height `height`, `coils` turns.
Mesh makeHelix(float radius, float tube, float height, float coils, int segments, int pointsPerCoil);

// PNG / base64 (png.cpp)
std::string encodePng(int w, int h, int channels, const uint8_t* data);
bool writeFileBytes(const std::string& path, const void* data, size_t size);
bool readFileBytes(const std::string& path, std::vector<uint8_t>& out);
std::string base64Encode(const uint8_t* data, size_t len);
bool base64Decode(const std::string& in, std::vector<uint8_t>& out);

}  // namespace sf
