#pragma once
#include <string>

#include "TpmModel.h"

namespace xrpets {

// なでたときの反応を "Touch" という名前のクリップで用意する（シーンがどのペットでも同じ名前で流せる）。
// ペットが Jump を持っていればその写し、無ければ待機に小さなジャンプを足したもの。
// 戻り値は元にしたモーションの名前（作ったものなら空）。
std::string addTouchClip(TpmModel& model);

// どのペットでも同じように動く、体全体だけの動きを足す（骨のあるペットでは待機に重ねる）。
//   Enjoy  … 気持ちよさそうに揺れる（くり返し）   Tickle … 小刻みに震える（くり返し）
//   Spin   … 少し浮いて 1 回転する
void addBodyClips(TpmModel& model);

}  // namespace xrpets
