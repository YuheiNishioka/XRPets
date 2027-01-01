# CharonCore への実装指示書: モーションの切り替えと「触れた」の検出

CharonCore のプロジェクトで実装するための指示書。これだけ読めば着手できるように書いてある。

**変更 1・2 とも CharonCore `cc742023` で実装済み**（2027-01-01）。6 章の印は、XRPets で実際に確かめた項目。印の無い
項目は XRPets では個別に確かめていない（不具合が見つかったという意味ではない）。

- 対象: CharonCore（`c99a5a12` で確認。場所は関数名で示す）、Filament / gltfio 1.81.2
- 前提: 繰り返し再生（プレハブの `<part anim>`）は実装済み。[前の指示書](charoncore-gltf-animation.md)の続き
- 依頼元: XRPets（つく～るPets のペットを XR で表示するアプリ）。CharonCore の本体は変更しない
- 進め方: CharonCore の `CLAUDE.md` の規約に従う

## 1. 目的

ペットをなでたら反応し、終わったら待機に戻る。眠る・起きるといった続きの動きも作れる。これをシーンのイベント
（トリガー → アクション）だけで組めるようにする。

足りない部品は 2 つある。**別々の変更として、この順に入れる。** 変更 1 だけでも役に立つ。

| 変更 | 内容 | いまできないこと |
|---|---|---|
| **1. 切り替え** | アクション `playAnim`、トリガー `onAnimEnd` | 実行中にクリップを変えられない |
| **2. 触れた** | トリガー `onTouch` | HMD の手は、固定の物（ペット）に何の反応も起こせない |

どちらもペットに限らず使える機能にする（扉の開閉、スイッチ、ロボットの動作など）。

できあがりの例:

```xml
<event name="petting">
  <node id="1" type="onTouch" gesture="stroke" distance="0.15"/>
  <node id="2" type="playAnim" clip="Jump" mode="once" fade="0.25"/>
  <wire from="1" to="2"/>
</event>
```

## 2. 変更 1: モーションの切り替え

### 2.1 アクション `playAnim`

| 属性 | 値 | 既定 |
|---|---|---|
| `target` | オブジェクト番号。-1 はほかのアクションと同じ決まり（`Scene::graphTarget`） | -1 |
| `clip` | クリップの名前。**空 = 設計のモーション（`<part anim>`）へ戻す** | 空 |
| `mode` | `once` = 1 回流して設計のモーションへ戻る / `loop` = 流し続ける / `hold` = 1 回流して最後の姿勢で止まる | `once` |
| `fade` | つなぎの秒数。0 = すぐ切り替える。範囲 0〜5 | 0.25 |
| `restart` | 同じクリップを流している最中に来たら最初からやり直すか | `false` |

決まり:

- 対象のオブジェクトに付いたプレハブの、glTF の部品すべてに効く。そのクリップを持たない部品は変えない
  （`anim` の無い静止の部品も動かせて、`once` の後は静止へ戻る）。
- どの部品もそのクリップを持たなければ、英語で 1 回警告して何もしない。
- 名前の照合は `<part anim>` と同じ（同じつづりを優先し、次に ASCII の大文字小文字だけの違いを許す）。
- 新しい `playAnim` は、流している途中でも割り込む。同じステップに複数来たら、後のものが勝つ。
- `restart="false"` では、同じクリップ・同じ `mode` を流している間（`hold` で止まっている間も含む）の `playAnim` は
  何もしない。`onUpdate` や `onGrab` のように毎ステップ発火するトリガーにつないでも、先頭で止まって見えないため。
- **設計値（`PartDesc::anim`）は書き換えない。** 開始・停止・Reset・シーンの読み込みで捨てる（`SetColor` と同じ扱い。
  `Scene::resetGraphRuntime`）。`/scene.xml` にも出さない。

### 2.2 トリガー `onAnimEnd`

| 属性 | 値 | 既定 |
|---|---|---|
| `target` | オブジェクト番号。-1 = 付いている相手（ワールドに付けたら、どれでも） | -1 |
| `clip` | 終わったクリップの名前。空 = どれでも | 空 |

- `once` と `hold` のクリップが最後まで流れたときに 1 回だけ発火する。`loop` と、途中で割り込まれたものは発火しない。
- 文脈の物（`GraphContext::object`）は、そのオブジェクトにする。
- **同じステップで次の `playAnim` を実行できること。** 待機の姿勢を一瞬も挟まずに続きを流すため。終わりを調べる →
  トリガーを走らせる → それでも次が無ければ設計のモーションへ戻す、の順にする。

つなげる例（Pets SDK の標準の名前は `SleepStart` → `Sleep` → `SleepEnd`）:

```xml
<event name="sleep">
  <node id="1" type="onMessage" message="sleep"/>
  <node id="2" type="playAnim" clip="SleepStart" mode="once"/>
  <node id="3" type="onAnimEnd" clip="SleepStart"/>
  <node id="4" type="playAnim" clip="Sleep" mode="loop"/>
  <node id="5" type="onMessage" message="wake"/>
  <node id="6" type="playAnim" clip="SleepEnd" mode="once"/>
  <wire from="1" to="2"/>
  <wire from="3" to="4"/>
  <wire from="5" to="6"/>
</event>
```

### 2.3 時刻

- 切り替えたクリップは、発火したステップの時刻を 0 として流す。設計のモーションは、これまでどおりシミュレーション
  時刻の位相で流す（戻るときも同じ）。
- つなぎも終わりの判定もシミュレーションの時計で数える。一時停止で止まり、スローモーションに揃う。
- **終わりは物理の側で決める。** 描画の有無や fps で、`onAnimEnd` が発火するステップが変わらないこと。

### 2.4 つなぎ

- 切り替えた瞬間に**画面に出ている姿勢**から、新しいクリップの姿勢へ、`fade` 秒かけて混ぜる。
- つないでいる途中でもう一度切り替えても、姿勢が跳ばない。
- 位置と大きさは線形、回転は四元数の近い側の補間でよい。
- モーフ（表情）は、つながずに切り替えの瞬間に新しいクリップの値へ変わってもよい。できれば混ぜる。

## 3. 変更 1 の実装の指針

### 3.1 変更する場所

| ファイル | 内容 |
|---|---|
| `src/document/EditorTypes.h` | `NodeKind`、名前の表、`nodeIsTrigger`、`nodeTargetKind`（どちらも Object）、`clampNode` |
| `src/document/SceneDocument.{h,cpp}` | `nodeElement` / `nodeFromXml` と、書式のコメント。知らない `mode` は警告して `once` |
| `src/scene/SceneEvents.cpp` | `runEventGraph`（終わりの判定とトリガー）、`runGraphAction`、`resetGraphRuntime` |
| `src/scene/GameObject.h` | 実行時の上書き（`runtimeColor` と同じ置き方） |
| `src/components/PrefabComponent.{h,cpp}` | 上書きがあればそれを、無ければ設計のクリップを流す。つなぎの状態を `Slot` に持つ |
| `src/render/GltfLoader.{h,cpp}`・`Renderer.{h,cpp}` | 切り替えとつなぎ |
| `web/app.js` | `NODE_DEF`、`NODE_MENU_TRIGGERS` / `NODE_MENU_ACTIONS`、ノードの入力欄 |
| `docs/dev/events.md`・`prefab.md`・`files.md`・`status.md` | 説明 |

### 3.2 落とし穴

1. **クリップの名前を `NodeDesc::element` に入れない。** `clampNode` が `element` と `prop` を `sanitizeSafeName` に
   通すので、日本語や空白が消えて別の名前になる。`text`（UTF-8 のまま 4096 バイトまで）に入れ、`<part anim>` と同じ
   128 バイトで切る。`mode` は `prop` に置ける。
2. **`clampNode` は `seconds` の下限を 0.05 にする。** `fade="0"` が書けるように、`CameraBehind` と同じく専用の範囲を
   設ける。既定値も、`NodeDesc` の 1.0 ではなく 0.25 にする（新しく置いたノードと、属性を省いた XML の両方）。
3. **描画は物理より最大 1 パス遅れている。** `Scene::renderSimTime()` は前回と今回の間の時刻なので、切り替えた直後は
   開始時刻より前になる。経過時間が負の間は、新しいクリップではなく、それまでの姿勢を流し続ける。
4. **クリップの長さを知っているのは描画だけ。** glTF は RENDER スレッドが後から読む（バッチ実行では描かない）ので、
   物理の側で終わりを決められない。自前の cgltf で、シミュレートの開始までに長さを読んでおく（`GltfLoader::readClips`
   と同じ読み方なら、日本語を含むパスも開ける）。gltfio の長さは、全チャンネルのキー時刻の最大値。
5. **gltfio の `applyCrossFade` は、そのままでは足りない。**
   - 混ぜるのはノードの変換だけ。モーフの重みは「最後に `applyAnimation` したクリップ」の値になる。普通の呼び方
     （新しい方を当ててから、前の方を `applyCrossFade` に渡す）では、つなぎの間ずっと前の表情が残り、終わりで跳ぶ。
   - 混ぜられるのは 2 つのクリップだけ。つなぎの途中で切り替えると、混ざった姿勢を表せずに跳ぶ。

   勧める方法は、**切り替えた瞬間の各ノードの local の変換を控え、そこから新しいクリップの姿勢へ混ぜる**こと。途中の
   割り込みも、静止から・静止への切り替えも、同じ 1 つの仕組みで済む。混ぜた後に `updateBoneMatrices` を呼ぶ。
6. **混ぜた結果を次のフレームの元にしない。** 新しいクリップが動かさないノードは `applyAnimation` が書き直さないので、
   混ぜた値が残り、毎フレーム重ねて混ざる。そのノードの行き先は静止の形とし、毎フレームそこから計算する。
7. **新しいクリップが前のトラックを全部上書きするとは限らない。** 実装済みの `Playback::touched` と同じ問題が、同じ実体の
   中で起きる（gltfio は位置・回転・大きさを別に覚えていて、外から戻せない）。たとえば、前が位置と回転、次が回転だけを
   動かすと、位置が前のクリップの値に戻ってしまう。次のどちらかで防ぐ。
   - 流せる別の実体を `createInstance(model, clip)` で取って入れ替える（ノードの並びは同じなので、控えた姿勢を写せる）
   - 位置・回転・大きさのうち、新しいクリップが動かさない成分を、`applyAnimation` の後に静止の値へ直す

   XRPets の GLB は全クリップが同じトラックの組を持つので、どちらでも動く。
8. **毎フレーム `createInstance` しない。** モーフを持つモデルの 2 個目はファイルの読み直しになり、`playAnim` のたびに
   行うと画面が引っかかる。
9. **部品の作り直しで再生を失わない。** プレハブを編集すると `Slot` は作り直される。再生の状態（クリップと開始時刻）は
   オブジェクトの側に持ち、作り直した後は、つなぎを省いて続きから流す。
10. ロックの順は objects → editor → poses。`PrefabComponent::onRender` は objects のロックの中で呼ばれるので、上書きは
    そのまま読める。書く側（PHYSICS）は `SetColor` と同じく `objectsMutex_` を取る。

## 4. 変更 2: 触れたトリガー `onTouch`

### 4.1 背景

いまの手は「握りボタンで掴む」だけで、`Scene::updateXrHands` は設計で固定の物を候補から外す。ペットは台の上に
固定してあるので、手を近づけても何も起きない。`onCollision` も、手が物理の物ではないので使えない。

### 4.2 仕様

| 属性 | 値 | 既定 |
|---|---|---|
| `target` | オブジェクト番号。-1 = 付いている相手（ワールドに付けたら、どれでも） | -1 |
| `source` | `mouse` / `touch` / `hand` を `\|` でつなぐ。空 = どれでも（`onGrab` と同じ） | 空 |
| `gesture` | `enter` = 触れた瞬間 / `leave` = 離れた瞬間 / `stroke` = 触れたまま `distance` 動かすごと | `enter` |
| `distance` | `stroke` の 1 回ぶんの長さ (m)。範囲 0.02〜5 | 0.15 |

- **固定の物と、`grabbable="false"` の物にも、手では反応する。** 掴むのとは別のこととして扱う。
- 手が触れたとみなす範囲は、握りの中心から表面まで 0.06 m（掴みの `kNearDistance` と同じ）。離れるのは 0.09 m。
  差を付けて、境目で `enter` と `leave` が繰り返さないようにする。
- 握りボタンは要らない。物を掴んでいる手と、追跡を失った手は、触れていないものとする（触れていたら `leave`）。
- `stroke` は、物のローカル座標で見た手の移動の長さを足す（物が動いても溜まらない）。手の震えで溜まらないように、
  5 mm 動くごとにまとめて足す。離れたら 0 に戻す。両手は別々に数える。
- マウスとタッチは、左ボタンまたは指で押している間を「触れている」とし、カーソルのレイが物に当たった点を手の位置の
  代わりに使う。レイが物から外れたら `leave`。**HMD が無くても作って試せるようにするため。** 選び方は今のクリックと
  同じでよい（`grabbable="false"` の物には効かない）。
- 文脈の物は触れた物。どの手か（カメラか）で別々に発火する。
- 見た目（手の印、ハイライト）と掴みの動作は変えない。
- エディタでは発火しない。開始・停止・Reset で触れている状態を捨てる。

### 4.3 実装の指針

- 当たりの形は `pickVolumes`（箱・球・円柱）と `distanceToVolume` を使う。**メッシュの部品は含まれない**ので、当たりが
  要るモデルには見えない部品を重ねる。`<part type="sphere" visible="false">` も `pickVolumes` に入るので、形の追加は不要。
  glTF の形そのものとの判定は作らない。
- 手の判定は RENDER（`updateXrHands`）、イベントは PHYSICS で走る。**「いま触れているか」だけを渡さず、起きたことを
  順に積んで渡す。** 物理の 1 パスより短い「触れて離れた」を取りこぼさないため。世代（`runGeneration`）が違うものと、
  古いもの（掴みの `kGrabStale`）は捨てる。
- そのトリガーを使うシーンだけで計算する（`GraphRuntime::wantGrabs` と同じ考え方）。
- `grabbable()` の条件はそのまま残し、触れる判定には使わない。

## 5. 範囲に入れないもの

- 複数のモーションを重ねる（上半身だけ手を振る、など）、再生の速さ、逆再生
- 制御器からの切り替え。必要なら `onMessage` を挟む
- コントローラの振動、手のモデル、手で押して動かす物理
- 物理なしの簡易ビューア（`ViewerScene`）

## 6. 受け入れ条件

### 6.1 確認用のモデル

XRPets のビルド後に次で作る。できるクリップは `Idle`（4 秒）、`Jump`（1 秒、全体が跳ねる）、`眠る`（2 秒、目を閉じる）。
3 つは動かすトラックの組がどれも違うので、3.2 の 7 も確かめられる。現在の CharonCore（`c99a5a12`）の `<part anim>` で、
3 つとも正しく流れることを確認してある。

```powershell
build\tools\Release\pet_import.exe --sample base.glb
```

```powershell
python add_clips.py base.glb pet.glb
```

`add_clips.py`（Python 3 の標準ライブラリだけで動く）:

```python
import json, math, struct, sys
data = open(sys.argv[1], "rb").read()
size = struct.unpack_from("<I", data, 12)[0]
doc, blob = json.loads(data[20:20 + size]), bytearray(data[28 + size:])

def floats(values, kind):
    width = {"SCALAR": 1, "VEC3": 3}[kind]
    doc["bufferViews"].append({"buffer": 0, "byteOffset": len(blob), "byteLength": 4 * len(values)})
    blob.extend(struct.pack(f"<{len(values)}f", *values))
    accessor = {"bufferView": len(doc["bufferViews"]) - 1, "componentType": 5126,
                "count": len(values) // width, "type": kind}
    if kind == "SCALAR":
        accessor.update(min=[min(values)], max=[max(values)])
    doc["accessors"].append(accessor)
    return len(doc["accessors"]) - 1

def clip(name, tracks):  # tracks = [(ノード番号, path, 時刻の並び, 値の並び, 型)]
    a = {"name": name, "samplers": [], "channels": []}
    for node, path, times, values, kind in tracks:
        a["samplers"].append({"input": floats(times, "SCALAR"), "output": floats(values, kind)})
        a["channels"].append({"sampler": len(a["samplers"]) - 1, "target": {"node": node, "path": path}})
    doc["animations"].append(a)

names = {n.get("name"): i for i, n in enumerate(doc["nodes"])}
eyes = [i for i, n in enumerate(doc["nodes"]) if "mesh" in n and "weights" in doc["meshes"][n["mesh"]]]
t = [i / 24 for i in range(25)]
# 1 秒のジャンプ。Idle に無いトラック（全体の位置）だけを動かす。
clip("Jump", [(names["joint0"], "translation", t, [v for s in t for v in (0, 40 * math.sin(math.pi * s), 0)], "VEC3")])
# 2 秒の眠り。目を閉じるだけ。名前は日本語。
clip("眠る", [(i, "weights", [0, 2], [1, 1], "SCALAR") for i in eyes])
doc["buffers"][0]["byteLength"] = len(blob)
text = json.dumps(doc, ensure_ascii=False).encode()
text += b" " * (-len(text) % 4)
open(sys.argv[2], "wb").write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(blob)) +
                              struct.pack("<I4s", len(text), b"JSON") + text +
                              struct.pack("<I4s", len(blob), b"BIN\0") + blob)
```

### 6.2 変更 1

- [x] `onMessage` → `playAnim clip="Jump"` で 1 回跳ね、待機へ戻る。`event.send` を送って試せる
- [ ] 始まりと終わりで姿勢が跳ばない（`fade="0"` では即座に変わる）
- [x] つないでいる途中で別のクリップに切り替えても跳ばない
- [ ] `Jump` の途中で `眠る` に切り替えると、体が宙に残らず台へ戻る。その後 `clip` を空にすると待機へ戻り、目も開く
- [ ] `loop` は流れ続け、`hold` は最後の姿勢で止まる
- [x] `onUpdate` → `playAnim clip="Jump" mode="loop"` でも先頭で止まらずに流れる
- [ ] `restart="true"` と `"false"` の違いが出る
- [x] `onAnimEnd` が `once` と `hold` で 1 回ずつ発火し、`loop` と割り込まれたものでは発火しない
- [ ] `onAnimEnd` → `playAnim` でつなげたとき、間に待機の姿勢が見えない
- [ ] 同じシーンを 2 回走らせると、`onAnimEnd` が同じステップで発火する。窓を隠すなどして描画の fps が変わっても同じ
- [x] 一時停止で、つなぎの途中でも完全に止まる
- [ ] 停止と Reset で設計のモーションに戻り、`/scene.xml` は元のまま
- [ ] `clip="眠る"` が XML の保存と読み直し、ノードエディタでの編集を通しても変わらない
- [ ] 無い名前は警告が 1 回だけ出て、今の動きが続く。知らない `mode` は読み込みで警告する
- [x] `anim` の無い部品を `once` で動かすと、静止へ戻る
- [ ] 同じモデルを 2 個置き、片方だけを切り替えられる
- [ ] 新しいノードを使わない既存のシーンの見た目と、バッチ実行の CSV が変わらない

### 6.3 変更 2

- [x] 窓・web モードで、固定の物を押すと `enter`、押したまま動かすと `stroke`、離すと `leave` が発火する
- [x] `stroke` は動かした長さに応じて発火し、押したまま止めていると発火しない
- [x] 見えない球（`visible="false"`）を重ねた glTF に反応し、球の無い glTF だけの物には反応しない
- [ ] `source` で手とマウスを分けられる
- [ ] 手: 固定の物に近づけると `enter`、なでると `stroke`、離すと `leave`。境目で繰り返さない
- [ ] 手: 掴み・投げ・テレポート・UI の操作がこれまでどおり動く
- [ ] 触れている間に Reset しても、状態が残らない

手の 2 項目は HMD の実機が要る。確かめられなければ、未確認として `docs/dev/status.md` に残す。

## 7. XRPets 側がすること

CharonCore に入った後に、XRPets で次を行う。

- ペットのプレハブに、体の大きさに合わせた見えない球を足す（`onTouch` の当たり）
- なでたときの反応のイベントを `app/scenes/pet_room.xml` に書く

ペットが持つモーションの名前は 1 体ごとに違う。`Jump` などが無いペットでも困らないように、どの動きを反応に使うかは
XRPets が取り込みのときに決める。CharonCore は、渡された名前を流すだけでよい。

変更 1 だけが入った段階でも、見えない球を足せば、窓モードでは `onGrab source="mouse"` → `playAnim` で「クリックすると
反応する」まで作れる（固定の物は引っぱられずに `onGrab` だけが発火する）。
