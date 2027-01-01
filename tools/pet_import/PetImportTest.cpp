// TPM1 / MOT1 の読み込みと GLB の書き出しのテスト。
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "GlbWriter.h"
#include "PetPrefab.h"
#include "SamplePet.h"
#include "TouchClip.h"
#include "TpmModel.h"

namespace {

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
            std::exit(1); \
        } \
    } while (false)

struct Writer {
    std::string data;
    template <class T> Writer& put(T value) {
        data.append(reinterpret_cast<const char*>(&value), sizeof(value));
        return *this;
    }
    Writer& ints(std::initializer_list<std::int32_t> values) {
        for (auto v : values) put(v);
        return *this;
    }
    Writer& floats(std::initializer_list<float> values) {
        for (auto v : values) put(v);
        return *this;
    }
};

// 三角形 2 枚の面 1 つ（頂点 3〜5 は上に 20 ずれた三角形）。
Writer tpm() {
    Writer w;
    w.put(std::uint32_t(0x314D5054)).ints({1, 6, 6, 1, 1});
    for (int i = 0; i < 6; ++i) {
        const float x = i % 3 == 1 ? 10.0f : 0.0f, y = (i % 3 == 2 ? 10.0f : 0.0f) + (i < 3 ? 0.0f : 20.0f);
        w.floats({x, y, 0, 0, 0, 1, 0, 0});
    }
    w.ints({0, 1, 2, 3, 4, 5});
    w.put(std::uint32_t(0xFF102030));  // BGRA = 30 20 10 FF（赤 0x10・緑 0x20・青 0x30）
    return w;
}

// 頂点 3〜5 を骨 1 に付け、Idle で骨 1 を (+5, 0, Unity の -7 = glTF の +7) 動かす。
Writer animatedTpm() {
    Writer w = tpm();
    w.put(std::uint32_t(0x31544f4d)).ints({2}).floats({0, 0, 0, 1});
    for (int parent : {-1, 0}) w.ints({parent}).floats({0, 0, 0, 0, 0, 0, 1, 1, 1, 1});
    w.ints({0, 2});
    for (int joint : {0, 1}) w.ints({joint}).floats({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
    for (int i = 0; i < 6; ++i) w.put(std::uint32_t(i < 3 ? 0 : 1)).floats({1, 0, 0, 0});
    w.ints({0});     // モーフ無し
    w.ints({1, 4});  // クリップ 1 つ、名前 4 文字
    w.data += "Idle";
    w.ints({1, 1, 0, 3}).put(std::uint8_t(0)).ints({2}).floats({0, 1, 5, 0, -7, 0, 0, 0});
    return w;
}

// 変換の全部を通すデータ: 根元のずれと大きさ、斜めの骨、複数の骨の重み、モーフ、STEP、キー 1 個、
// 片方のクリップにしか無いトラック。待機は 2 番目に入っている。
Writer richTpm() {
    Writer w = tpm();
    const float h = 0.70710678f;
    w.put(std::uint32_t(0x31544f4d)).ints({3}).floats({3, -2, 4, 1.5f});
    w.ints({-1}).floats({1, 2, 3, 0, h, 0, h, 1, 1, 1});
    w.ints({0}).floats({0, 5, -2, h, 0, 0, h, 1, 2, 1});
    w.ints({1}).floats({2, 0, 1, 0.6f, 0, 0, 0.8f, 1, 1, 0.5f});
    w.ints({0, 3});
    w.ints({0}).floats({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 1, 2, 3, 1});
    w.ints({1}).floats({0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, 0, -2, 1, 4, 1});
    w.ints({2}).floats({1, 0, 0, 0, 0, 0.8f, 0.6f, 0, 0, -0.6f, 0.8f, 0, 5, 0, -1, 1});
    for (int i = 0; i < 6; ++i) w.put(std::uint32_t(0x00020100)).floats({0.5f, 0.1f * i, 0.5f - 0.1f * i, 0});
    w.ints({1});
    for (int i = 0; i < 6; ++i) w.floats({0.5f * i, -1, 2});
    w.ints({2});
    w.ints({4}).data += "Jump";
    w.ints({2});
    w.ints({0, 0, 3}).put(std::uint8_t(0)).ints({3}).floats({0, 0.4f, 1, 1, 2, 3, 4, 9, -3, 1, 2, 3});
    w.ints({2, 1, 4}).put(std::uint8_t(1)).ints({2}).floats({0, 0.5f, 0, 0, 0, 1, h, h, 0, 0});
    w.ints({4}).data += "IDLE";
    w.ints({3});
    w.ints({1, 1, 4}).put(std::uint8_t(0)).ints({2}).floats({0, 2, 0, 0, h, h, 0.6f, 0, 0, 0.8f});
    w.ints({1, 2, 3}).put(std::uint8_t(0)).ints({1}).floats({0.5f, 2, 1, 3});
    w.ints({0, 3, 1}).put(std::uint8_t(0)).ints({2}).floats({0.5f, 1.5f, 0, 1});
    return w;
}

xrpets::TpmModel read(const std::string& data) {
    std::istringstream input(data);
    return xrpets::readTpm(input);
}

bool rejects(const std::string& data) {
    try {
        read(data);
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

bool near(float a, float b) { return std::abs(a - b) < 1e-4f; }

void readsPlainMesh() {
    const auto model = read(tpm().data);
    CHECK(model.surfaces.size() == 1 && model.clips.empty() && model.joints.empty());
    CHECK(model.surfaces[0].vertices.size() == 6 && model.surfaces[0].indices.size() == 6);
}

void appliesIdlePose() {
    const auto model = read(animatedTpm().data);
    CHECK(model.clips.size() == 1 && model.clips[0].name == "Idle");
    const auto& v = model.surfaces[0].posed;
    CHECK(v.size() == 6);
    CHECK(near(v[0].x, 0) && near(v[0].y, 0) && near(v[0].z, 0));
    CHECK(near(v[3].x, 5) && near(v[3].y, 20) && near(v[3].z, 7));
}

void rejectsBrokenData() {
    CHECK(rejects(""));
    for (const std::string& good : {tpm().data, animatedTpm().data, richTpm().data}) {
        const std::size_t end = good.size() - 1;
        CHECK(rejects(good.substr(0, end)));
    }
    std::string badIndex = tpm().data;
    badIndex[24 + 6 * 32] = 6;  // 頂点は 0〜5
    CHECK(rejects(badIndex));
    std::string badMagic = tpm().data;
    badMagic[0] = 'X';
    CHECK(rejects(badMagic));
}

// 書き出した GLB。中身は書き出し側のコードを使わずに読む。
struct Glb {
    nlohmann::json doc;
    std::vector<std::uint8_t> bin;

    explicit Glb(const std::vector<std::uint8_t>& glb) {
        const auto u32 = [&](std::size_t at) {
            std::uint32_t value;
            std::memcpy(&value, glb.data() + at, 4);
            return value;
        };
        CHECK(glb.size() % 4 == 0 && u32(0) == 0x46546C67 && u32(4) == 2 && u32(8) == glb.size());
        const std::size_t jsonSize = u32(12), binStart = 28 + jsonSize;
        CHECK(jsonSize % 4 == 0 && u32(binStart - 8) == glb.size() - binStart);
        doc = nlohmann::json::parse(glb.begin() + 20, glb.begin() + 20 + std::ptrdiff_t(jsonSize));
        bin.assign(glb.begin() + std::ptrdiff_t(binStart), glb.end());
        for (const auto& view : doc["bufferViews"]) {
            CHECK(view["byteOffset"].get<std::size_t>() % 4 == 0);
            CHECK(view["byteOffset"].get<std::size_t>() + view["byteLength"].get<std::size_t>() <= bin.size());
        }
    }

    const std::uint8_t* bytes(int accessor) const {
        return bin.data() + doc["bufferViews"][doc["accessors"][accessor]["bufferView"].get<int>()]["byteOffset"].get<int>();
    }
    std::vector<float> floats(int accessor) const {
        const auto& a = doc["accessors"][accessor];
        CHECK(a["componentType"] == 5126);
        const std::string type = a["type"];
        const std::size_t width = type == "SCALAR" ? 1 : type == "MAT4" ? 16 : std::size_t(type[3] - '0');
        std::vector<float> out(a["count"].get<std::size_t>() * width);
        std::memcpy(out.data(), bytes(accessor), out.size() * 4);
        return out;
    }

    // glTF の仕様どおりに、クリップ clip の時刻 t の頂点を全部の面について求める。
    std::vector<std::vector<float>> play(std::size_t clip, float t) const {
        using namespace DirectX;
        auto nodes = doc["nodes"];
        for (const auto& c : doc["animations"][clip]["channels"]) {
            const auto& sampler = doc["animations"][clip]["samplers"][c["sampler"].get<int>()];
            const auto times = floats(sampler["input"]), values = floats(sampler["output"]);
            CHECK(times.size() >= 2);
            const std::size_t width = values.size() / times.size();
            std::size_t a = 0;
            while (a + 1 < times.size() && times[a + 1] <= t) ++a;
            const std::size_t b = a + 1 == times.size() || t <= times[a] || sampler["interpolation"] == "STEP" ? a : a + 1;
            const float u = a == b ? 0 : (t - times[a]) / (times[b] - times[a]);
            std::vector<float> value(width);
            for (std::size_t k = 0; k < width; ++k)
                value[k] = values[a * width + k] * (1 - u) + values[b * width + k] * u;
            const std::string path = c["target"]["path"];
            if (path == "rotation") {
                const auto load = [&](std::size_t i) { return XMLoadFloat4(reinterpret_cast<const XMFLOAT4*>(&values[i * 4])); };
                XMStoreFloat4(reinterpret_cast<XMFLOAT4*>(value.data()), XMQuaternionSlerp(load(a), load(b), u));
            }
            nodes[c["target"]["node"].get<int>()][path] = value;
        }
        std::vector<XMMATRIX> world(nodes.size(), XMMatrixIdentity());
        const std::function<void(int, XMMATRIX)> walk = [&](int i, XMMATRIX parent) {
            const auto p = nodes[i].value("translation", std::vector<float>{0, 0, 0});
            const auto q = nodes[i].value("rotation", std::vector<float>{0, 0, 0, 1});
            const auto s = nodes[i].value("scale", std::vector<float>{1, 1, 1});
            world[std::size_t(i)] = XMMatrixScaling(s[0], s[1], s[2]) *
                                    XMMatrixRotationQuaternion(XMVectorSet(q[0], q[1], q[2], q[3])) *
                                    XMMatrixTranslation(p[0], p[1], p[2]) * parent;
            if (nodes[i].contains("children"))
                for (int child : nodes[i]["children"]) walk(child, world[std::size_t(i)]);
        };
        walk(0, XMMatrixIdentity());

        std::vector<std::vector<float>> out(doc["meshes"].size());
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            const auto& node = nodes[i];
            if (!node.contains("mesh")) continue;
            const auto& mesh = doc["meshes"][node["mesh"].get<int>()];
            const auto& primitive = mesh["primitives"][0];
            auto positions = floats(primitive["attributes"]["POSITION"]);
            if (primitive.contains("targets")) {
                const auto& weights = node.contains("weights") ? node["weights"] : mesh["weights"];
                for (std::size_t m = 0; m < primitive["targets"].size(); ++m) {
                    const auto deltas = floats(primitive["targets"][m]["POSITION"]);
                    for (std::size_t k = 0; k < deltas.size(); ++k) positions[k] += weights[m].get<float>() * deltas[k];
                }
            }
            if (node.contains("skin")) {
                const auto& skin = doc["skins"][node["skin"].get<int>()];
                const auto inverse = floats(skin["inverseBindMatrices"]);
                const auto weights = floats(primitive["attributes"]["WEIGHTS_0"]);
                const std::uint8_t* joints = bytes(primitive["attributes"]["JOINTS_0"]);
                for (std::size_t v = 0; v < positions.size() / 3; ++v) {
                    const auto p = XMVectorSet(positions[v * 3], positions[v * 3 + 1], positions[v * 3 + 2], 1);
                    auto sum = XMVectorZero();
                    for (std::size_t k = 0; k < 4; ++k) {
                        const std::size_t j = joints[v * 4 + k];
                        const auto m = XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4*>(&inverse[j * 16])) *
                                       world[skin["joints"][j].get<std::size_t>()];
                        sum = XMVectorAdd(sum, XMVectorScale(XMVector3Transform(p, m), weights[v * 4 + k]));
                    }
                    XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(&positions[v * 3]), sum);
                }
            } else {
                for (std::size_t v = 0; v < positions.size(); v += 3) {
                    auto* p = reinterpret_cast<XMFLOAT3*>(&positions[v]);
                    XMStoreFloat3(p, XMVector3Transform(XMLoadFloat3(p), world[i]));
                }
            }
            out[node["mesh"].get<std::size_t>()] = positions;
        }
        return out;
    }
};

void writesValidGlb() {
    const Glb glb(xrpets::writeGlb(read(tpm().data), 0.5f));
    CHECK(glb.doc["scenes"][0]["nodes"][0] == 0 && glb.doc["nodes"][0]["children"][0] == 1);
    CHECK(glb.doc["nodes"][1]["mesh"] == 0 && !glb.doc.contains("animations") && !glb.doc.contains("skins"));
    // 高さ 30 が 0.5 m、幅 10 が足元の中央にそろう。
    const auto& primitive = glb.doc["meshes"][0]["primitives"][0];
    const auto& position = glb.doc["accessors"][primitive["attributes"]["POSITION"].get<int>()];
    CHECK(near(position["min"][1], 0) && near(position["max"][1], 0.5f));
    CHECK(near(position["min"][0], -0.5f / 6) && near(position["max"][0], 0.5f / 6));
    CHECK(glb.doc["images"][0]["mimeType"] == "image/png");
}

// 書き出した GLB の動きが、SDK の MotionPlayer と全部の時刻・頂点で一致する。
void animationMatchesSdk(const std::string& data) {
    const auto model = read(data);
    const Glb glb(xrpets::writeGlb(model, 0.5f));
    CHECK(glb.doc["animations"].size() == model.clips.size());

    float low[3] = {1e9f, 1e9f, 1e9f}, high[3] = {-1e9f, -1e9f, -1e9f};
    for (const auto& s : model.surfaces)
        for (const auto& v : s.visible())
            for (int k = 0; k < 3; ++k) low[k] = std::min(low[k], (&v.x)[k]), high[k] = std::max(high[k], (&v.x)[k]);
    const float scale = 0.5f / std::max({high[0] - low[0], high[1] - low[1], high[2] - low[2]});
    const float origin[3] = {(low[0] + high[0]) / 2, low[1], (low[2] + high[2]) / 2};

    std::istringstream input(data);
    const auto motion = data.find("MOT1");
    CHECK(motion != std::string::npos);
    input.seekg(std::streamoff(motion));
    pets::MotionPlayer player;
    player.load(input, model.surfaces);

    for (std::size_t c = 0; c < model.clips.size(); ++c) {
        const auto& clip = model.clips[c];
        CHECK(glb.doc["animations"][c]["name"] == clip.name);
        const float step = clip.duration / 7;
        for (int i = 0; i < 7; ++i) {
            player.update(model.surfaces, clip.name, true, int(c) + 1, i == 0 ? 0 : step);
            const auto actual = glb.play(c, step * i);
            for (std::size_t s = 0; s < model.surfaces.size(); ++s) {
                const auto& bind = model.surfaces[s].vertices;
                const auto* expected = player.vertices(s, bind);
                for (std::size_t v = 0; v < bind.size(); ++v)
                    for (std::size_t k = 0; k < 3; ++k)
                        CHECK(std::abs(actual[s][v * 3 + k] - ((&expected[v].x)[k] - origin[k]) * scale) < 2e-5f);
            }
        }
    }
}

// 再生側（gltfio）はクリップに無いトラックを前の姿勢のまま残すので、どのクリップも同じ組を動かす。
void everyClipDrivesTheSameTargets() {
    const Glb glb(xrpets::writeGlb(read(richTpm().data), 0.5f));
    std::vector<std::set<std::string>> targets;
    for (const auto& animation : glb.doc["animations"]) {
        targets.emplace_back();
        for (const auto& c : animation["channels"]) CHECK(targets.back().insert(c["target"].dump()).second);
    }
    CHECK(targets.size() == 2 && targets[0].size() == 5 && targets[0] == targets[1]);
}

void keepsIdleFirst() {
    const auto model = read(richTpm().data);
    CHECK(model.clips.size() == 2 && model.clips[0].name == "IDLE" && model.clips[1].name == "Jump");
    // 待機という名前が無ければ、先頭のモーションを "Idle" としても入れる。
    std::string renamed = richTpm().data;
    renamed.replace(renamed.find("IDLE"), 4, "Walk");
    const auto other = read(renamed);
    CHECK(other.clips.size() == 3 && other.clips[0].name == "Idle" && other.clips[1].name == "Jump");
    CHECK(other.clips[0].duration == other.clips[1].duration);
}

void addsTouchReaction() {
    // Jump があればその写し。
    auto rich = read(richTpm().data);
    CHECK(xrpets::addTouchClip(rich) == "Jump" && rich.clips.size() == 3);
    CHECK(rich.clips[2].name == "Touch" && rich.clips[2].duration == rich.clips[1].duration);
    CHECK(xrpets::addTouchClip(rich) == "Touch" && rich.clips.size() == 3);

    // 無ければ、待機の途中までに跳ねる動きを足す。始まりと途中の体の形は待機と同じで、終わりは床に着く。
    auto idle = read(animatedTpm().data);
    CHECK(xrpets::addTouchClip(idle).empty() && idle.clips.size() == 2);
    const Glb glb(xrpets::writeGlb(idle, 0.5f));
    CHECK(near(idle.clips[1].duration, 0.8f));
    for (const auto& track : idle.clips[1].tracks) CHECK(track.times.back() <= 0.8f + 1e-6f);
    for (float t : {0.0f, 0.8f}) {
        const auto touch = glb.play(1, t), still = glb.play(0, t);
        for (std::size_t k = 0; k < still[0].size(); ++k) CHECK(near(touch[0][k], still[0][k]));
    }
    CHECK(glb.play(1, 0.36f)[0][1] > 0.04f);

    // 骨の無いペットも跳ねる。
    auto plain = read(tpm().data);
    CHECK(xrpets::addTouchClip(plain).empty() && plain.clips.size() == 1);
    CHECK(Glb(xrpets::writeGlb(plain, 0.5f)).play(0, 0.36f)[0][1] > 0.04f);
}

// 体全体の動きは、くり返しの端で跳ばず、骨の動きは待機のまま。
void addsBodyClips() {
    for (const bool boned : {true, false}) {
        auto model = boned ? xrpets::makeSamplePet() : read(tpm().data);
        const std::size_t before = model.clips.size();
        xrpets::addBodyClips(model);
        CHECK(model.clips.size() == before + 3);
        xrpets::addBodyClips(model);  // 同じ名前があれば足さない
        CHECK(model.clips.size() == before + 3);
        const Glb glb(xrpets::writeGlb(model, 0.5f));
        for (std::size_t c = before; c < model.clips.size(); ++c) {
            const auto& clip = model.clips[c];
            const auto start = glb.play(c, 0), end = glb.play(c, clip.duration), middle = glb.play(c, clip.duration * 0.46f);
            float moved = 0;
            for (std::size_t s = 0; s < start.size(); ++s)
                for (std::size_t k = 0; k < start[s].size(); ++k) {
                    if (clip.name != "Spin") CHECK(std::abs(start[s][k] - end[s][k]) < 1e-3f);
                    moved = std::max(moved, std::abs(start[s][k] - middle[s][k]));
                }
            CHECK(moved > 0.002f);
            if (boned && clip.name != "Spin") CHECK(near(clip.duration, model.clips[0].duration));
        }
        // 1 回転の終わりは始まりの向きに戻る。
        const std::size_t spin = before + 2;
        CHECK(model.clips[spin].name == "Spin");
        if (!boned) {
            const auto a = glb.play(spin, 0), b = glb.play(spin, 1);
            for (std::size_t k = 0; k < a[0].size(); ++k) CHECK(std::abs(a[0][k] - b[0][k]) < 1e-3f);
        }
    }
}

// 触れる箱が、体の全部の頂点を覆い、体からはみ出さない。
void prefabCoversThePet() {
    const auto model = xrpets::makeSamplePet();
    const auto prefabs = xrpets::writePetPrefabs(model, 0.5f);
    CHECK(prefabs.pet.find("anim=\"Idle\"") != std::string::npos);
    CHECK(xrpets::writePetPrefabs(read(tpm().data), 0.5f).pet.find("anim=") == std::string::npos);
    const auto count = [](const std::string& text, const char* word) {
        std::size_t n = 0;
        for (std::size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) ++n;
        return n;
    };
    CHECK(count(prefabs.pet, "collide=\"true\"") == 6);
    CHECK(count(prefabs.head, "type=\"box\"") == 2 && count(prefabs.body, "type=\"box\"") == 4);
    CHECK(count(prefabs.head + prefabs.body, "collide") == 0);
    const std::string xml = prefabs.head + prefabs.body;
    struct Box { float p[3], s[3]; };
    std::vector<Box> boxes;
    for (std::size_t at = xml.find("visible=\"false\""); at != std::string::npos; at = xml.find("visible=\"false\"", at + 1)) {
        Box b;
        CHECK(sscanf_s(xml.c_str() + at, "visible=\"false\" pos=\"%f %f %f\" size=\"%f %f %f\"", &b.p[0], &b.p[1],
                          &b.p[2], &b.s[0], &b.s[1], &b.s[2]) == 6);
        boxes.push_back(b);
    }
    CHECK(boxes.size() == 6);
    const xrpets::Frame frame = xrpets::fitFrame(model, 0.5f);
    float bottom = 1, top = -1;
    for (const auto& b : boxes) bottom = std::min(bottom, b.p[1] - b.s[1] / 2), top = std::max(top, b.p[1] + b.s[1] / 2);
    CHECK(std::abs(bottom) < 2e-3f && std::abs(top - 0.5f) < 2e-3f);
    for (const auto& s : model.surfaces)
        for (const auto& v : s.visible()) {
            const auto p = frame.apply({v.x, v.y, v.z});
            bool inside = false;
            for (const auto& b : boxes) {
                bool all = true;
                for (std::size_t k = 0; k < 3; ++k) all = all && std::abs(p[k] - b.p[k]) <= b.s[k] / 2 + 1e-3f;
                inside = inside || all;
            }
            CHECK(inside);
        }
}

void samplePetIsInRange() {
    const auto model = xrpets::makeSamplePet();
    CHECK(model.surfaces.size() == 5);
    const Glb glb(xrpets::writeGlb(model, 0.5f));
    CHECK(glb.doc["animations"][0]["name"] == "Idle");
    // 1 周の終わりは始まりと同じ姿勢で、途中は動いている。
    const auto start = glb.play(0, 0), middle = glb.play(0, 0.5f), end = glb.play(0, 4);
    float moved = 0;
    for (std::size_t s = 0; s < start.size(); ++s)
        for (std::size_t k = 0; k < start[s].size(); ++k) {
            CHECK(near(start[s][k], end[s][k]));
            moved = std::max(moved, std::abs(start[s][k] - middle[s][k]));
        }
    CHECK(moved > 0.01f && moved < 0.2f);
}

}  // namespace

int main() {
    readsPlainMesh();
    appliesIdlePose();
    rejectsBrokenData();
    writesValidGlb();
    animationMatchesSdk(animatedTpm().data);
    animationMatchesSdk(richTpm().data);
    everyClipDrivesTheSameTargets();
    keepsIdleFirst();
    addsTouchReaction();
    addsBodyClips();
    prefabCoversThePet();
    samplePetIsInRange();
    std::puts("pet_import tests passed");
}
