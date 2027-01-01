#include "PetPrefab.h"

#include <algorithm>
#include <array>
#include <cstdio>

#include "GlbWriter.h"

namespace xrpets {
namespace {

constexpr int kSlices = 6;      // 体を高さで切る数。切り口ごとに箱を 1 つ置く
constexpr int kHeadSlices = 2;  // そのうち上のいくつを頭とみなすか
// なでる箱はボールの当たりより少し大きくして、マウスで必ず先に選ばれるようにする。
constexpr float kTouchMargin = 0.002f;
// ボールの当たりは台から少し浮かせる（台に触れ続けると、向きを変えるときに引っかかる）。
constexpr float kLift = 0.015f;

struct Range {
    float low = 1e9f, high = -1e9f;
    void add(float v) {
        low = std::min(low, v);
        high = std::max(high, v);
    }
    float center() const { return (low + high) / 2; }
    float size() const { return std::max(high - low, 0.01f); }  // 薄い所も手が触れられる厚みにする
};

}  // namespace

PetPrefabs writePetPrefabs(const TpmModel& model, float longestMeters) {
    const Frame frame = fitFrame(model, longestMeters);
    Range height;
    for (const Surface& s : model.surfaces)
        for (const Vertex& v : s.visible()) height.add(frame.apply({v.x, v.y, v.z})[1]);

    const float step = height.size() / kSlices;
    std::array<Range, kSlices> x, z;
    for (const Surface& s : model.surfaces) {
        const auto& vertices = s.visible();
        for (std::size_t i = 0; i < s.indices.size(); i += 3) {
            Range tx, ty, tz;
            for (std::size_t k = 0; k < 3; ++k) {
                const Vertex& v = vertices[s.indices[i + k]];
                const Vec3 p = frame.apply({v.x, v.y, v.z});
                tx.add(p[0]), ty.add(p[1]), tz.add(p[2]);
            }
            const auto slice = [&](float y) { return std::clamp(int((y - height.low) / step), 0, kSlices - 1); };
            for (int k = slice(ty.low); k <= slice(ty.high); ++k) {
                for (float v : {tx.low, tx.high}) x[std::size_t(k)].add(v);
                for (float v : {tz.low, tz.high}) z[std::size_t(k)].add(v);
            }
        }
    }

    const std::string head = "<!-- pet_import が作ったペットのプレハブ（手で編集しない） -->\n<prefab name=\"";
    PetPrefabs out{head + "pet\">\n  <mesh name=\"pet\" file=\"models/xrpets/pet.glb\" scale=\"1\"/>\n"
                          "  <part name=\"body\" type=\"mesh\" mesh=\"pet\"" +
                       (model.joints.empty() ? "" : " anim=\"Idle\"") + " size=\"1 1 1\"/>\n",
                   head + "pet_head\">\n", head + "pet_body\">\n"};
    const auto box = [](std::string& xml, int index, const Range& x, float low, float high, const Range& z, float grow,
                        const char* extra) {
        char line[256];
        std::snprintf(line, sizeof(line),
                      "  <part name=\"touch%d\" type=\"box\" visible=\"false\" pos=\"%.4f %.4f %.4f\" "
                      "size=\"%.4f %.4f %.4f\"%s/>\n",
                      index + 1, x.center(), (low + high) / 2, z.center(), x.size() + grow, high - low + grow,
                      z.size() + grow, extra);
        xml += line;
    };
    for (int k = 0; k < kSlices; ++k) {
        const Range &rx = x[std::size_t(k)], &rz = z[std::size_t(k)];
        if (rx.high < rx.low) continue;  // 体が途切れている高さ
        const float low = height.low + step * float(k), high = low + step;
        box(out.pet, k, rx, std::max(low, std::min(height.low + kLift, high - 0.002f)), high, rz, 0,
            " collide=\"true\"");
        box(k >= kSlices - kHeadSlices ? out.head : out.body, k, rx, low, high, rz, kTouchMargin, "");
    }
    for (std::string* xml : {&out.pet, &out.head, &out.body}) *xml += "</prefab>\n";
    return out;
}

}  // namespace xrpets
