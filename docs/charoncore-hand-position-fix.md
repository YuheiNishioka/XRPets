# CharonCore への修正指示書: 手の位置 x・y が読めない

CharonCore のプロジェクトで直すための指示書。これだけ読めば着手できるように書いてある。**CharonCore `3b9d660e` で修正済み**（2027-01-01）。
4 章の印は、XRPets で実際に確かめた項目。印の無い項目は、CharonCore の側で確かめたもの。

- 対象: CharonCore の `main`（`4aaa6be6`）
- 依頼元: XRPets。CharonCore の本体は変更しない
- 進め方: CharonCore の `CLAUDE.md` の規約に従う

## 1. 起きていること

計算式のセンサ `hand:<left|right>.x` と `hand:<left|right>.y`（握りの中心の位置）が常に 0 になり、次の警告が出る。

```
"hand:left.y": formulas do not read input - send it from an event (onHand -> setVar) and read var:<name> - reads 0
```

`tracked`・`z`・向き（`qw qx qy qz`）・速度（`vx vy vz`）では、この警告は出ない。`docs/dev/control.md` には、`x y z` は読めると書いてある。
`9f0f2b14` では読めていた。

XRPets では、手を振ったかどうかを手の高さ（`hand:….y`）で絞っているので、**HMD で手を振ってもペットが応えなくなる**。

## 2. 原因

`src/control/ControlSignals.cpp` の、`kind == "hand"` を読むところ。コントローラのボタンを計算式から読めなくする検査が、
位置の量より先に走る。

```cpp
if (pad::indexOf(pad::handButtons(), qty) >= 0 || pad::indexOf(pad::handAxes(), qty) >= 0) {
```

`handButtons()` には X ボタンと Y ボタンの名前 `x`・`y` がある。位置の `x`・`y` と同じ名前なので、位置までボタンとして断られる。

## 3. 直し方

センサとして読める量（`handSensors()` の表）にある名前は、この検査から外す。位置を先に調べ、表に無い名前だけを
「ボタンは onHand で受ける」と案内する。

- `hand:left.x`・`hand:left.y` は、いつも握りの位置を指す。X・Y ボタンは `onHand` の `button="x"`・`button="y"` だけで受ける
- `grab`・`trigger`・`a`・`b`・`stickx` などは、いまのまま警告を出して 0 を読む

## 4. 確かめること

- [x] `hand:left.x y z` と `hand:right.x y z` を読む計算式で、警告が出ない
- [ ] 手の位置を台本の値で流すと、計算式の `x y z` がその値になる
- [x] `hand:left.grab`・`hand:left.a`・`hand:left.triggervalue` は、これまでどおり警告が出て 0 になる
- [ ] `onHand` の `button="x"`・`button="y"` は、これまでどおり発火する
