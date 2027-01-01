#pragma once
#include <string>

#include "TpmModel.h"

namespace xrpets {

// ペットを置くための CharonCore のプレハブ（assets/prefabs/<名前>.xml）。writeGlb と同じ大きさ。
// 手・マウス・ボールは glTF の形そのものには当たらないので、見えない箱を体の形に沿って重ねる。
struct PetPrefabs {
    std::string pet;   // pet: 見た目と、ボールが当たる箱
    std::string head;  // pet_head: なでると分かる箱（高さの上から 1/3）
    std::string body;  // pet_body: 同じく残り
};
PetPrefabs writePetPrefabs(const TpmModel& model, float longestMeters);

}  // namespace xrpets
