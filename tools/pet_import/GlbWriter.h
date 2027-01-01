#pragma once
#include <cstdint>
#include <vector>

#include "TpmModel.h"

namespace xrpets {

// 書き出す座標（メートル）= (元の座標 - origin) * scale。
struct Frame {
    Vec3 origin;
    float scale;
    Vec3 apply(const Vec3& p) const {
        return {(p[0] - origin[0]) * scale, (p[1] - origin[1]) * scale, (p[2] - origin[2]) * scale};
    }
};
// 待機の姿勢で一番長い辺を longestMeters に、足元の中央を原点にする。
Frame fitFrame(const TpmModel& model, float longestMeters);

// 待機の姿勢で一番長い辺が longestMeters の GLB にする（原点 = 足元の中央）。
// 骨・重み・モーフと全部のモーションを、glTF のスキンとアニメーションとして残す。
std::vector<std::uint8_t> writeGlb(const TpmModel& model, float longestMeters);

}  // namespace xrpets
