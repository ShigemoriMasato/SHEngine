[![Build](https://github.com/ShigemoriMasato/SHEngine/actions/workflows/Build.yml/badge.svg?branch=master)](https://github.com/ShigemoriMasato/SHEngine/actions/workflows/Build.yml)

# SHEngine 使い方ガイド

このドキュメントでは、`SHEngine` (DirectX12向けゲームエンジン) の基本的な使い方について解説します。
エンジン本体は `DirectXGame/SHEngine/` にあり、`DirectXGame/AppSource/` に利用例があります。


## 目次
0. [はじめに（外部ライブラリのセットアップ）](#0-はじめに外部ライブラリのセットアップ)
1. [Windowの作成方法](#1-windowの作成方法)
2. [コマンドコンテキストについて](#2-コマンドコンテキストについて)
3. [Texture, Modelの読み込み](#3-texture-modelの読み込み)
4. [描画の方法](#4-描画の方法)
5. [ComputeObjectについて](#5-computeobjectについて)
6. [Displayについて (OffScreen)](#6-displayについて-offscreen)
7. [Utilityについて](#7-utilityについて)
8. [Toolについて](#8-toolについて)
9. [ImGuiについて](#9-imguiについて)
10. [応用機能](#10-応用機能)


---

## 0. はじめに（外部ライブラリのセットアップ）

開発を始める前に、必ず `Scripts/setup.bat` を起動して外部ライブラリをコンパイルしてください。
ライブラリ関係はソースコードのまま保管されているため、これを実行しないとヘッダーファイル (.h) や静的ライブラリ (.lib) の不足によるエラーが発生します。

`Scripts/setup.bat` を正常に実行するためには、CMakeが必要です。

- **CMake (4.2以上)**
  付属の `Scripts/CMakeRegister.bat` を実行することでインストールできます。
  ※環境変数を書き換えるため、**必ず管理者権限で実行**してください。

また、setup.batを起動時、gitがインストールされていない場合に自動でインストールされます。  
batの再起動が必要になる場合があるので、画面の指示に従ってください。

### 編集する人向け

このリポジトリを編集する場合は、clone したあとに一度だけ次のコマンドを実行してください。`master` への直接コミットを止めるフック (`.githooks/pre-commit`) が有効になります。作業はブランチを切って行ってください。

```
git config core.hooksPath .githooks
```

### 過去のタグについて

容量削減と再配布できない素材の保護のため、音声・フォント・画像・モデルの原本と Assimp のソースを、過去の履歴からも取り除いています。そのため、古いタグ (`CG4_*`、`CG5_*` など) をそのまま checkout しても、素材が無くビルド・実行できない場合があります。

---

## 1. Windowの作成方法

WindowsAPIとSwapChainを組み合わせて描画可能なWindowを作成します。
エンジンの初期化時に利用する主なフローは以下の通りです。

```cpp
// 1. WindowsAPIオブジェクトの作成
auto windowsAPI = std::make_unique<SHEngine::Screen::WindowsAPI>();

// 2. Windowの設定を記述
SHEngine::Screen::WindowsAPI::WindowDesc desc;
desc.width = 1280;
desc.height = 720;
desc.windowName = L"SHEngine";
desc.wndProc = [&](HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) -> LRESULT {
#ifdef USE_IMGUI
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) return true;
#endif
    return DefWindowProc(hwnd, msg, wparam, lparam);
};

// 3. 初期化
windowsAPI->Initialize(desc, engine_->GetHInstance());

// SwapChainを作成。windowの所有権はSwapChainへ移る。
auto swapChain = std::make_unique<SHEngine::Screen::SwapChain>();
swapChain->Initialize(engine_->GetTextureManager(), engine_->GetDirectCommandContext(), 0xffffffff, std::move(windowsAPI));
```

作成した `SwapChain` は `DirectCommandContext::SetRenderTarget()` に渡して描画先に設定します。描画ループでは `Engine::BeginFrame()` でフレームを開始し、描画コマンドを発行した後、ImGui を使う場合は `Engine::DrawImGui()` を呼びます。最後に `SwapChain::ToPresent()`、`DirectCommandContext::EndFrame()`、`SwapChain::Present()`、`Engine::PostDraw()` を呼んで画面に表示します。


---

## 2. コマンドコンテキストについて

エンジンは Direct と Compute のコマンドコンテキストを所有しており、`Engine` の Getter から取得します。コンテキスト自体は `Engine::Initialize()` 時に作成されます。

```cpp
// コマンドコンテキストを取得
auto directContext = engine_->GetDirectCommandContext();
auto computeContext = engine_->GetComputeCommandContext();
```

※ `SHEngine::Command::Type::Direct` と `SHEngine::Command::Type::Compute` の違い:
- **Direct**: 描画（グラフィックス）や一般的な処理を行うための標準的なコマンドキュー/リストを使用します。
- **Compute**: コンピュートシェーダーなど、主に汎用計算処理（GPGPU）に特化したキュー/リストを使用します。

コマンドは `DirectCommandContext` または `ComputeCommandContext` を通して記録します。各コンテキストは `BeginFrame()` で開始し、`MiddleExecute()` で途中実行（必要な場合）、`EndFrame()` で残りのコマンドを実行します。`DirectCommandContext` は描画先の設定にも使います。


---

## 3. Texture, Modelの読み込み

アセット関連は `DirectXGame/SHEngine/Assets/` 内の `TextureManager`、`ModelManager`、`FontLoader`、`AudioEngine` などが管理しています。主要なマネージャーは `Engine` の Getter から取得できます。

音声・テクスチャ・モデル・フォントの原本 (`DirectXGame/Assets/`) は Git に含めず、そのままでは開けない形に変換した `DirectXGame/Compiled/**/*.dat` だけを含めています。原本が無ければ `.dat` を読むため、clone した環境でもそのまま動きます。

- 原本を追加・変更したときは、ゲームを起動すると `.dat` が更新されるので、それをコミットしてください。
- 原本を削除したときは、対応する `.dat` も手動で削除してください。
- ライブラリや素材のライセンス文書は `Docs/Licenses/` に置いてください。`Scripts/CreateSubmit.bat` が提出用フォルダへコピーします。
- 調整データ (`BinaryManager` で保存するもの) は `DirectXGame/Compiled/Binary/` に直接保存され、Git に含まれます。
- シェーダーのソースは `DirectXGame/Assets/Shader/` にあります。コンパイル結果は `Compiled/Shader/` に作られ、Git には含めません。ソースが無い環境 (提出用など) ではコンパイル結果だけで動きます。

### ModelManager
Assimpを使用して様々な形式の3Dモデルやアニメーションを読み込みます。

```cpp
// モデルを読み込み、ModelDataへのポインタを取得
const SHEngine::ModelData* modelData = modelManager->LoadModel("model.obj");

// Assets/Model/ 以下のモデルをまとめて読み込む場合
modelManager->LoadAllModels();
```

### TextureManager
ファイルからのテクスチャ読み込みや、生成したTextureのGPUへのアップロードを行います。

```cpp
// テクスチャの読み込み（ファイルパスを指定）
int texHandle = textureManager->LoadTexture("texture.png");

// 【重要】
// 読み込んだテクスチャデータを実際にGPU上のリソースとして利用可能にするため、
// まとめてアップロードする工程が必要です。
textureManager->LoadAllTextures();
```



#### Sound

`SHEngine::Sound` で WAV と MP3 を再生します。マネージャーを持つ必要はなく、パスを渡してインスタンスを作れば鳴らせます。パスが `Assets/` から始まらない場合は `Assets/Audio/` からの相対パスとして扱われます。同じファイルは一度だけ読み込まれ、共有されます。

```cpp
// 操作できる再生(1インスタンスにつき1つ)。インスタンスが破棄されると止まる
SHEngine::Sound bgm("BGM/title.mp3", SHEngine::SoundCategory::BGM);
bgm.Play({ .loop = true });
bgm.Pause();
bgm.Resume();
bgm.Stop();          // 次のPlayは頭から
bgm.SetVolume(0.5f); // 再生中の音にもすぐ反映される

// 重ねて鳴らすSE。鳴らしっぱなしで、終わると自動で回収される
SHEngine::Sound jump("SE/jump.wav");
jump.PlayOneShot();

// インスタンスを持たずに鳴らす
SHEngine::Sound::QuickPlay("SE/hit.wav");
```

最終的な音量は「全体 × カテゴリ × `Sound::SetVolume` × `SoundPlayParam::volume`」です。

```cpp
SHEngine::Sound::SetMasterVolume(0.8f);
SHEngine::Sound::SetCategoryVolume(SHEngine::SoundCategory::SE, 0.6f);
SHEngine::Sound::StopAll(SHEngine::SoundCategory::BGM);
```

##### ピッチ(音程)の変更

`SoundPlayParam::pitch` または `Sound::SetPitch()` でピッチ倍率を指定できます。ピッチは再生速度の倍率なので、音程と一緒に音の長さも変わります(2.0で1オクターブ上・長さ半分)。範囲は `kSoundMinPitch` 〜 `kSoundMaxPitch`(4.0 = 2オクターブ上)で、範囲外の値は丸められます。

```cpp
SHEngine::Sound se("SE/pop.mp3");
se.PlayOneShot({ .pitch = 1.5f });

// 半音単位で指定する場合。コンボ数に応じて音程を上げる、など
se.PlayOneShot({ .pitch = SHEngine::Sound::Semitones(static_cast<float>(combo % 12)) });

// 再生中の音のピッチを変える
se.Play();
se.SetPitch(0.5f); // 1オクターブ下げる
```

---

## 4. 描画の方法

描画には `DirectXGame/SHEngine/Render/` 内の `Renderer`、Mesh Shader 用の `MeshRenderer`、`GPUBuffer` が関わります。頂点・インデックスバッファを使う描画には `Renderer`、Mesh/Amplification Shader を使う描画には `MeshRenderer` を使用します。

### GPUBuffer
定数バッファ(CBV)やシェーダーリソース(SRV)など、GPUへ渡すデータを管理する重要なクラスです。
データのコピーやリソースバリアの変更、フラッシュ（実際のGPU反映）などをラップしています。通常は `BufferContainer` 経由で生成します。

### Renderer を使った描画の例
`DirectXGame/AppSource/` 配下のシーン実装などを参考に、次のように設定します。

```cpp
// 1. 頂点形式を指定してRendererを作成
auto renderer = std::make_unique<SHEngine::Renderer>(SHEngine::VertexType::Position);

// 2. シェーダーの設定
renderer->SetVS("Custom.VS.hlsl");
renderer->SetPS("Custom.PS.hlsl");

// 3. GPUBufferの作成とセット
auto container = std::make_unique<SHEngine::BufferContainer>();
auto vsBuffer = container->Create(BufferType::SRV, sizeof(VSData), instanceNum);
auto psBuffer = container->Create(BufferType::CBV, sizeof(PSData));

// 第2引数はシェーダー側のレジスタ番号 (t0 なら SRV の 0、b0 なら CBV の 0)
renderer->SetVSBuffer(BufferType::SRV, 0, vsBuffer);
renderer->SetPSBuffer(BufferType::CBV, 0, psBuffer);
renderer->instanceNum_ = instanceNum;

// 毎フレームの描画処理
// DirectCommandContextを渡してドローコールを発行
renderer->Draw(directContext);
```


---

## 5. ComputeObjectについて

コンピュートシェーダー(ComputeShader)の実行を簡単に行うためのクラスが `ComputeObject` です。

### 特徴と使い方
- `Renderer` と同じく、`GPUBuffer` を扱えます。
- 実行グループ数は `SetExecuteNum()` または `SetThreadGroupSize()` で指定します。UAV の計算結果は、リソース状態を適切に遷移させた後、描画側で SRV として利用できます。

```cpp
SHEngine::ComputeObject computeObj("MyCompute");

// 1. シェーダーのファイル名をセット
computeObj.SetShader("MyCompute.CS.hlsl");

// 2. Dispatchするスレッドグループ数を設定
computeObj.SetThreadGroupSize(32, 32, 1);

// 3. GPUBuffer (UAVやSRV, CBVなど) をレジスタ番号を指定してセット (u0 なら UAV の 0)
computeObj.SetGPUBuffer(BufferType::UAV, 0, myUavBuffer);

// 4. 実行 (ComputeCommandContextを渡してディスパッチ)
computeObj.Execute(computeContext);
```
※ `Execute()` はコマンドをコンテキストに記録します。`computeContext->EndFrame()` または必要に応じて `MiddleExecute()` を呼ぶとキューに投入されます。


---

## 6. Displayについて (OffScreen)

メインのウィンドウとは別に、オフスクリーンレンダリング(マルチパスなど)を行いたい場合は `Display` を使用します。

### 使い方
```cpp
auto display = std::make_unique<SHEngine::Screen::Display>();
display->Initialize(1280, 720, "OffScreen");
display->CreateDepthTexture(textureManager);
display->AddRenderTarget(textureManager, 0x050505ff);

// --- 描画ループ内 ---

// 1. ターゲットをこのDisplayに変更し、画面をクリア
directContext->SetRenderTarget(display.get());

// ... (ここで Renderer 等を使って描画) ...

// 2. 描画結果をテクスチャとして使える状態へ移行
display->ToTexture(directContext);

// その後、display->GetTextureData() で取得したTextureを描画用のSRVとして利用可能
```


---

## 7. Utilityについて

`DirectXGame/SHEngine/Utility/` にはよく使われる計算系の構造体が含まれています。

- **Vector2, Vector3, Vector4**:
  よくある要素数と同数のfloatを持つベクトル型です。四則演算のオペレーターオーバーロードなどが備わっています。
- **Matrix**:
  `MatrixFactory` 等と組み合わせて、平行移動・回転・拡縮などの行列計算を簡単に行うことができます。
- **Easing**:
  非線形な補間（イージング）の計算式がまとまっており、アニメーションやUIの動きなどに利用します。


---

## 8. Toolについて

ゲーム開発における「最低限のサポート」機能群です。

- **BinaryManager**:
  ファイル出力/読み込み(バイナリデータ化)を簡易に行うツールです。エディタで作った配置データの保存、ステージパラメータの管理などに利用できます。
- **Logger**:
  標準出力やファイルに対してログを吐き出します。`GetLogger("ModuleName")` のようにモジュールごとに分けてログを取る仕組みがあります。
- **Grid**:
  デバッグ用の3Dグリッドなどを描画するためのシンプルなユーティリティです。空間を把握する際に手軽に導入可能です。
- **JsonManager**: `Assets/Json/` 配下の JSON を `Boot()` で読み込み、`Get<T>()` / `Add()` / `Save()` で扱います。Vector、Matrix、Quaternion にも対応しています。
- **TimeViewer**: 名前付きの処理時間をミリ秒表示する計測用ツールです。`Initialize(engine)` の後、`Add(name, time)` に秒単位の時間を渡して登録・更新し、描画時に `Draw(directContext)` を呼びます。`DrawImGui()` では表示倍率、行間、位置、色を調整できます。
- **FPSObserver**: CPU/GPU の FPS 固定とデルタタイム取得に使います。Engine からは `GetFPSObserver()` で取得できます。
- **DecoEditor**: Display 上でオブジェクト配置データを編集し、Undo/Redo や選択オブジェクト操作を提供します。


---

## 9. ImGuiについて

`ImGui` によって、デバッグ機能などのGUIを簡単にアプリ上に合成できます。
エンジン自体にWrapperが含まれており、以下のように組み込みます。

```cpp
// 1. Windowsのプロシージャにて ImGui のハンドラを仕込む (前述のWindow作成時)

// 2. ImGuiの有効化
engine_->ImGuiActivate(windowsAPI.get());

// --- アプリのUpdate中など ---
ImGui::Begin("Debug Window");
ImGui::Text("Hello SHEngine!");
ImGui::End();

// SwapChainを描画先に設定した後、Engine::DrawImGui()を呼びます
engine_->DrawImGui();
```

上記手順により、ユーザー側は `ImGui::Begin` 〜 `ImGui::End` を自由に呼び出すだけでGUIが作成できます。

---

## 10. 応用機能

### Mesh Shader 描画

`MeshRenderer` は Mesh Shader と任意の Amplification Shader を使った描画を行います。シェーダー、PSO 設定、CBV/SRV/UAV を指定し、Dispatch group 数を設定して描画します。

```cpp
SHEngine::MeshRenderer meshRenderer;
meshRenderer.SetAS("Particle/Quad.AS.hlsl"); // Amplification Shaderが不要なら省略
meshRenderer.SetMS("Particle/Quad.MS.hlsl");
meshRenderer.SetPS("Game/GPUParticle.PS.hlsl");
meshRenderer.SetMSBuffer(BufferType::SRV, 0, particleBuffer); // SetASBuffer / SetPSBuffer も同様
meshRenderer.SetDispatchGroup(groupCount);
meshRenderer.Draw(directContext);
```

バッファの種類とレジスタ番号は、各シェーダーのレジスタ定義に合わせます。Mesh Shader の PSO は `MeshRenderer` 側で管理され、通常の `Renderer` と設定項目が一部異なります。

### ポストエフェクト

ポストエフェクトは `DirectXGame/SHEngine/Render/PostEffect/` にあります。`PostEffectContext` が中間リソースを持ち、入力と出力を入れ替えながら、`IPostEffect` を継承したエフェクトを順にかけます。

- **SimplePostEffect**: 1つのピクセルシェーダーと定数バッファだけでかけられるエフェクトです。設定用の構造体 (`Grayscale`、`Vignette`、`Blur`、`GaussBlur`、`EdgeDetection`、`Outline`、`RadialBlur`、`Dissolve`、`Fade`) とシェーダー名を渡して作ります。シェーダー名は `PostEffect/` からの相対パスで、`.PS.hlsl` は省略します。
- **BloomEffect**: 明るい部分を抽出・ぼかして元の画像に加算します。`SetBloom()` でパラメータを設定します。

```cpp
// 初期化 (中間リソースは入力と同じ解像度で作る)
PostEffectContext postEffectContext;
postEffectContext.Initialize(1280, 720);

SimplePostEffect grayscale(std::make_unique<Grayscale>(), sizeof(Grayscale), "Grayscale");
grayscale.Initialize(engine_);

BloomEffect bloom;
bloom.Initialize(engine_);

// --- 描画ループ内 (sceneDisplay に描画した後) ---
postEffectContext.Begin(sceneDisplay); // エフェクトをかける入力
grayscale.Apply(&postEffectContext);   // Apply した順にかかる
bloom.Apply(&postEffectContext);
postEffectContext.End();               // 引数を省略すると sceneDisplay に描き戻す。別の Display を渡すとそこへ出力
```

各エフェクトは `DrawImGui()` で調整でき、`Save()` / `Load()` で `BinaryManager` に保存できます。`SetEnabled(false)` で一時的に無効にできます。

### カメラとカメラカーブ編集

`Camera` は透視投影と正射影に対応し、位置・回転・投影設定から View-Projection 行列を作ります。`DebugCamera` は入力を使って注視点の周りを操作するデバッグ用カメラです。

カメラに限らず、値をカーブで動かすには `DirectXGame/SHEngine/Tool/CurveEditor/` を使います。`CurveEditor` (ImGui で編集) と `CurvePlayer` (再生) が、`CurveBinder` に登録した値へカーブの値を書き込みます。カーブは `Compiled/Binary/CurveEditor/<カテゴリー名>/` に保存されます。カメラの位置・回転は `CameraCurveBinder::Bind()` で1行で登録できます。

```cpp
CurveBinder binder;
CameraCurveBinder::Bind(binder, &camera); // "Position" と "Rotation" のトラックに登録
binder.BindFloat("FOV", &fov);            // 任意の値も登録できる

CurvePlayer player;
player.Load("Camera", "Opening");         // Compiled/Binary/CurveEditor/Camera/Opening.bin
player.SetBinder(&binder);
player.Play();

// 毎フレーム
player.Update(deltaTime);
```

### 衝突判定

`ColliderManager` は登録された Collider を検査し、衝突時に `OnCollision()`、非衝突時に `NonCollision()` を呼びます。形状は `Circle`、`Quad`、扇形の `DirCircle`、タグは `CollTag` のビットフラグで指定します。Collider を使う派生クラスを作成し、判定対象タグと形状を設定した後、ゲーム側の更新処理から `CollisionCheckAll()` を呼びます。ColliderManager は Collider の登録前に `Collider::SetColliderManager()` で設定してください。

### テキスト描画

`FontLoader` は FreeType を使ってフォントを読み込み、`Text` は文字列を描画します。フォントは `Assets/Fonts/` を基準に指定し、初期化時に使用する平面 Mesh とフォントサイズを渡します。

```cpp
SHEngine::Text text;
text.Initialize(planeMesh, "MPLUS1p-Medium.ttf", 64);
text.SetText("Hello SHEngine");
text.SetSize(1.0f);
text.SetColor({1, 1, 1, 1});
text.Update(camera.GetVPMatrix());
text.Draw(directContext);
```
