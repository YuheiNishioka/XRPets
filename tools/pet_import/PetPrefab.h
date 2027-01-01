#pragma once
#include <string>

#include "TpmModel.h"

namespace xrpets {

// ペットを置くための CharonCore のプレハブ（assets/prefabs/pet.xml）。writeGlb と同じ大きさで、
// 手やマウスが触れる見えない箱を体の形に沿って重ねる（glTF の形そのものには当たらない）。
std::string writePetPrefab(const TpmModel& model, float longestMeters);

}  // namespace xrpets
