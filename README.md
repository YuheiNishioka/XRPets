# XRPets

つく～るPets で作った自分のペットを、XR デバイスで表示して育てるシステムです。

いまできるのは **マイペットを取り込み、HMD またはパソコンの窓で会うと、こちらを向き、なでる・くすぐる・手を振る・ボールで遊ぶと応えるところまで** です。
育成はこれから作ります（[設計と今後の段階](docs/design.md)）。

## 必要なもの（Windows x64）

- Visual Studio 2022 以降の「C++ によるデスクトップ開発」、CMake 3.21 以上、Git
- [GStreamer](https://gstreamer.freedesktop.org/download/) 1.22 以上（MSVC 64-bit の runtime と development の両方）
- .NET 10 Desktop Runtime（つく～るPets のペット選択画面が使います）
- HMD で見るとき: PICO・Meta Quest・SteamVR などの PC 接続（OpenXR）

## 使い方

PowerShell で、このフォルダから順に実行します。

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1
```

サブモジュールの取得からビルドまで全部行います。初回は時間がかかり、2 回目以降は差分だけです。
サブモジュールは XRPets に記録したコミットに合わせ直すので、CharonCore を新しくするときは、ビルドの前に
`git add external/CharonCore` で記録を更新してください。

```powershell
powershell -ExecutionPolicy Bypass -File scripts\import-pet.ps1
```

公式のペット選択画面が開きます。ブラウザーでつく～るPets にログインし、ペットを選んで
「このペットを選択」を押してください。別のペットに替えるときも同じ操作です。

```powershell
powershell -ExecutionPolicy Bypass -File scripts\run.ps1
```

ペットの部屋が開きます。HMD がつながっていなければパソコンの窓に表示します。
マイペットを取り込む前は、テスト用のペットが立っています。

| 起動のしかた | 内容 |
|---|---|
| `run.ps1` | HMD（使えなければ窓） |
| `run.ps1 -Runtime meta` | Meta Quest（Link）で見る。SteamVR 経由なら `-Runtime steamvr`。Windows の既定の OpenXR ランタイムは変えない |
| `run.ps1 -Mode window` | パソコンの窓だけ。Ctrl + 左ドラッグで回り込み、ホイールでズーム |
| `run.ps1 -Mode web` | ブラウザーのエディタ。`http://127.0.0.1:8080/cam0/` を開く |

## ペットと触れ合う

ペットは、見ている人の方へ向き直ります（窓では Ctrl + 左ドラッグで回り込むと分かります）。

| すること | HMD | 窓・ブラウザー | ペットの反応 |
|---|---|---|---|
| 会う・近づく（1.8 m） | 歩いて近づく | ホイール | 跳ねて「やっほー！」 |
| 頭をなでる | コントローラを近づけて動かす（ボタン不要） | 左ボタンを押したままこする | 気持ちよさそうに揺れる。離すと跳ねて ♥ |
| 体をくすぐる | 同じ | 同じ | 小刻みに震える |
| 手を振る | 顔の高さで左右に振る | なし | 跳ねて「やっほー！」 |
| まわって | 板のボタンを指してトリガー | クリック | 1 回転する |
| ボール | 握りボタンで掴んで投げる | クリックするとペットへ飛ぶ。ドラッグで持ち上げる | 回って、手元へ返す |

ボールは、床や台の上で止まって 2 秒たつと置き場所へ戻ります。回数や好感度は数えず、何も保存しません。

ペットが `Jump` のモーションを持っていれば、跳ねる動きにそれを使います。以前の版で取り込んだペットは、
`import-pet.ps1` で取り込み直してください。

HMD の操作: 左スティック = 歩く、右スティック = 向きを変える、トリガー = テレポート。

## フォルダ

| 場所 | 中身 |
|---|---|
| `app/` | ペットの部屋（シーン）と起動設定。**XRPets の中身はここを編集します** |
| `tools/pet_import/` | つく～るPets のペットを GLB に変換するツール（C++） |
| `scripts/` | ビルド・取り込み・起動 |
| `external/CharonCore` | 描画・物理・OpenXR のエンジン（サブモジュール。変更しない） |
| `external/tsukuru-pets-sdk` | つく～るPets SDK の配布リポジトリ（サブモジュール。変更しない） |
| `userdata/` | 取り込んだマイペット（コミットしない） |
| `build/` | 生成物（消しても `build.ps1` で作り直せる） |

## ペットのデータについて

取り込んだペットは、この PC の `userdata/` にだけ保存します。パスワードと接続トークンは公式の選択画面だけが
扱い、XRPets には渡りません。Pets SDK の規約では、SDK を組み込んだ独立アプリの外部配布・販売は標準の許諾の
対象外です。自分の PC で使う範囲を超えて配布する場合は、先につく～るPets の運営に確認してください。
