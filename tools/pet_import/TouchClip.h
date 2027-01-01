#pragma once
#include <string>

#include "TpmModel.h"

namespace xrpets {

// なでたときの反応を "Touch" という名前のクリップで用意する（シーンがどのペットでも同じ名前で流せる）。
// ペットが Jump を持っていればその写し、無ければ待機に小さなジャンプを足したもの。
// 戻り値は元にしたモーションの名前（作ったものなら空）。
std::string addTouchClip(TpmModel& model);

}  // namespace xrpets
