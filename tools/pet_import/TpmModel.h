#pragma once
// PetPicker.exe が渡す表示データ（TPM1 + 省略できる MOT1）を読んだもの。
//
// 形式の正は Pets SDK の Shared/PetPicker/Glb.cs・Motion.cs と C++/SDK/AccountPet.h・MotionPlayer.h。
// 座標は全部 glTF と同じ右手系・Y 上・+Z が正面にそろえてある（MOT1 は Unity の左手系で入っている）。
// 一番長い辺は 78、原点は足元の中央。
#include <array>
#include <cstdint>
#include <istream>
#include <string>
#include <vector>

#include "MotionPlayer.h"

namespace xrpets {

using Vertex = pets::MotionPlayer::Vertex;
using Vec3 = std::array<float, 3>;
using Vec4 = std::array<float, 4>;

struct Skin {
    int owner = -1;  // モーフの重みを持つ骨。-1 = 骨に付いていない面
    std::vector<int> joints;
    std::vector<std::array<float, 16>> inverseBind;  // joints と同じ並び。glTF と同じ列優先
    std::vector<std::array<std::uint8_t, 4>> jointIndices;  // 頂点ごと（joints の番号）
    std::vector<Vec4> weights;                              // 頂点ごと
    std::vector<std::vector<Vec3>> morphs;                  // モーフ → 頂点ごとのずれ
};

struct Surface {
    std::vector<Vertex> vertices;  // 骨を動かす前の形
    std::vector<Vertex> posed;     // Idle の最初の姿勢（骨に付いた面だけ。無ければ空）
    std::vector<std::uint32_t> indices;
    std::uint32_t width = 0, height = 0;
    std::vector<std::uint8_t> bgra;  // width * height * 4
    Skin skin;

    const std::vector<Vertex>& visible() const { return posed.empty() ? vertices : posed; }
};

struct Joint {
    int parent = -1;
    Vec3 position{};
    Vec4 rotation{0, 0, 0, 1};  // x y z w
    Vec3 scale{1, 1, 1};
};

constexpr int kWholePet = -1;

struct Track {
    enum Kind { Position, Rotation, Scale, Morph };
    int joint = 0;  // kWholePet = ペット全体（値は書き出す座標 = メートル。位置と大きさだけ）
    Kind kind = Position;
    bool step = false;
    std::vector<float> times, values;
};

struct Clip {
    std::string name;
    float duration = 0;
    std::vector<Track> tracks;
};

struct TpmModel {
    std::vector<Surface> surfaces;
    // ここから下は MOT1 があるときだけ。
    std::vector<Joint> joints;
    Vec3 rootPosition{};  // 骨の木全体に掛ける（大きさ → 位置の順）
    float rootScale = 1;
    std::vector<Clip> clips;  // 先頭が待機（Idle。無ければ元の先頭の写しをその名前で足す）
};

// 壊れた・範囲外のデータは std::runtime_error。input は読み直せること（ファイルか文字列）。
TpmModel readTpm(std::istream& input);

}  // namespace xrpets
