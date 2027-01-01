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

}  // namespace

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
