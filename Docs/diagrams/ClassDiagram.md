# SHEngine クラス図

主要なクラスと関数だけを抜き出した概要図です。引数・getter・内部用メンバは一部省略しています。

| 線 | 意味 |
|---|---|
| `<\|--` | 継承 |
| `*--` | 所有（値メンバ / `unique_ptr`） |
| `o--` | 共有（`shared_ptr`） |
| `-->` | 参照（所有しないポインタ） |
| `..>` | 一時的に使用（引数など） |

関数名の斜体は純粋仮想関数、下線は static です。

## 1. IDisplay 関係

描画先を `IDisplay` に統一し、オフスクリーン（`Display`）とウィンドウ（`SwapChain`）を同じように扱う。

```mermaid
classDiagram
    direction TB
    class IDisplay {
        <<abstract>>
        +SetViewport(dcc, min, size)*
        +Clear(dcc)*
        +ToRenderTarget(dcc)*
        +ToPresent(dcc)*
        +ToTexture(dcc)*
        +GetTextureData()* TextureData
        +GetDepthTexture()* TextureData
        +RequestScreenshot(filePath)
    }
    class Display {
        +Initialize(width, height, name)
        +AddRenderTarget(textureManager, clearColor)
        +CreateDepthTexture(textureManager)
        +DrawImGui()
    }
    class SwapChain {
        +Initialize(textureManager, dcc, clearColor, window)
        +Resize(width, height) bool
        +Present()
    }
    class WindowsAPI {
        +Initialize(desc, hInstance)
        +GetHwnd() HWND
        +IsDestroy() bool
    }
    class RenderTexture
    class DepthTexture

    IDisplay <|-- Display
    IDisplay <|-- SwapChain
    SwapChain "1" *-- "2" Display : バックバッファ
    SwapChain *-- WindowsAPI
    Display --> "1..*" RenderTexture
    Display --> "0..1" DepthTexture
```

## 2. Renderer 関係

`Renderer` は頂点シェーダー用、`MeshRenderer` はメッシュシェーダー用。継承関係はなく、使い方をそろえた別クラス。

```mermaid
classDiagram
    direction TB
    class Renderer {
        +SetVertexBuffer(type, buffer)
        +SetIndexBuffer(buffer)
        +SetVSBuffer(type, register, buffer)
        +SetPSBuffer(type, register, buffer)
        +SetVS(name) / SetPS(name)
        +Draw(dcc)
    }
    class MeshRenderer {
        +SetASBuffer(type, register, buffer)
        +SetMSBuffer(type, register, buffer)
        +SetPSBuffer(type, register, buffer)
        +SetAS(name) / SetMS(name) / SetPS(name)
        +SetDispatchGroup(x, y, z)
        +Draw(dcc)
    }
    class DrawData {
        頂点・インデックスバッファの参照
    }
    class BufferContainer {
        +Create(type, byte, num) GPUBuffer
    }
    class GPUBuffer {
        +CopyBuffer(data, size)
        +TransitionBarrier(state)
        +Flush(cmdList)
    }
    class PSOEditor["PSO::Editor"]
    class ManagerMSType["PSO::ManagerMSType"]
    class ModelDrawer {
        +Initialize(modelData)
        +Update(camera, deltaTime)
        +Draw(dcc)
    }
    class Text {
        +SetText(text)
        +Draw(dcc)
    }
    class DirectCommandContext

    ModelDrawer *-- "*" Renderer
    Text *-- Renderer
    Renderer *-- DrawData
    Renderer *-- BufferContainer
    BufferContainer *-- "*" GPUBuffer
    Renderer --> "*" GPUBuffer
    MeshRenderer --> "*" GPUBuffer
    Renderer --> PSOEditor : PSO設定
    MeshRenderer --> ManagerMSType : PSO設定
    Renderer ..> DirectCommandContext
    MeshRenderer ..> DirectCommandContext
```

## 3. Input

`Input` がデバイスの生の状態を取得し、ゲーム側の `KeyManager` が「決定」「射撃」などの操作に変換する。

```mermaid
classDiagram
    direction LR
    class KeyManager {
        <<AppSource>>
        +Update()
        +SetKey(action, DIK, state)
        +SetButton(action, button, state)
        +SetStick(action, isLeft, direction, value, state)
        +SetMouse(action, button, state)
        +GetKeyStates() map
        +GetCursorPos() Vector2
    }
    class Input {
        +SetWindow(hwnd)
        +Update()
        +GetKeyState(keyCode) BYTE
        +GetMouseMove() Vector2
        +GetMouseButtonState() BYTE[]
        +GetXBoxButtonState(button) bool
        +GetXBoxStickState(type) Vector2
    }
    class IDisplay {
        <<abstract>>
        +GetCursorPos(cursorPos) Vector2
    }
    class DirectInput["DirectInput（キーボード・マウス）"]
    class XInput["XInput（コントローラー）"]

    KeyManager --> Input : 生の入力
    KeyManager --> IDisplay : カーソル座標の変換
    Input --> DirectInput
    Input ..> XInput
```

## 4. Compute 関係

コードから直接実行するなら `ComputeObject`、ノード画面で組んだ処理を実行するなら `ComputeTrigger` を使う。

```mermaid
classDiagram
    direction TB
    class ComputeTrigger {
        +Bind(argumentName, buffer)
        +SetCount(countName, count)
        +Fire(context)
    }
    class ComputeGraphRegistry {
        +GetOrLoad(name)$ ComputeGraph
        +DrawImGui()$
    }
    class ComputeGraph {
        +AddNode~T~(position) T
        +Connect(from, to, pin)
        +Execute(context, arguments)
        +Load() / Save()
    }
    class GraphExecution {
        +JumpTo(index)
        +GetMatchIndex(index)
    }
    class GraphNodeRegistry {
        +Create(typeName)$ GraphNode
        +Register~T~(menuLabel)$
    }
    class GraphNode {
        <<abstract>>
        +GetTypeName()*
        +Execute(execution)
        +Save(bin) / Load(bin)
        +BuildView(view, graph)*
        +DrawProperties(graph)
    }
    class TriggerNode
    class DispatchNode
    class ResourceNode
    class ArgumentNode
    class LoopBeginNode
    class LoopEndNode
    class ComputeObject {
        +SetShader(name)
        +SetGPUBuffer(type, register, buffer)
        +SetExecuteNum(num, threadSize)
        +Execute(context)
    }
    class CSPSOManager["PSO::CSPSOManager"] {
        +SetPSO(cmdList, rootConfig, shaderName) bool
        +RecompileShader(shaderName) bool
    }
    class GPUBuffer
    class ICommandContext

    ComputeGraphRegistry *-- "*" ComputeGraph
    ComputeGraphRegistry --> "*" ComputeTrigger
    ComputeTrigger --> ComputeGraph : 名前で対応
    ComputeGraph *-- "*" GraphNode
    ComputeGraph ..> GraphExecution : 実行ごとに作る
    GraphExecution --> "*" GraphNode
    GraphNodeRegistry ..> GraphNode : 種類の名前から作る
    GraphNode <|-- TriggerNode
    GraphNode <|-- DispatchNode
    GraphNode <|-- ResourceNode
    GraphNode <|-- ArgumentNode
    GraphNode <|-- LoopBeginNode
    GraphNode <|-- LoopEndNode
    DispatchNode *-- "0..1" ComputeObject
    ComputeObject --> "*" GPUBuffer
    ComputeObject --> CSPSOManager
    ComputeObject ..> ICommandContext
```

## 5. CommandContext 関係

キュー・コマンドリスト・フェンスを `ICommandContext` にまとめ、描画用とCompute用に分けている。

```mermaid
classDiagram
    direction TB
    class ICommandContext {
        +BeginFrame()
        +MiddleExecute() WaitFence
        +EndFrame()
        +WaitFenceInGPU(fence)
        +WaitFenceInCPU(fence)
        +GetCommandList()
        +BeginTimeStamp(name) / EndTimeStamp()
    }
    class DirectCommandContext["DirectCommandContext (DCC)"] {
        +MiddleExecute() WaitFence
        +SetRenderTarget(display, clear, setViewPort)
    }
    class ComputeCommandContext["ComputeCommandContext (CCC)"] {
        +Initialize(device, initCmdObjNum)
    }
    class Queue["Command::Queue"] {
        +Execute(cmdObjs) WaitFence
        +StopGPU()
    }
    class CmdObj["Command::Object (CmdObj)"] {
        +ResetCommandList()
        +GetCommandList()
    }
    class DXList["Command::DXList"] {
        CommandList + CommandAllocator
    }
    class MeasureShaderTime {
        GPU処理時間の計測
    }
    class IDisplay {
        <<abstract>>
    }

    ICommandContext <|-- DirectCommandContext
    ICommandContext <|-- ComputeCommandContext
    ICommandContext *-- Queue
    ICommandContext *-- "*" CmdObj
    ICommandContext *-- MeasureShaderTime
    CmdObj *-- "*" DXList
    Queue ..> CmdObj : 実行
    DirectCommandContext --> IDisplay : 現在の描画先
```

## 6. Assets 関係

どれも「パスを渡すと読み込み、保持しているデータを返す」という同じ役割なので、1つにまとめている。
`アセット管理クラス` と `アセットデータ` は**説明用のまとめで、実在する基底クラスではない**。

```mermaid
classDiagram
    direction LR
    class Engine {
        各管理クラスのGetterを提供
    }
    class AssetManager["アセット管理クラス"] {
        <<まとめ>>
        TextureManager
        ModelManager
        FontLoader
        AudioEngine
        +読み込み(filePath)
        +取得(filePath)
    }
    class AssetData["アセットデータ"] {
        <<まとめ>>
        TextureData
        ModelData / Animation
        FontData
        AudioClip
    }
    class AssetUser["利用するクラス"] {
        <<まとめ>>
        Renderer / ComputeObject
        ModelDrawer
        Text
        Sound
    }

    Engine *-- AssetManager
    AssetManager --> AssetData : 読み込み・保持
    AssetUser ..> AssetData : 使用
```

| 種類 | 管理クラス | 読み込み | データ | 主な利用先 |
|---|---|---|---|---|
| テクスチャ | `TextureManager` | `LoadTexture` → ハンドル | `TextureData` | `Renderer`, `ComputeObject` |
| モデル | `ModelManager` | `LoadModel` → `const ModelData*` | `ModelData`, `Animation` | `ModelDrawer` |
| フォント | `FontLoader` | `Load` → テクスチャ番号 | `FontData`（内部用） | `Text` |
| 音 | `AudioEngine` | `GetClip` → `shared_ptr<AudioClip>` | `AudioClip` | `Sound` |

- `ModelManager` と `FontLoader` は、テクスチャの作成に `TextureManager` を使う。
- `TextureData` は `GPUBuffer` の派生クラスで、さらに `RenderTexture` と `DepthTexture` に派生する。

### 再生中の音の状態（State Pattern）

`AudioVoice` は1つの再生を表し、操作への反応を現在の状態クラスに任せる。次の状態は状態クラス自身が返す。

```mermaid
classDiagram
    direction LR
    class AudioEngine {
        +Update()
        +Play() VoiceHandle
        +Pause(handle) / Resume(handle) / Stop(handle)
    }
    class AudioVoice {
        -unique_ptr~IVoiceState~ state_
        -ChangeState(next) bool
    }
    class IVoiceState {
        <<abstract>>
        +Enter(voice)*
        +Update(voice) unique_ptr~IVoiceState~
        +Play() / Pause() / Resume() / Stop()
    }

    AudioEngine *-- "*" AudioVoice
    AudioVoice *-- IVoiceState : 現在の状態
    IVoiceState <|-- FreeState
    IVoiceState <|-- PlayingState
    IVoiceState <|-- PausedState
```

```mermaid
stateDiagram-v2
    [*] --> Free
    Free --> Playing : Play
    Playing --> Paused : Pause
    Paused --> Playing : Resume
    Playing --> Free : 再生終了 / Stop
    Paused --> Free : Stop
```
