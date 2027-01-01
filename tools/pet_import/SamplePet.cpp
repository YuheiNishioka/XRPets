#include "SamplePet.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace xrpets {
namespace {

constexpr float kPi = 3.14159265f;

Surface colored(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    Surface s;
    s.width = s.height = 1;
    s.bgra = {b, g, r, 255};
    return s;
}

// 中心 c・半径 r の楕円体。tilt は Z 軸まわりの傾き（度）。
void addEllipsoid(Surface& s, float cx, float cy, float cz, float rx, float ry, float rz, float tilt = 0) {
    constexpr int kRings = 24, kSegments = 36;
    const auto base = std::uint32_t(s.vertices.size());
    const float ct = std::cos(tilt * kPi / 180), st = std::sin(tilt * kPi / 180);
    for (int i = 0; i <= kRings; ++i) {
        const float polar = kPi * i / kRings;
        for (int j = 0; j <= kSegments; ++j) {
            const float around = 2 * kPi * j / kSegments;
            const float x = std::sin(polar) * std::sin(around);
            const float y = std::cos(polar);
            const float z = std::sin(polar) * std::cos(around);
            const float px = x * rx, py = y * ry;
            float nx = x / rx, ny = y / ry, nz = z / rz;
            const float length = std::sqrt(nx * nx + ny * ny + nz * nz);
            nx /= length, ny /= length, nz /= length;
            s.vertices.push_back({cx + px * ct - py * st, cy + px * st + py * ct, cz + z * rz,
                                  nx * ct - ny * st, nx * st + ny * ct, nz, 0.5f, 0.5f});
        }
    }
    for (std::uint32_t i = 0; i < kRings; ++i) {
        for (std::uint32_t j = 0; j < kSegments; ++j) {
            const std::uint32_t a = base + i * (kSegments + 1) + j, b = a + kSegments + 1;
            s.indices.insert(s.indices.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    }
}

enum Bone { Root, Body, Head, EarL, EarR, HandL, HandR, Tail, Eyes, BoneCount };

// 直前までに bone へ付けていない頂点を、全部その骨に付ける。
void attach(Surface& s, Bone bone) {
    s.skin.jointIndices.resize(s.vertices.size(), {std::uint8_t(bone), 0, 0, 0});
    s.skin.weights.resize(s.vertices.size(), {1, 0, 0, 0});
}

constexpr float kIdleSeconds = 4;  // 1 周。どの動きもこの中で整数回くり返すので、つなぎ目が出ない

// 0〜seconds を 1 秒 24 コマで刻み、value(時刻の割合 0〜1) を並べる。
template <class F> Track track(Bone bone, Track::Kind kind, F value, float seconds = kIdleSeconds) {
    const int kFrames = int(seconds * 24);
    Track t;
    t.joint = bone;
    t.kind = kind;
    for (int i = 0; i <= kFrames; ++i) {
        t.times.push_back(seconds * i / kFrames);
        for (float f : value(float(i) / kFrames)) t.values.push_back(f);
    }
    return t;
}

float wave(float phase, int cycles, float delay = 0) { return std::sin(2 * kPi * (phase * cycles - delay)); }

// 軸 axis（0 = X、1 = Y、2 = Z）まわりに degrees 回す。
Vec4 turn(int axis, float degrees) {
    Vec4 q{0, 0, 0, std::cos(degrees * kPi / 360)};
    q[std::size_t(axis)] = std::sin(degrees * kPi / 360);
    return q;
}

}  // namespace

TpmModel makeSamplePet() {
    Surface fur = colored(238, 196, 140), light = colored(252, 240, 220);
    Surface dark = colored(44, 34, 32), pink = colored(240, 140, 140), white = colored(255, 255, 255);

    addEllipsoid(fur, 0, 21, 0, 17, 18, 15);              // 体
    attach(fur, Body);
    addEllipsoid(fur, 0, 50, 2, 22, 19, 19);              // 頭
    attach(fur, Head);
    for (float side : {-1.0f, 1.0f}) {
        addEllipsoid(fur, side * 15, 67, 0, 6, 11, 4, side * -18);      // 耳
        attach(fur, side < 0 ? EarL : EarR);
        addEllipsoid(pink, side * 15, 67, 2.4f, 3.4f, 7, 2.2f, side * -18);
        attach(pink, side < 0 ? EarL : EarR);
        addEllipsoid(fur, side * 9, 5, 7, 6.5f, 5, 9);                  // 足
        attach(fur, Root);
        addEllipsoid(fur, side * 16, 25, 7, 4.5f, 9, 4.5f, side * 24);  // 手
        attach(fur, side < 0 ? HandL : HandR);
        addEllipsoid(dark, side * 8.5f, 52, 19.4f, 2.8f, 3.8f, 1.8f);   // 目
        addEllipsoid(white, side * 8.5f + 1, 53.6f, 20.8f, 0.9f, 1.1f, 0.6f);
        addEllipsoid(pink, side * 14, 45, 17, 3.2f, 2, 1.2f);           // ほお
        attach(pink, Head);
    }
    addEllipsoid(fur, 0, 17, -17, 6, 6, 8);               // しっぽ
    attach(fur, Tail);
    addEllipsoid(light, 0, 20, 5, 12, 13.5f, 11.4f);      // おなか
    attach(light, Body);
    addEllipsoid(light, 0, 44.5f, 18.5f, 7, 5, 4);        // 口元
    attach(light, Head);
    const std::size_t eyeEnd = dark.vertices.size();
    addEllipsoid(dark, 0, 47, 22, 2, 1.4f, 1.2f);         // 鼻
    attach(dark, Eyes);
    attach(white, Eyes);

    TpmModel model;
    model.surfaces = {std::move(fur), std::move(light), std::move(dark), std::move(pink), std::move(white)};

    // 骨の付け根。顔の部品（Eyes）は頭と一緒に動く。
    const Vec3 pivots[BoneCount] = {{0, 0, 0},     {0, 4, 0},    {0, 36, 0},   {-13, 59, 0}, {13, 59, 0},
                                    {-13, 32, 5}, {13, 32, 5}, {0, 15, -12}, {0, 36, 0}};
    const int parents[BoneCount] = {-1, Root, Body, Head, Head, Body, Body, Body, Head};
    for (std::size_t i = 0; i < BoneCount; ++i) {
        Joint joint;
        joint.parent = parents[i];
        joint.position = pivots[i];
        if (parents[i] >= 0)
            for (std::size_t k = 0; k < 3; ++k) joint.position[k] -= pivots[parents[i]][k];
        model.joints.push_back(joint);
    }
    for (std::size_t i = 0; i < model.surfaces.size(); ++i) {
        Surface& s = model.surfaces[i];
        const bool eyes = i == 2 || i == 4;
        s.skin.owner = eyes ? Eyes : Root;
        for (int bone = 0; bone < BoneCount; ++bone) {
            const Vec3& p = pivots[bone];
            s.skin.joints.push_back(bone);
            s.skin.inverseBind.push_back({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -p[0], -p[1], -p[2], 1});
        }
        if (!eyes) continue;
        // まばたき: 目の高さをつぶす（鼻は動かさない）。
        std::vector<Vec3> blink(s.vertices.size(), Vec3{});
        for (std::size_t v = 0; v < (i == 2 ? eyeEnd : blink.size()); ++v)
            blink[v][1] = (51.5f - s.vertices[v].y) * 0.92f;
        s.skin.morphs.push_back(std::move(blink));
    }

    Clip idle;
    idle.name = "Idle";
    idle.duration = kIdleSeconds;
    idle.tracks = {
        track(Body, Track::Scale, [](float p) {  // 呼吸
            const float b = wave(p, 2);
            return Vec3{1 + 0.012f * b, 1 + 0.03f * b, 1 + 0.02f * b};
        }),
        track(Head, Track::Rotation, [](float p) { return turn(2, 7 * wave(p, 1)); }),
        track(EarL, Track::Rotation, [](float p) { return turn(2, 8 * wave(p, 2, 0.15f)); }),
        track(EarR, Track::Rotation, [](float p) { return turn(2, 8 * wave(p, 2, 0.25f)); }),
        track(HandL, Track::Rotation, [](float p) { return turn(0, 14 * wave(p, 2)); }),
        track(HandR, Track::Rotation, [](float p) { return turn(0, -14 * wave(p, 2)); }),
        track(Tail, Track::Rotation, [](float p) { return turn(1, 28 * wave(p, 6)); }),
        track(Eyes, Track::Morph, [](float p) {
            const float distance = std::abs(p - 0.6f) * kIdleSeconds;  // 2.4 秒のところで 1 回
            return std::array<float, 1>{std::max(0.0f, 1 - distance / 0.12f)};
        }),
    };
    model.clips.push_back(std::move(idle));

    // なでたときの反応: 目を閉じて、手を上げて跳ねる。
    constexpr float kJumpSeconds = 1;
    const auto up = [](float p) { return std::sin(kPi * std::clamp((p - 0.15f) / 0.6f, 0.0f, 1.0f)); };
    const auto soft = [](float p) { return std::min(1.0f, 5 * std::min(p, 1 - p)); };  // 両端で 0
    Clip jump;
    jump.name = "Jump";
    jump.duration = kJumpSeconds;
    jump.tracks = {
        track(Root, Track::Position, [&](float p) { return Vec3{0, 12 * up(p), 0}; }, kJumpSeconds),
        track(Head, Track::Rotation, [&](float p) { return turn(0, -8 * up(p)); }, kJumpSeconds),
        track(HandL, Track::Rotation, [&](float p) { return turn(2, -70 * up(p)); }, kJumpSeconds),
        track(HandR, Track::Rotation, [&](float p) { return turn(2, 70 * up(p)); }, kJumpSeconds),
        track(Tail, Track::Rotation, [&](float p) { return turn(1, 28 * wave(p, 4)); }, kJumpSeconds),
        track(Eyes, Track::Morph, [&](float p) { return std::array<float, 1>{soft(p)}; }, kJumpSeconds),
    };
    model.clips.push_back(std::move(jump));
    return model;
}

}  // namespace xrpets
