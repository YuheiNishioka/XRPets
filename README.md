# XRPets

つく～るPets で作った自分のペットを、XR デバイスで表示して育てるシステムです。

いまできるのは **マイペットを取り込み、HMD またはパソコンの窓で会うと、こちらを向き、近づいたりなでたりすると反応するところまで** です。
呼ぶ・遊ぶなどの触れ合いと、育成はこれから作ります（[設計と今後の段階](docs/design.md)）。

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

ペットは、見ている人の方へ向き直ります（窓では Ctrl + 左ドラッグで回り込むと分かります）。1.5 m より近づくと、気づいて
跳ねます。

ペットをなでる: HMD ではコントローラをペットに近づけて動かします（ボタンは不要）。窓とブラウザーでは、ペットを
クリックするか、左ボタンを押したままこすります。ペットが `Jump` のモーションを持っていればそれを、無ければ小さな
ジャンプをします。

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
