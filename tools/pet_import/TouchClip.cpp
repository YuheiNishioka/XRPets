#include "TouchClip.h"

#include <algorithm>
#include <cmath>

namespace xrpets {
namespace {

constexpr float kSeconds = 0.8f;
constexpr float kHopMeters = 0.06f;
constexpr float kPi = 3.14159265f;

bool sameName(const std::string& a, const char* b) {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + ('a' - 'A')) : c; };
    const std::string other = b;
    return a.size() == other.size() && std::equal(a.begin(), a.end(), other.begin(),
                                                  [&](char x, char y) { return lower(x) == lower(y); });
}

// end 秒から先を切り、end の値のキーを足す。
Track cut(const Track& t, float end) {
    const std::size_t width = t.values.size() / t.times.size();
    std::size_t kept = 0;
    while (kept < t.times.size() && t.times[kept] < end) ++kept;
    if (kept == t.times.size() || width == 0) return t;

    Track out = t;
    out.times.resize(kept);
    out.values.resize(kept * width);
    const float* next = &t.values[kept * width];
    const float* last = kept > 0 ? next - width : next;
    const float u = kept > 0 && !t.step ? (end - t.times[kept - 1]) / (t.times[kept] - t.times[kept - 1]) : 0.0f;
    std::vector<float> value(last, last + width);
    float dot = 0;
    for (std::size_t k = 0; k < width; ++k) dot += last[k] * next[k];
    const float sign = t.kind == Track::Rotation && dot < 0 ? -1.0f : 1.0f;
    for (std::size_t k = 0; k < width; ++k) value[k] += (sign * next[k] - last[k]) * u;
    if (t.kind == Track::Rotation) {
        float length = 0;
        for (float f : value) length += f * f;
        for (float& f : value) f /= std::sqrt(length);
    }
    out.times.push_back(end);
    out.values.insert(out.values.end(), value.begin(), value.end());
    return out;
}

// しゃがむ → 跳ぶ → 着地でつぶれる → 戻る。p は 0〜1。
Vec3 hopPosition(float p) {
    const float air = std::clamp((p - 0.2f) / 0.5f, 0.0f, 1.0f);
    return {0, kHopMeters * std::sin(kPi * air), 0};
}
Vec3 hopScale(float p) {
    const auto bump = [&](float from, float to) {
        const float u = std::clamp((p - from) / (to - from), 0.0f, 1.0f);
        return std::sin(kPi * u);
    };
    const float squash = 0.10f * bump(0.0f, 0.25f) - 0.05f * bump(0.25f, 0.65f) + 0.08f * bump(0.7f, 1.0f);
    return {1 + squash * 0.5f, 1 - squash, 1 + squash * 0.5f};
}

// 体全体の位置・回転・大きさを、p = 0〜1 の関数で 1 周 frames コマ、cycles 周ぶん並べたクリップ。
// 骨のあるペットでは、待機の動きを同じ長さだけ重ねる。
struct Whole {
    Vec3 position{0, 0, 0};
    Vec4 rotation{0, 0, 0, 1};
    Vec3 scale{1, 1, 1};
};
template <class F>
Clip wholeClip(const TpmModel& model, const char* name, float seconds, int cycles, int frames, F pose) {
    Clip clip;
    clip.name = name;
    clip.duration = seconds;
    if (!model.clips.empty() && model.clips.front().duration > 0 && !model.joints.empty())
        for (const Track& t : model.clips.front().tracks) clip.tracks.push_back(cut(t, seconds));
    Track position, rotation, scale;
    position.joint = rotation.joint = scale.joint = kWholePet;
    position.kind = Track::Position;
    rotation.kind = Track::Rotation;
    scale.kind = Track::Scale;
    for (int i = 0; i <= cycles * frames; ++i) {
        const Whole w = pose(float(i % frames) / frames + (i == cycles * frames ? 1.0f : 0.0f));
        for (Track* t : {&position, &rotation, &scale}) t->times.push_back(seconds * i / (cycles * frames));
        position.values.insert(position.values.end(), w.position.begin(), w.position.end());
        rotation.values.insert(rotation.values.end(), w.rotation.begin(), w.rotation.end());
        scale.values.insert(scale.values.end(), w.scale.begin(), w.scale.end());
    }
    for (Track* t : {&position, &rotation, &scale}) clip.tracks.push_back(std::move(*t));
    return clip;
}

// 軸 axis（1 = Y、2 = Z）まわりに degrees 回す。
Vec4 turned(int axis, float degrees) {
    Vec4 q{0, 0, 0, std::cos(degrees * kPi / 360)};
    q[std::size_t(axis)] = std::sin(degrees * kPi / 360);
    return q;
}

}  // namespace

void addBodyClips(TpmModel& model) {
    const auto wave = [](float p, int cycles) { return std::sin(2 * kPi * cycles * p); };
    // くり返す動きは、待機と同じ長さに整数回入れる（つなぎ目で跳ばない）。
    const float idle = model.clips.empty() || model.joints.empty() ? 0.0f : model.clips.front().duration;
    const auto looped = [&](const char* name, float seconds, int frames, auto pose) {
        const int cycles = idle > 0 ? std::max(1, int(std::lround(idle / seconds))) : 1;
        return wholeClip(model, name, idle > 0 ? idle : seconds, cycles, frames, pose);
    };
    std::vector<Clip> added;
    added.push_back(looped("Enjoy", 2.4f, 48, [&](float p) {
        const float breath = wave(p, 2);
        return Whole{{0, 0, 0}, turned(2, 5 * wave(p, 1)), {1 + 0.012f * breath, 1 - 0.025f * breath, 1 + 0.012f * breath}};
    }));
    added.push_back(looped("Tickle", 0.5f, 24, [&](float p) {
        return Whole{{0.004f * wave(p, 2), 0, 0}, turned(2, 3 * wave(p, 2)), {1, 1, 1}};
    }));
    added.push_back(wholeClip(model, "Spin", 1.0f, 1, 48, [&](float p) {
        const float ease = p * p * (3 - 2 * p);
        return Whole{{0, 0.05f * std::sin(kPi * std::min(p, 1.0f)), 0}, turned(1, 360 * ease), {1, 1, 1}};
    }));
    // ペットが同じ名前のモーションを持っていれば、それを使う。
    for (Clip& clip : added) {
        const bool own = std::any_of(model.clips.begin(), model.clips.end(),
                                     [&](const Clip& c) { return sameName(c.name, clip.name.c_str()); });
        if (!own) model.clips.push_back(std::move(clip));
    }
}

std::string addTouchClip(TpmModel& model) {
    for (const char* name : {"Touch", "Jump"}) {
        for (const Clip& clip : model.clips) {
            if (!sameName(clip.name, name) || clip.duration <= 0) continue;
            const std::string source = clip.name;
            if (!sameName(source, "Touch")) {
                Clip copy = clip;
                copy.name = "Touch";
                model.clips.push_back(std::move(copy));
            }
            return source;
        }
    }

    Clip hop;
    hop.name = "Touch";
    hop.duration = kSeconds;
    if (!model.clips.empty())
        for (const Track& t : model.clips.front().tracks) hop.tracks.push_back(cut(t, kSeconds));
    Track position, scale;
    position.joint = scale.joint = kWholePet;
    position.kind = Track::Position;
    scale.kind = Track::Scale;
    constexpr int kFrames = 24;
    for (int i = 0; i <= kFrames; ++i) {
        const float p = float(i) / kFrames;
        for (Track* t : {&position, &scale}) {
            const Vec3 v = t == &position ? hopPosition(p) : hopScale(p);
            t->times.push_back(kSeconds * p);
            t->values.insert(t->values.end(), v.begin(), v.end());
        }
    }
    hop.tracks.push_back(std::move(position));
    hop.tracks.push_back(std::move(scale));
    model.clips.push_back(std::move(hop));
    return {};
}

}  // namespace xrpets
