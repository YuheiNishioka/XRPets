#include "TpmModel.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace xrpets {
namespace {

// 上限は SDK の AccountPet.h と同じ。
constexpr std::uint32_t kMagic = 0x314D5054;  // "TPM1"
constexpr std::uint32_t kMaxSurfaces = 32;
constexpr std::uint32_t kMaxVertices = 1500000;
constexpr std::uint32_t kMaxIndices = 9000000;
constexpr std::uint32_t kMaxTextureSize = 2048;

void require(bool ok) {
    if (!ok) throw std::runtime_error("invalid TPM1 pet data");
}

void readBytes(std::istream& input, void* dest, std::size_t size) {
    require(bool(input.read(static_cast<char*>(dest), std::streamsize(size))));
}

std::uint32_t readNumber(std::istream& input) {
    std::uint32_t value = 0;
    readBytes(input, &value, sizeof(value));
    return value;
}

Surface readSurface(std::istream& input, std::uint32_t& verticesLeft) {
    Surface s;
    const std::uint32_t vertexCount = readNumber(input);
    const std::uint32_t indexCount = readNumber(input);
    s.width = readNumber(input);
    s.height = readNumber(input);
    require(vertexCount > 0 && vertexCount <= verticesLeft);
    require(indexCount >= 3 && indexCount <= kMaxIndices && indexCount % 3 == 0);
    require(s.width > 0 && s.width <= kMaxTextureSize && s.height > 0 && s.height <= kMaxTextureSize);
    verticesLeft -= vertexCount;

    static_assert(sizeof(Vertex) == 32, "TPM1 vertex layout");
    s.vertices.resize(vertexCount);
    readBytes(input, s.vertices.data(), sizeof(Vertex) * vertexCount);
    for (const Vertex& v : s.vertices) {
        require(v.x * v.x + v.y * v.y + v.z * v.z < 30000);
        require(v.nx * v.nx + v.ny * v.ny + v.nz * v.nz < 2);
        require(std::isfinite(v.u) && std::isfinite(v.v));
    }
    s.indices.resize(indexCount);
    readBytes(input, s.indices.data(), sizeof(std::uint32_t) * indexCount);
    for (std::uint32_t i : s.indices) require(i < vertexCount);

    s.bgra.resize(std::size_t(s.width) * s.height * 4);
    readBytes(input, s.bgra.data(), s.bgra.size());
    return s;
}

// MOT1 の中身。値の検査は SDK の MotionPlayer が先に済ませている。
class MotionReader {
public:
    explicit MotionReader(std::istream& input) : input_(input) {}

    void read(TpmModel& model) {
        number();  // "MOT1"
        model.joints.resize(std::size_t(number()));
        model.rootPosition = mirrored(vec3());
        model.rootScale = scalar();
        for (Joint& joint : model.joints) {
            joint.parent = number();
            joint.position = mirrored(vec3());
            for (float& f : joint.rotation) f = scalar();
            mirrorRotation(joint.rotation.data());
            joint.scale = vec3();
        }
        for (Surface& s : model.surfaces) readSkin(s.skin, s.vertices.size());
        model.clips.resize(std::size_t(number()));
        for (Clip& clip : model.clips) readClip(clip);
    }

private:
    int number() {
        std::int32_t value = 0;
        readBytes(input_, &value, sizeof(value));
        return value;
    }
    float scalar() {
        float value = 0;
        readBytes(input_, &value, sizeof(value));
        return value;
    }
    Vec3 vec3() {
        Vec3 v{};
        readBytes(input_, v.data(), sizeof(v));
        return v;
    }
    // Unity の左手系 → glTF の右手系（Z を反転）。
    static Vec3 mirrored(Vec3 v) { return {v[0], v[1], -v[2]}; }
    static void mirrorRotation(float* q) {
        const float length = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        q[0] /= -length, q[1] /= -length, q[2] /= length, q[3] /= length;
    }

    void readSkin(Skin& skin, std::size_t vertexCount) {
        skin.owner = number();
        if (skin.owner < 0) return;
        const auto jointCount = std::size_t(number());
        for (std::size_t j = 0; j < jointCount; ++j) {
            skin.joints.push_back(number());
            // 行ベクトルの行優先は、列ベクトルの列優先と同じ並び。
            std::array<float, 16> m{};
            readBytes(input_, m.data(), sizeof(m));
            for (int k : {2, 6, 8, 9, 11, 14}) m[std::size_t(k)] = -m[std::size_t(k)];
            skin.inverseBind.push_back(m);
        }
        for (std::size_t i = 0; i < vertexCount; ++i) {
            std::array<std::uint8_t, 4> joints{};
            Vec4 weights{};
            readBytes(input_, joints.data(), sizeof(joints));
            readBytes(input_, weights.data(), sizeof(weights));
            const float sum = weights[0] + weights[1] + weights[2] + weights[3];
            for (std::size_t k = 0; k < 4; ++k) {
                weights[k] /= sum;
                if (weights[k] == 0) joints[k] = 0;  // glTF の決まり
            }
            skin.jointIndices.push_back(joints);
            skin.weights.push_back(weights);
        }
        skin.morphs.resize(std::size_t(number()));
        for (auto& deltas : skin.morphs) {
            deltas.resize(vertexCount);
            readBytes(input_, deltas.data(), sizeof(Vec3) * vertexCount);
            for (Vec3& d : deltas) d = mirrored(d);
        }
    }

    void readClip(Clip& clip) {
        clip.name.resize(std::size_t(number()));
        readBytes(input_, clip.name.data(), clip.name.size());
        clip.tracks.resize(std::size_t(number()));
        for (Track& track : clip.tracks) {
            track.joint = number();
            track.kind = Track::Kind(number());
            const auto width = std::size_t(number());
            std::uint8_t step = 0;
            readBytes(input_, &step, 1);
            track.step = step != 0;
            track.times.resize(std::size_t(number()));
            track.values.resize(track.times.size() * width);
            readBytes(input_, track.times.data(), track.times.size() * sizeof(float));
            readBytes(input_, track.values.data(), track.values.size() * sizeof(float));
            for (std::size_t i = 0; i < track.values.size(); i += width) {
                if (track.kind == Track::Position) track.values[i + 2] = -track.values[i + 2];
                if (track.kind == Track::Rotation) mirrorRotation(&track.values[i]);
            }
            clip.duration = std::max(clip.duration, track.times.back());
        }
    }

    std::istream& input_;
};

// 待機の最初の姿勢での、頂点 1 つの高さ。MotionPlayer は一番低い点が 0 になるように全体を
// 下げるので、その量（公開されていない）を求めるのに使う。
float idleHeight(const TpmModel& model, const Surface& surface, std::size_t vertex) {
    using namespace DirectX;
    std::vector<Joint> pose = model.joints;
    std::vector<float> morph(surface.skin.morphs.size(), 0.0f);
    for (const Track& t : model.clips.front().tracks) {
        Joint& joint = pose[std::size_t(t.joint)];
        const float* v = t.values.data();
        switch (t.kind) {
            case Track::Position: joint.position = {v[0], v[1], v[2]}; break;
            case Track::Rotation: joint.rotation = {v[0], v[1], v[2], v[3]}; break;
            case Track::Scale: joint.scale = {v[0], v[1], v[2]}; break;
            case Track::Morph:
                if (t.joint == surface.skin.owner) morph.assign(v, v + morph.size());
                break;
        }
    }
    const Vertex& source = surface.vertices[vertex];
    XMVECTOR position = XMVectorSet(source.x, source.y, source.z, 1);
    for (std::size_t k = 0; k < morph.size(); ++k) {
        const Vec3& d = surface.skin.morphs[k][vertex];
        position = XMVectorAdd(position, XMVectorScale(XMVectorSet(d[0], d[1], d[2], 0), morph[k]));
    }
    float height = 0;
    for (std::size_t k = 0; k < 4; ++k) {
        const float weight = surface.skin.weights[vertex][k];
        if (weight == 0) continue;
        const std::size_t slot = surface.skin.jointIndices[vertex][k];
        XMMATRIX m = XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4*>(surface.skin.inverseBind[slot].data()));
        for (int j = surface.skin.joints[slot]; j >= 0; j = pose[std::size_t(j)].parent) {
            const Joint& p = pose[std::size_t(j)];
            m = m * XMMatrixScaling(p.scale[0], p.scale[1], p.scale[2]) *
                XMMatrixRotationQuaternion(XMVectorSet(p.rotation[0], p.rotation[1], p.rotation[2], p.rotation[3])) *
                XMMatrixTranslation(p.position[0], p.position[1], p.position[2]);
        }
        height += weight * (XMVectorGetY(XMVector3Transform(position, m)) * model.rootScale + model.rootPosition[1]);
    }
    return height;
}

void readMotion(std::istream& input, TpmModel& model) {
    const auto start = input.tellg();
    pets::MotionPlayer player;  // 検査と Idle の最初の姿勢は SDK に任せる
    player.load(input, model.surfaces);
    for (std::size_t i = 0; i < model.surfaces.size(); ++i) {
        Surface& s = model.surfaces[i];
        const Vertex* posed = player.vertices(i, s.vertices);
        if (posed != s.vertices.data()) s.posed.assign(posed, posed + s.vertices.size());
    }

    input.clear();
    input.seekg(start);
    MotionReader(input).read(model);
    const auto idle = std::find_if(model.clips.begin(), model.clips.end(),
                                   [&](const Clip& c) { return c.name == player.currentMotion(); });
    std::rotate(model.clips.begin(), idle, idle + 1);
    // 待機の名前を "Idle" にそろえる（シーンが名前で選べるように）。別の名前なら、写しを足す。
    std::string lower = model.clips.front().name;
    for (char& c : lower) if (c >= 'A' && c <= 'Z') c = char(c + ('a' - 'A'));
    if (lower != "idle") {
        model.clips.insert(model.clips.begin(), model.clips.front());
        model.clips.front().name = "Idle";
    }

    for (const Surface& s : model.surfaces) {
        if (s.posed.empty()) continue;
        model.rootPosition[1] -= idleHeight(model, s, 0) - s.posed[0].y;
        break;
    }
}

}  // namespace

TpmModel readTpm(std::istream& input) {
    require(readNumber(input) == kMagic);
    const std::uint32_t count = readNumber(input);
    require(count > 0 && count <= kMaxSurfaces);

    TpmModel model;
    std::uint32_t verticesLeft = kMaxVertices;
    for (std::uint32_t i = 0; i < count; ++i) model.surfaces.push_back(readSurface(input, verticesLeft));
    if (input.peek() != std::char_traits<char>::eof()) readMotion(input, model);
    return model;
}

}  // namespace xrpets
