#include "GlbWriter.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>
#include <stb_image_write.h>

namespace xrpets {
namespace {

using nlohmann::json;
using Bytes = std::vector<std::uint8_t>;

constexpr int kFloat = 5126, kUnsignedInt = 5125, kUnsignedByte = 5121;
constexpr int kArrayBuffer = 34962, kElementArrayBuffer = 34963;

void append(Bytes& out, const void* data, std::size_t size) {
    const auto* p = static_cast<const std::uint8_t*>(data);
    out.insert(out.end(), p, p + size);
}

void appendU32(Bytes& out, std::uint32_t value) { append(out, &value, sizeof(value)); }

void pad4(Bytes& out, std::uint8_t fill) {
    while (out.size() % 4 != 0) out.push_back(fill);
}

// bufferView を 1 つ足して番号を返す。
int addView(json& doc, Bytes& bin, const void* data, std::size_t size, int target) {
    pad4(bin, 0);
    json view = {{"buffer", 0}, {"byteOffset", bin.size()}, {"byteLength", size}};
    if (target) view["target"] = target;
    append(bin, data, size);
    doc["bufferViews"].push_back(std::move(view));
    return int(doc["bufferViews"].size()) - 1;
}

int addAccessor(json& doc, json accessor) {
    doc["accessors"].push_back(std::move(accessor));
    return int(doc["accessors"].size()) - 1;
}

Bytes encodePng(const Surface& s) {
    Bytes rgb(std::size_t(s.width) * s.height * 3);
    for (std::size_t i = 0, n = rgb.size() / 3; i < n; ++i) {
        rgb[i * 3] = s.bgra[i * 4 + 2];
        rgb[i * 3 + 1] = s.bgra[i * 4 + 1];
        rgb[i * 3 + 2] = s.bgra[i * 4];
    }
    Bytes png;
    const auto sink = [](void* context, void* data, int size) {
        append(*static_cast<Bytes*>(context), data, std::size_t(size));
    };
    if (!stbi_write_png_to_func(sink, &png, int(s.width), int(s.height), 3, rgb.data(), int(s.width) * 3))
        throw std::runtime_error("could not encode a texture");
    return png;
}

struct Bounds {
    float low[3], high[3];
    Bounds() {
        std::fill(low, low + 3, std::numeric_limits<float>::max());
        std::fill(high, high + 3, std::numeric_limits<float>::lowest());
    }
    void add(const float* p) {
        for (int k = 0; k < 3; ++k) {
            low[k] = std::min(low[k], p[k]);
            high[k] = std::max(high[k], p[k]);
        }
    }
};

class Writer {
public:
    Writer(const TpmModel& model, float longestMeters) : model_(model), frame_(fitFrame(model, longestMeters)) {
        doc_ = json::parse(R"({
            "asset": {"version": "2.0", "generator": "XRPets pet_import"},
            "scene": 0,
            "scenes": [{"nodes": [0]}],
            "nodes": [{"name": "pet", "children": []}],
            "samplers": [{"magFilter": 9729, "minFilter": 9987}]
        })");
        if (!model.joints.empty()) addSkeleton();
        for (std::size_t i = 0; i < model.surfaces.size(); ++i) addSurface(i);
        addAnimations();
        pad4(bin_, 0);
        doc_["buffers"].push_back({{"byteLength", bin_.size()}});
    }

    Bytes finish() const;

private:
    // components = 1 要素の float の数。withRange は min / max を書く（glTF が位置と時刻に求める）。
    int floats(const std::vector<float>& data, int components, int target, bool withRange = false) {
        static const char* const kTypes[] = {"", "SCALAR", "VEC2", "VEC3", "VEC4"};
        const int view = addView(doc_, bin_, data.data(), data.size() * sizeof(float), target);
        const auto width = std::size_t(components);
        json accessor = {{"bufferView", view}, {"componentType", kFloat}, {"count", data.size() / width},
                         {"type", components == 16 ? "MAT4" : kTypes[components]}};
        if (withRange) {
            std::vector<float> low(data.begin(), data.begin() + components), high = low;
            for (std::size_t i = 0; i < data.size(); ++i) {
                low[i % width] = std::min(low[i % width], data[i]);
                high[i % width] = std::max(high[i % width], data[i]);
            }
            accessor["min"] = low;
            accessor["max"] = high;
        }
        return addAccessor(doc_, std::move(accessor));
    }

    int addNode(json node) {
        doc_["nodes"].push_back(std::move(node));
        return int(doc_["nodes"].size()) - 1;
    }

    void addSkeleton() {
        // 骨の木の根元。元の大きさと位置を、書き出す座標に直したもの。
        const float scale = model_.rootScale * frame_.scale;
        const int rig = addNode({{"name", "rig"}, {"translation", frame_.apply(model_.rootPosition)},
                                 {"scale", Vec3{scale, scale, scale}}});
        doc_["nodes"][0]["children"].push_back(rig);
        firstJoint_ = rig + 1;
        for (std::size_t i = 0; i < model_.joints.size(); ++i) {
            const Joint& j = model_.joints[i];
            addNode({{"name", "joint" + std::to_string(i)}, {"translation", j.position},
                     {"rotation", j.rotation}, {"scale", j.scale}});
        }
        for (std::size_t i = 0; i < model_.joints.size(); ++i) {
            const int parent = model_.joints[i].parent;
            doc_["nodes"][std::size_t(parent < 0 ? rig : firstJoint_ + parent)]["children"].push_back(firstJoint_ + int(i));
        }
    }

    int addSkin(const Skin& skin) {
        std::vector<float> matrices;
        matrices.reserve(skin.joints.size() * 16);
        for (std::array<float, 16> m : skin.inverseBind) {
            // 頂点を書き出す座標へ直したぶんを、先に元へ戻す。
            for (std::size_t r = 0; r < 4; ++r) {
                for (std::size_t c = 0; c < 3; ++c) m[12 + r] += frame_.origin[c] * m[c * 4 + r];
                for (std::size_t c = 0; c < 3; ++c) m[c * 4 + r] /= frame_.scale;
            }
            matrices.insert(matrices.end(), m.begin(), m.end());
        }
        json joints = json::array();
        for (int j : skin.joints) joints.push_back(firstJoint_ + j);
        doc_["skins"].push_back({{"inverseBindMatrices", floats(matrices, 16, 0)}, {"joints", joints}});
        return int(doc_["skins"].size()) - 1;
    }

    int addMaterial(const Surface& s) {
        const Bytes png = encodePng(s);
        const int image = int(doc_["images"].size());
        doc_["images"].push_back({{"bufferView", addView(doc_, bin_, png.data(), png.size(), 0)},
                                  {"mimeType", "image/png"}});
        doc_["textures"].push_back({{"source", image}, {"sampler", 0}});
        // TPM1 は基本色しか持たない。glTF の既定は金属なので、つや消しの非金属と明示する。
        doc_["materials"].push_back({{"pbrMetallicRoughness",
                                      {{"baseColorTexture", {{"index", image}}},
                                       {"metallicFactor", 0.0},
                                       {"roughnessFactor", 0.8}}}});
        return image;
    }

    void addSurface(std::size_t index) {
        const Surface& s = model_.surfaces[index];
        const std::size_t n = s.vertices.size();
        std::vector<float> positions, normals, uvs;
        positions.reserve(n * 3);
        normals.reserve(n * 3);
        uvs.reserve(n * 2);
        for (const Vertex& v : s.vertices) {
            const Vec3 p = frame_.apply({v.x, v.y, v.z});
            positions.insert(positions.end(), p.begin(), p.end());
            const float length = std::sqrt(v.nx * v.nx + v.ny * v.ny + v.nz * v.nz);
            if (length > 1e-6f) normals.insert(normals.end(), {v.nx / length, v.ny / length, v.nz / length});
            else normals.insert(normals.end(), {0.0f, 1.0f, 0.0f});
            uvs.insert(uvs.end(), {v.u, v.v});
        }
        json primitive;
        json& attributes = primitive["attributes"];
        attributes["POSITION"] = floats(positions, 3, kArrayBuffer, true);
        attributes["NORMAL"] = floats(normals, 3, kArrayBuffer);
        attributes["TEXCOORD_0"] = floats(uvs, 2, kArrayBuffer);
        const int indexView = addView(doc_, bin_, s.indices.data(), s.indices.size() * 4, kElementArrayBuffer);
        primitive["indices"] = addAccessor(doc_, {{"bufferView", indexView}, {"componentType", kUnsignedInt},
                                                  {"count", s.indices.size()}, {"type", "SCALAR"}});
        primitive["material"] = addMaterial(s);

        const std::string name = "surface" + std::to_string(index);
        json mesh = {{"name", name}}, node = {{"name", name}, {"mesh", index}};
        if (s.skin.owner >= 0) {
            const Skin& skin = s.skin;
            const int view = addView(doc_, bin_, skin.jointIndices.data(), n * 4, kArrayBuffer);
            attributes["JOINTS_0"] = addAccessor(doc_, {{"bufferView", view}, {"componentType", kUnsignedByte},
                                                        {"count", n}, {"type", "VEC4"}});
            std::vector<float> weights;
            weights.reserve(n * 4);
            for (const Vec4& w : skin.weights) weights.insert(weights.end(), w.begin(), w.end());
            attributes["WEIGHTS_0"] = floats(weights, 4, kArrayBuffer);
            for (const auto& deltas : skin.morphs) {
                std::vector<float> moved;
                moved.reserve(n * 3);
                for (const Vec3& d : deltas)
                    for (float f : d) moved.push_back(f * frame_.scale);
                primitive["targets"].push_back({{"POSITION", floats(moved, 3, kArrayBuffer, true)}});
            }
            if (!skin.morphs.empty()) mesh["weights"] = std::vector<float>(skin.morphs.size(), 0.0f);
            node["skin"] = addSkin(skin);
        }
        mesh["primitives"].push_back(std::move(primitive));
        doc_["meshes"].push_back(std::move(mesh));
        const int added = addNode(std::move(node));
        surfaceNodes_.push_back(added);
        doc_["nodes"][0]["children"].push_back(added);
    }

    // 動かさないときの値（クリップに無いトラックを埋める）。
    std::vector<float> restValue(int joint, Track::Kind kind) const {
        if (joint == kWholePet) {
            if (kind == Track::Rotation) return {0, 0, 0, 1};
            return std::vector<float>(3, kind == Track::Scale ? 1.0f : 0.0f);
        }
        const Joint& j = model_.joints[std::size_t(joint)];
        switch (kind) {
            case Track::Position: return {j.position.begin(), j.position.end()};
            case Track::Rotation: return {j.rotation.begin(), j.rotation.end()};
            case Track::Scale: return {j.scale.begin(), j.scale.end()};
            case Track::Morph: break;
        }
        for (const Surface& s : model_.surfaces)
            if (s.skin.owner == joint) return std::vector<float>(s.skin.morphs.size(), 0.0f);
        return {};
    }

    void addAnimations() {
        // どのクリップにも同じトラックの組を書く。再生側（gltfio）は、クリップに無いトラックを
        // 元へ戻さず前の姿勢のまま残すため。
        std::set<std::pair<int, Track::Kind>> used;
        for (const Clip& clip : model_.clips)
            for (const Track& t : clip.tracks) used.insert({t.joint, t.kind});

        for (const Clip& clip : model_.clips) {
            const float end = std::max(clip.duration, 1.0f / 30);  // 長さ 0 の静止ポーズも再生できる長さに
            json animation = {{"name", clip.name}, {"channels", json::array()}, {"samplers", json::array()}};
            std::map<std::vector<float>, int> times;  // 同じ時刻の並びは 1 回だけ書く
            const auto add = [&](const Track& t) {
                auto it = times.find(t.times);
                if (it == times.end()) it = times.emplace(t.times, floats(t.times, 1, 0, true)).first;
                static const int kWidths[] = {3, 4, 3, 1};
                static const char* const kPaths[] = {"translation", "rotation", "scale", "weights"};
                animation["samplers"].push_back({{"input", it->second},
                                                 {"output", floats(t.values, kWidths[t.kind], 0)},
                                                 {"interpolation", t.step ? "STEP" : "LINEAR"}});
                const int sampler = int(animation["samplers"].size()) - 1;
                const auto channel = [&](int node) {
                    animation["channels"].push_back(
                        {{"sampler", sampler}, {"target", {{"node", node}, {"path", kPaths[t.kind]}}}});
                };
                if (t.kind != Track::Morph) {
                    channel(t.joint == kWholePet ? 0 : firstJoint_ + t.joint);
                    return;
                }
                for (std::size_t i = 0; i < surfaceNodes_.size(); ++i)
                    if (model_.surfaces[i].skin.owner == t.joint) channel(surfaceNodes_[i]);
            };
            auto missing = used;
            for (Track t : clip.tracks) {
                missing.erase({t.joint, t.kind});
                if (t.kind == Track::Morph && t.values.empty()) continue;
                if (t.times.size() == 1) {  // キー 1 個は gltfio が読み飛ばすので、一定の 2 個にする
                    t.times = {0, end};
                    const std::vector<float> value = t.values;
                    t.values.insert(t.values.end(), value.begin(), value.end());
                }
                add(t);
            }
            for (const auto& [joint, kind] : missing) {
                Track t;
                t.joint = joint;
                t.kind = kind;
                t.times = {0, end};
                t.values = restValue(joint, kind);
                const std::vector<float> value = t.values;
                t.values.insert(t.values.end(), value.begin(), value.end());
                add(t);
            }
            doc_["animations"].push_back(std::move(animation));
        }
    }

    const TpmModel& model_;
    const Frame frame_;
    json doc_;
    Bytes bin_;
    int firstJoint_ = 0;
    std::vector<int> surfaceNodes_;
};

Bytes Writer::finish() const {
    const std::string text = doc_.dump();
    Bytes chunk(text.begin(), text.end());
    pad4(chunk, ' ');

    Bytes glb;
    glb.reserve(28 + chunk.size() + bin_.size());
    appendU32(glb, 0x46546C67);  // "glTF"
    appendU32(glb, 2);
    appendU32(glb, std::uint32_t(28 + chunk.size() + bin_.size()));
    appendU32(glb, std::uint32_t(chunk.size()));
    appendU32(glb, 0x4E4F534A);  // "JSON"
    append(glb, chunk.data(), chunk.size());
    appendU32(glb, std::uint32_t(bin_.size()));
    appendU32(glb, 0x004E4942);  // "BIN"
    append(glb, bin_.data(), bin_.size());
    return glb;
}

}  // namespace

Frame fitFrame(const TpmModel& model, float longestMeters) {
    Bounds all;
    for (const Surface& s : model.surfaces)
        for (const Vertex& v : s.visible()) all.add(&v.x);
    const float longest = std::max({all.high[0] - all.low[0], all.high[1] - all.low[1], all.high[2] - all.low[2]});
    if (!(longest > 1e-6f) || !std::isfinite(longest)) throw std::runtime_error("the pet has no size");
    return {{(all.low[0] + all.high[0]) / 2, all.low[1], (all.low[2] + all.high[2]) / 2}, longestMeters / longest};
}

std::vector<std::uint8_t> writeGlb(const TpmModel& model, float longestMeters) {
    return Writer(model, longestMeters).finish();
}

}  // namespace xrpets
