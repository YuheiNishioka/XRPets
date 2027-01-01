# CharonCore への実装指示書: glTF アニメーションの再生

CharonCore のプロジェクトで実装するための指示書。これだけ読めば着手できるように書いてある。

**段階 A は CharonCore `c99a5a12` で実装済み。** XRPets で 5 章の条件を確かめ、HMD での表示以外は満たしている
（2027-01-01）。段階 B（6 章）は未着手。

- 対象: CharonCore（`8c2dc0af` で確認。行番号ではなく関数名で場所を示す）、Filament / gltfio 1.81.2
- 依頼元: XRPets（つく～るPets のペットを XR で表示するアプリ）。XRPets は CharonCore をサブモジュールとして
  使うだけで、本体は変更しない
- 進め方: CharonCore の `CLAUDE.md` の規約に従う（日本語のコメント、英語のログ、スレッドの約束、説明は `docs/dev/` へ）

## 1. 目的

glTF に入っているアニメーション（骨・ノード・モーフ）を、シーンに置いたモデルで再生できるようにする。

いまの CharonCore は glTF を静的な形としてしか描かない。スキンの付いたモデルも、骨を動かす前の形のまま表示される。
そのため XRPets のペットは動かせない。

## 2. 範囲

| 段階 | 内容 | いつ |
|---|---|---|
| **A. 繰り返し再生** | 名前で選んだクリップを流し続ける | 今回 |
| **B. 切り替え** | 実行中の切り替え、なめらかなつなぎ、1 回だけの再生 | 触れ合いを作るとき（6 章） |

A だけで 1 つの変更として完結させる。B は A の設計を妨げないための参考で、今回は実装しない。

ペットに固有の機能は入れない。どのシーンの glTF でも使える機能にする。

## 3. 仕様（段階 A）

### 3.1 シーン文書

プレハブの部品に属性 `anim` を足す。

```xml
<asset>
  <mesh name="pet" file="models/xrpets/pet.glb" scale="1"/>
  <prefab name="pet">
    <part name="body" type="mesh" mesh="pet" anim="Idle" size="1 1 1"/>
  </prefab>
</asset>
```

**属性名 `anim` は変えないこと。** XRPets の `app/scenes/pet_room.xml` がこの名前で書いてある。

| 条件 | 動作 |
|---|---|
| 属性が無い・空 | 静止。**これまでと同じ絵になること** |
| 名前が一致 | そのクリップを、長さで繰り返す |
| 大文字小文字だけ違う | 一致とみなす（Pets SDK がそう扱う） |
| クリップが無い・長さが 0 | 英語で警告を 1 回出し、静止で描く |
| `type="mesh"` 以外に書いた | 読み込みの warnings に出して無視する |
| `.ply`（スプラット） | 「クリップが無い」と同じ扱い |

保存では、空なら属性を書かない。名前は最大 128 バイト（Pets SDK の上限。日本語もあり得る）。

### 3.2 時刻

`Scene::renderSimTime()`（描画する姿勢と同じ時刻）を使う。これで次が成り立つ。

- 一時停止で止まり、再開で続きから動く
- スローモーションに揃う
- エディタモードでは進まない

### 3.3 影響させないもの

- 物理、当たり判定、クリックの当たり、質量
- `anim` を使わない既存のシーンの見た目と速さ

## 4. 実装の指針

### 4.1 変更する場所

| ファイル | 内容 |
|---|---|
| `src/render/GltfLoader.{h,cpp}` | 名前 → クリップ番号、時刻 → 姿勢、`releaseInstance` での復帰。`WIZ_HAVE_GLTFIO` が無いビルドの空実装も足す |
| `src/render/Renderer.{h,cpp}` | 上の薄い包み。スプラットの番号（`isSplatId`）は「無い」を返す |
| `src/document/EditorTypes.h` | `PartDesc` に `anim`。`toJson` / `partFromJson` / `clampPart` |
| `src/document/SceneDocument.{h,cpp}` | `partElement` / `partFromXml` と、書式のコメント |
| `src/components/PrefabComponent.{h,cpp}` | `Slot` にクリップ番号を持つ。部品を作るときに 1 回だけ名前を引き、毎フレーム時刻を渡す |
| `src/components/EditorComponent.cpp` | `part.add` / `part.set` が通すキーの一覧に `anim` |
| `web/index.html`・`web/app.js` | Inspector の部品に入力欄（`type="mesh"` のときだけ表示） |
| `src/xrviewer/ViewerScene.cpp` | 物理なしの簡易ビューアは静止のままでよい。`skipped()` で「描いていない」と報告する |
| `docs/dev/prefab.md`・`files.md`・`status.md` | 説明 |

関数の形の例（名前は任せる）:

```cpp
// 無い・長さ 0 なら -1。
int  Renderer::modelInstanceClip(std::size_t index, const std::string& name) const;
// setModelInstanceTransform の後に、毎フレーム RENDER スレッドから呼ぶ。
void Renderer::setModelInstanceAnimation(std::size_t index, int clip, double seconds);
```

再生の中身は gltfio の `FilamentInstance::getAnimator()` を使い、`applyAnimation` → `updateBoneMatrices` の順に呼ぶ。

### 4.2 gltfio の落とし穴

1.81.2 のソースを読んで分かったもの。2 と 3 は試作で実際に起き、画面でも確認した。

1. **長さ 0 のクリップは時刻が NaN になる。** `applyAnimation` が長さで剰余を取るため。再生しない（3.1 の「無い」扱い）。
2. **モーフは 2 個目の実体から効かない。** モーフのデータは `loadResources` のときに在る実体にだけ渡され、後から
   `createInstance` した実体の中身は空のまま。骨は正しく動くので気づきにくい。
   - 必須: モーフを持つモデルの 2 個目を作るときに警告する（`RenderableManager::getMorphTargetCount` で分かる）
   - できれば: モーフを持つモデルの 2 個目以降は、アセットを読み直して実体を作る
3. **`releaseInstance` は実体を使い回す。** 動かした実体をそのまま返すと、次に静止で使う部品が途中の姿勢で現れる。
   返すときに次の 3 つを戻す。
   - 各ノードの local の変換（初めて動かす直前に控えておく。ルートは除く）
   - 骨（`Animator::resetBoneMatrices()`。一度も動かしていない実体と同じ状態になる）
   - モーフの重み（0 にする。glTF が別の初期値を持つ場合も、gltfio からは読み出せない）
4. **視錐台の判定は静止の形の箱で行われる。** 動きで箱の外へ出た体が、画面の端で消えるおそれがある。動かす実体は
   `RenderableManager::setCulling(ri, false)` にするか、箱を広げる。
5. **時刻は `double` のまま剰余を取ってから `float` にする。** 長く動かすと `float` では粗くなる。
6. **呼ぶ順は、姿勢 → アニメーション。** 骨の行列はその時点のワールド変換の逆行列を使う。返した直後の実体は
   スケール 0 なので、先に姿勢を入れないと逆行列が作れない。休ませた物（`Scene::renderHidden`）では呼ばなくてよい。
7. **キーが 1 個のトラックは読み飛ばされる。** XRPets の GLB は必ず 2 個以上書くので対応は不要。

## 5. 受け入れ条件（段階 A）

### 確認用のモデル

XRPets のビルド後に次で作れる（骨 9 本・モーフ 1 個・4 秒の `Idle`。まばたきは 2.4 秒のところで約 0.24 秒）。

```powershell
build\tools\Release\pet_import.exe --sample pet.glb
```

まばたきは一瞬なので、モーフの確認には、`Idle` を写してモーフの重みを常に 1 にしたクリップ（目を閉じたまま）を
足したモデルを使うと見やすい。

### 確認すること

- [x] `anim="Idle"` のモデルが窓モードと web モードで動き、4 秒の周のつなぎ目で跳ばない
- [x] 1 個目の実体でモーフが効く（目を閉じる）
- [x] `anim="idle"`（小文字）でも動く
- [x] `anim` なしと、無い名前は静止で、後者だけ警告が出る
- [x] 同じモデルを 4 個並べ、別々のクリップと静止を混ぜても互いに影響しない
- [x] 一時停止で完全に止まり、再開で動く
- [x] エディタで `anim` を空にすると、骨もモーフも静止の形へ戻る
- [x] Inspector で変えた値が `/scene.xml` に出て、読み直しても同じになる
- [x] `/input` に文字列でない `anim`（数値など）を送っても落ちず、値が変わらない
- [x] `anim` を使わない既存のシーン（`model3`・`hexapod`・`magnet_loader` など）の見た目が変わらない
- [ ] HMD（xr モード）の両目で同じ姿勢に見える。**試作では未確認**

web モードは、ブラウザが 1 つもつながっていないとエンジンが休み、`/input` の編集を処理しない。自動で確かめるときは
ページを開いておくこと。

## 6. 参考: 段階 B で必要になること

**詳しい仕様は[切り替えの指示書](charoncore-animation-switching.md)に書いた。** 以下は概要。

なでる・呼ぶといった触れ合いで、次のように使いたい。

- イベントのアクションと制御器から、実行中にクリップを切り替える（設計値 `PartDesc::anim` は書き換えず、停止と
  Reset で戻す。ほかの実行時の上書きと同じ扱い）
- 1 回だけ再生し、終わったら元のクリップ（待機）へ戻る。終わったことをイベントで受け取れる
- 0.2〜0.3 秒ほどでなめらかにつなぐ（gltfio の `applyCrossFade`）

このとき注意する点:

- **クリップに無いトラックは元へ戻らず、前の姿勢が残る。** `TransformManager` で local を戻すだけでは足りない
  （gltfio は位置・回転・大きさを別に覚えていて、次に一部だけ動かすと古い値が戻ってくる）。XRPets の GLB は、どの
  クリップも同じトラックの組を持つように書いてあるので、この問題は起きない。
- クリップごとの開始時刻が要る。段階 A はシミュレーション時刻をそのまま使うので、全部が同じ位相で動く。

## 7. XRPets 側がすること

CharonCore に入った後、XRPets のサブモジュールをそのコミットへ進めるだけでよい。シーンと GLB は段階 A に対応済み。

XRPets が渡す GLB の約束:

- 大きさはメートル（一番長い辺 0.5 m）、原点は足元の中央、+Z が正面、Y が上
- 待機のクリップ名は `Idle`（元の名前が `IDLE` なら、つづりはそのまま）。ほかのモーションも元の名前で入っている
- 面ごとに 1 メッシュ。骨は 1 スキン 256 本まで、モーフは 1 メッシュ 32 個まで、クリップは 65 個まで
- 補間は `LINEAR` と `STEP` だけ
- モーションの無いペットは、スキンもクリップも持たない静的な GLB になる（3.1 の「無い」扱いで静止すればよい）

## 8. 別件で見つけたこと

今回の機能とは関係ないので、直すなら別の変更にする。

- `EditorComponent.cpp` の `part.add` / `part.set` が通すキーの一覧に `visible` が無い。Inspector の部品の「表示」は
  `visible` を送っているので、コードを読む限り、チェックを変えても反映されない（動かしての確認はしていない）。
