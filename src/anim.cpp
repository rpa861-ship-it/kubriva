#include "anim.hpp"
#include <cmath>
#include <functional>

namespace sf {

// ---------------- Easings ----------------

const char* easingName(int id) {
    static const char* names[EASE_COUNT] = {
        "linear", "step",
        "easeInQuad", "easeOutQuad", "easeInOutQuad",
        "easeInCubic", "easeOutCubic", "easeInOutCubic",
        "easeInQuart", "easeOutQuart", "easeInOutQuart",
        "easeInSine", "easeOutSine", "easeInOutSine",
        "easeInExpo", "easeOutExpo", "easeInOutExpo",
        "easeInBack", "easeOutBack", "easeInOutBack",
        "easeOutBounce", "easeOutElastic"};
    if (id < 0 || id >= EASE_COUNT) return "linear";
    return names[id];
}

std::vector<std::string> easingNames() {
    std::vector<std::string> v;
    for (int i = 0; i < EASE_COUNT; i++) v.push_back(easingName(i));
    return v;
}

int easingFromName(const std::string& name) {
    for (int i = 0; i < EASE_COUNT; i++) if (name == easingName(i)) return i;
    return -1;
}

float applyEasing(int id, float t) {
    t = clampf(t, 0.0f, 1.0f);
    auto inPow = [&](float p) { return std::pow(t, p); };
    auto outPow = [&](float p) { return 1.0f - std::pow(1.0f - t, p); };
    auto inOutPow = [&](float p) { return t < 0.5f ? std::pow(2.0f, p - 1.0f) * std::pow(t, p) : 1.0f - std::pow(-2.0f * t + 2.0f, p) / 2.0f; };
    switch (id) {
        case EASE_LINEAR: return t;
        case EASE_STEP: return t >= 1.0f ? 1.0f : 0.0f;
        case EASE_IN_QUAD: return inPow(2);
        case EASE_OUT_QUAD: return outPow(2);
        case EASE_IN_OUT_QUAD: return inOutPow(2);
        case EASE_IN_CUBIC: return inPow(3);
        case EASE_OUT_CUBIC: return outPow(3);
        case EASE_IN_OUT_CUBIC: return inOutPow(3);
        case EASE_IN_QUART: return inPow(4);
        case EASE_OUT_QUART: return outPow(4);
        case EASE_IN_OUT_QUART: return inOutPow(4);
        case EASE_IN_SINE: return 1.0f - std::cos(t * PI * 0.5f);
        case EASE_OUT_SINE: return std::sin(t * PI * 0.5f);
        case EASE_IN_OUT_SINE: return -(std::cos(t * PI) - 1.0f) * 0.5f;
        case EASE_IN_EXPO: return t <= 0.0f ? 0.0f : std::pow(2.0f, 10.0f * t - 10.0f);
        case EASE_OUT_EXPO: return t >= 1.0f ? 1.0f : 1.0f - std::pow(2.0f, -10.0f * t);
        case EASE_IN_OUT_EXPO:
            if (t <= 0.0f) return 0.0f;
            if (t >= 1.0f) return 1.0f;
            return t < 0.5f ? std::pow(2.0f, 20.0f * t - 10.0f) * 0.5f : (2.0f - std::pow(2.0f, -20.0f * t + 10.0f)) * 0.5f;
        case EASE_IN_BACK: {
            const float c1 = 1.70158f, c3 = c1 + 1.0f;
            return c3 * t * t * t - c1 * t * t;
        }
        case EASE_OUT_BACK: {
            const float c1 = 1.70158f, c3 = c1 + 1.0f;
            float u = t - 1.0f;
            return 1.0f + c3 * u * u * u + c1 * u * u;
        }
        case EASE_IN_OUT_BACK: {
            const float c1 = 1.70158f, c2 = c1 * 1.525f;
            if (t < 0.5f) return (std::pow(2.0f * t, 2.0f) * ((c2 + 1.0f) * 2.0f * t - c2)) * 0.5f;
            float u = 2.0f * t - 2.0f;
            return (u * u * ((c2 + 1.0f) * u + c2) + 2.0f) * 0.5f;
        }
        case EASE_OUT_BOUNCE: {
            const float n1 = 7.5625f, d1 = 2.75f;
            float u = t;
            if (u < 1.0f / d1) return n1 * u * u;
            if (u < 2.0f / d1) { u -= 1.5f / d1; return n1 * u * u + 0.75f; }
            if (u < 2.5f / d1) { u -= 2.25f / d1; return n1 * u * u + 0.9375f; }
            u -= 2.625f / d1;
            return n1 * u * u + 0.984375f;
        }
        case EASE_OUT_ELASTIC: {
            const float c4 = (2.0f * PI) / 3.0f;
            if (t <= 0.0f) return 0.0f;
            if (t >= 1.0f) return 1.0f;
            return std::pow(2.0f, -10.0f * t) * std::sin((t * 10.0f - 0.75f) * c4) + 1.0f;
        }
        default: return t;
    }
}

// ---------------- Sampling ----------------

void basePose(const Scene& scene, int nodeIdx, Pose& out) {
    const Node& n = scene.nodes[nodeIdx];
    out.position = n.position;
    out.rotation = n.rotation;
    out.scale = n.scale;
    // "color" track animates material color on meshes and light color on light nodes
    out.color = n.lightType != LightType::None ? n.lightColor : n.material.color;
    out.emissive = n.material.emissive;
    out.opacity = n.material.opacity;
    out.intensity = n.lightIntensity;
    out.visible = n.visible ? 1.0f : 0.0f;
}

float sampleTime(const Clip& clip, float localTime) {
    float lt = localTime * clip.speed;
    float d = clip.duration;
    if (d <= 0.0f) return 0.0f;
    switch (clip.loop) {
        case LoopMode::Once:
            return clampf(lt, 0.0f, d);
        case LoopMode::Loop: {
            float m = std::fmod(lt, d);
            if (m < 0.0f) m += d;
            return m;
        }
        case LoopMode::PingPong: {
            float p = 2.0f * d;
            float m = std::fmod(lt, p);
            if (m < 0.0f) m += p;
            return m <= d ? m : p - m;
        }
    }
    return 0.0f;
}

static void sampleTrackValue(const AnimTrack& track, float t, Vec4& out) {
    const auto& keys = track.keys;
    if (keys.empty()) { out = Vec4{0, 0, 0, 1}; return; }
    if (t <= keys.front().time) { out = keys.front().value; return; }
    if (t >= keys.back().time) { out = keys.back().value; return; }
    // binary search for segment
    size_t lo = 0, hi = keys.size() - 1;
    while (hi - lo > 1) {
        size_t mid = (lo + hi) / 2;
        if (keys[mid].time <= t) lo = mid; else hi = mid;
    }
    const AnimKey& a = keys[lo];
    const AnimKey& b = keys[hi];
    float span = b.time - a.time;
    float u = span > 1e-9f ? (t - a.time) / span : 1.0f;
    u = applyEasing(a.easing, u);
    if (track.prop == Property::Rotation) {
        Quat qa{a.value.x, a.value.y, a.value.z, a.value.w};
        Quat qb{b.value.x, b.value.y, b.value.z, b.value.w};
        Quat q = slerp(qa, qb, u);
        out = Vec4{q.x, q.y, q.z, q.w};
    } else {
        out = Vec4{lerpf(a.value.x, b.value.x, u), lerpf(a.value.y, b.value.y, u),
                   lerpf(a.value.z, b.value.z, u), lerpf(a.value.w, b.value.w, u)};
    }
}

static void applyValue(const AnimTrack& track, const Vec4& v, Pose& p) {
    switch (track.prop) {
        case Property::Position: p.position = {v.x, v.y, v.z}; break;
        case Property::Rotation: p.rotation = Quat{v.x, v.y, v.z, v.w}.normalized(); break;
        case Property::Scale: p.scale = {v.x, v.y, v.z}; break;
        case Property::Color: p.color = {v.x, v.y, v.z}; break;
        case Property::Emissive: p.emissive = {v.x, v.y, v.z}; break;
        case Property::Opacity: p.opacity = clampf(v.x, 0.0f, 1.0f); break;
        case Property::Intensity: p.intensity = v.x; break;
        case Property::Visible: p.visible = clampf(v.x, 0.0f, 1.0f); break;
    }
}

void sampleTrackPose(const Clip& clip, float localTime, const Scene& scene, int nodeIdx, Pose& out) {
    basePose(scene, nodeIdx, out);
    float st = sampleTime(clip, localTime);
    for (const AnimTrack& tr : clip.tracks) {
        if (tr.node != nodeIdx) continue;
        Vec4 v;
        sampleTrackValue(tr, st, v);
        applyValue(tr, v, out);
    }
}

void sampleClip(const Clip& clip, float localTime, const Scene& scene, std::vector<Pose>& outPoses) {
    size_t n = scene.nodes.size();
    outPoses.resize(n);
    for (size_t i = 0; i < n; i++) basePose(scene, (int)i, outPoses[i]);
    float st = sampleTime(clip, localTime);
    for (const AnimTrack& tr : clip.tracks) {
        if (tr.node < 0 || tr.node >= (int)n) continue;
        Vec4 v;
        sampleTrackValue(tr, st, v);
        applyValue(tr, v, outPoses[tr.node]);
    }
}

static void purgeLayers(std::vector<LayerInfo>& layers, double at) {
    std::vector<LayerInfo> keep;
    for (auto& l : layers) {
        if (l.fadeOutStart >= 0.0f && at >= (double)l.fadeOutStart + (double)l.fadeOutDur) continue;
        keep.push_back(l);
    }
    layers.swap(keep);
}

std::vector<LayerInfo> activeLayers(const Scene& scene, double time) {
    std::vector<LayerInfo> layers;
    const Animations& anim = scene.anim;
    if (!anim.autoplay.empty()) {
        if (const Clip* c = anim.findClip(anim.autoplay)) {
            layers.push_back(LayerInfo{c, 0.0f, 0.0f, -1.0f, 0.0f});
        }
    }
    for (const TimelineEvent& ev : anim.timeline) {
        if ((double)ev.at > time + 1e-9) break;
        purgeLayers(layers, ev.at);
        switch (ev.action) {
            case TimelineAction::Play: {
                layers.clear();
                if (const Clip* c = anim.findClip(ev.clip)) layers.push_back(LayerInfo{c, ev.at, 0.0f, -1.0f, 0.0f});
                break;
            }
            case TimelineAction::Crossfade: {
                if (const Clip* c = anim.findClip(ev.clip)) {
                    for (auto& l : layers) { l.fadeOutStart = ev.at; l.fadeOutDur = ev.duration; }
                    layers.push_back(LayerInfo{c, ev.at, ev.duration, -1.0f, 0.0f});
                }
                break;
            }
            case TimelineAction::Stop:
                layers.clear();
                break;
        }
    }
    purgeLayers(layers, time);
    return layers;
}

float layerLocalTime(const LayerInfo& layer, double time) {
    return (float)(time - (double)layer.start);
}

void evaluatePose(const Scene& scene, double time, std::vector<Pose>& outPoses) {
    size_t n = scene.nodes.size();
    outPoses.resize(n);
    for (size_t i = 0; i < n; i++) basePose(scene, (int)i, outPoses[i]);
    std::vector<LayerInfo> layers = activeLayers(scene, time);
    if (layers.empty()) return;

    // compute layer weights
    std::vector<float> weights(layers.size(), 0.0f);
    float total = 0.0f;
    for (size_t k = 0; k < layers.size(); k++) {
        const LayerInfo& l = layers[k];
        float w = 1.0f;
        if (l.fadeIn > 0.0f) w *= clampf((float)(time - (double)l.start) / l.fadeIn, 0.0f, 1.0f);
        if (l.fadeOutStart >= 0.0f) {
            float fo = l.fadeOutDur > 0.0f ? clampf((float)(time - (double)l.fadeOutStart) / l.fadeOutDur, 0.0f, 1.0f) : 1.0f;
            w *= (1.0f - fo);
        }
        weights[k] = w;
        total += w;
    }
    if (total <= 1e-6f) {
        // No effective weight (degenerate crossfade): use the most recent layer at full weight.
        size_t last = layers.size() - 1;
        for (int k = (int)layers.size() - 1; k >= 0; k--) {
            if (layers[k].fadeOutStart < 0.0f) { last = (size_t)k; break; }
        }
        sampleClip(*layers[last].clip, layerLocalTime(layers[last], time), scene, outPoses);
        return;
    }

    std::vector<Pose> tmp;
    std::vector<float> accW(n, 0.0f);
    bool firstLayer = true;
    for (size_t k = 0; k < layers.size(); k++) {
        float w = weights[k] / total;
        if (w <= 1e-6f) continue;
        sampleClip(*layers[k].clip, layerLocalTime(layers[k], time), scene, tmp);
        for (size_t i = 0; i < n; i++) {
            Pose& a = outPoses[i];
            const Pose& b = tmp[i];
            float prevW = accW[i];
            float newW = prevW + w;
            float t = newW > 1e-6f ? w / newW : 1.0f;
            if (firstLayer || prevW <= 1e-6f) {
                a = b;
            } else {
                a.position = lerp(a.position, b.position, t);
                a.rotation = slerp(a.rotation, b.rotation, t);
                a.scale = lerp(a.scale, b.scale, t);
                a.color = lerp(a.color, b.color, t);
                a.emissive = lerp(a.emissive, b.emissive, t);
                a.opacity = lerpf(a.opacity, b.opacity, t);
                a.intensity = lerpf(a.intensity, b.intensity, t);
                a.visible = lerpf(a.visible, b.visible, t);
            }
            accW[i] = newW;
        }
        firstLayer = false;
    }
}

void computeWorld(const Scene& scene, const std::vector<Pose>& poses, std::vector<Mat4>& outWorld) {
    size_t n = scene.nodes.size();
    outWorld.assign(n, Mat4::identity());
    std::vector<char> state(n, 0);  // 0 = todo, 1 = in progress, 2 = done
    std::function<void(int)> compute = [&](int i) {
        if (i < 0 || i >= (int)n || state[i] == 2) return;
        if (state[i] == 1) return;  // cycle guard (validated at load)
        state[i] = 1;
        const Node& node = scene.nodes[i];
        const Pose& p = poses[i];
        Mat4 local = Mat4::compose(p.position, p.rotation, p.scale);
        if (node.parent >= 0 && node.parent < (int)n && node.parent != i) {
            compute(node.parent);
            outWorld[i] = outWorld[node.parent] * local;
        } else {
            outWorld[i] = local;
        }
        state[i] = 2;
    };
    for (int i = 0; i < (int)n; i++) compute(i);
}

}  // namespace sf
