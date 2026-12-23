#pragma once
#include <Camera/Camera.h>
#include <Camera/DebugCamera.h>
#include <Utility/Easing.h>
#include <Utility/Vector.h>
#include <Space/SpaceGame/Camera/CameraProfile.h>
#include <cstdint>
#include <string>

class BinaryManager;
struct SpaceInput;

/// @brief SpaceGameカメラの操作系の調整値(見た目の値は CameraProfile 側)
struct SpaceCameraConfig {
	// v1 には distance / fovY / followSharpness / minPitch / maxPitch も含まれていた(CameraProfile へ移動)
	static constexpr uint32_t kVersion = 2;
	static inline const std::string kFileName = "SpaceCameraConfig.bin";

	float mouseSensitivity = 0.003f;// マウス1ピクセルあたりの回転量(ラジアン, 0～0.1)。即時反映
	float stickSensitivity = 3.0f;	// 右スティック最大傾き時の回転速度(ラジアン/秒, 0～20)。即時反映
	float nearClip = 0.1f;			// ニアクリップ(ワールド単位, 0.01～10)。即時反映
	float farClip = 1000.0f;		// ファークリップ(ワールド単位, 10～100000)。即時反映
	bool invertY = false;			// 上下の視点操作を反転する。即時反映
	bool mouseLookOnRightClick = false;	// trueなら右クリック中だけマウスで視点操作する。即時反映

	void Save(BinaryManager& manager) const;
	bool Load(BinaryManager& manager);
	void DrawImGui();
	/// @brief NaN/Infは既定値へ、範囲外はClampする
	void Validate();
};

/// @brief 注視点(プレイヤー)の周りを回る三人称カメラ。マウス／右スティックでヨー・ピッチを操作する。
/// 距離・視野角などはプロファイルで持ち、SetProfile で補完しながら切り替える
class SpaceCameraController {
public:

	SpaceCameraController(SHEngine::Input* input);

	/// @param screenSize 描画先の解像度(アスペクト比に使う)
	/// @param target 初期の注視点。最初は補間せず即座に合わせる
	void Initialize(const Vector2& screenSize, const Vector3& target);

	/// @brief 視点入力で回転し、プロファイルの補完を進め、注視点を補間して追従する
	void Update(float deltaTime, const Vector3& target, const SpaceInput& input);

	/// @brief 注視点と向きを、補間せずに合わせる(セーブの復元用)
	void Warp(const Vector3& target, float yaw, float pitch);

	void DrawImGui();
	/// @brief 操作系の設定とプロファイル一覧を保存する
	void SaveConfig() const;

	/// @brief プロファイルを切り替える。補完の有無・秒数・イージングは切り替え先プロファイルの設定に従う。
	/// 既にそのプロファイルなら何もしない(毎フレーム呼んでも補完はやり直さない)
	/// @return 名前が見つからなければ false(何もしない)
	bool SetProfile(const std::string& name);
	/// @brief 補完秒数だけ上書きして切り替える。0以下なら即時。イージングは切り替え先プロファイルのもの
	bool SetProfile(const std::string& name, float blendSeconds);

	const std::string& GetActiveProfileName() const { return profiles_.Get(activeIndex_).name; }
	bool IsBlending() const { return blending_; }

	const Camera* GetCamera() const { return outputCamera_; }
	const SpaceCameraConfig& GetConfig() const { return config_; }

	/// @brief 水平方向の向き(ラジアン)。0で+Z、正でX+側へ回る
	float GetYaw() const { return yaw_; }
	float GetPitch() const { return pitch_; }

	// スクリーンのリサイズが発生した時用
	void ResizeScreen(const Vector2& screenSize);

	/// @brief カメラを揺らす。揺れている最中なら、強い方・長い方を残す
	/// @param amplitude 揺れの大きさ(ワールド単位)。時間とともに 0 へ減衰する
	/// @param duration 揺れが収まるまでの秒数
	/// @param frequency 1秒あたりの揺れの回数
	void Shake(float amplitude, float duration, float frequency = 25.0f);

	/// @brief 出力するカメラを通常カメラとデバッグカメラで切り替える
	void SwapDebugCamera();

private:

	/// @brief プロファイルのうち補完される値
	struct ViewState {
		float distance = 10.0f;
		float fovY = 0.8f;
		Vector3 focusOffset = {};
		float followSharpness = 10.0f;
		float minPitch = -1.4f;
		float maxPitch = 1.4f;
	};

	static ViewState ToViewState(const CameraProfile& profile);
	/// @brief 距離は対数空間、その他は線形で補間する(t は 0～1 を超えてもよい)
	static ViewState LerpViewState(const ViewState& from, const ViewState& to, float t);

	/// @brief 補完を開始する。blend が false または duration <= 0 なら即時に切り替える
	void StartTransition(int index, bool blend, float duration, EaseType easing);
	/// @brief index のプロファイルの補完設定で切り替える
	void StartTransitionWithProfileSetting(int index);
	/// @brief 補完を進めて view_ (と overridePitch 時は pitch_) を更新する
	void UpdateView(float deltaTime);
	void UpdatePingPong(float deltaTime);

	/// @brief プロファイル削除後に、各番号を詰める
	void OnProfileRemoved(int index);
	/// @brief ファイルから読み直す(アクティブは名前で引き継ぐ)
	void ReloadFromFile();

	void DrawStatusImGui();
	void DrawProfilesImGui();
	void DrawPingPongImGui();
	/// @brief プロファイルを選ぶコンボ。変更されたら true
	bool DrawProfileCombo(const char* label, int& index) const;

	void ApplyProjection();
	void ApplyMatrix();

	SpaceCameraConfig config_{};
	CameraProfileSet profiles_;
	Camera camera_;
	Camera* outputCamera_ = nullptr;

	Vector2 screenSize_ = { 1280.0f, 720.0f };

	Vector3 focus_ = {};	// 現在の注視点(補間後, focusOffset 適用前)
	float yaw_ = 0.0f;
	float pitch_ = 0.3f;	// 正で見下ろし

	// ================- プロファイル -================
	int activeIndex_ = 0;
	int previousIndex_ = 0;	// 直前のプロファイル(ImGui の Back 用)
	ViewState view_{};		// 現在の(補完後の)値

	// ================- 補完 -================
	bool blending_ = false;
	int blendFromIndex_ = 0;	// 表示用。削除された場合は -1
	ViewState blendFrom_{};
	float blendTime_ = 0.0f;
	float blendDuration_ = 0.0f;
	EaseType blendEasing_ = EaseType::Linear;
	bool blendPitch_ = false;
	float blendPitchFrom_ = 0.0f;

	// ================- カメラシェイク(保存しない) -================
	/// @brief 揺れを進めて shakeOffset_ を更新する
	void UpdateShake(float deltaTime);
	float shakeAmplitude_ = 0.0f;
	float shakeDuration_ = 0.0f;
	float shakeTime_ = 0.0f;
	float shakeFrequency_ = 25.0f;
	float shakeSeed_ = 0.0f;
	Vector3 shakeOffset_ = {};	// カメラのローカル(x:右 y:上)のずれ

	// ================- ImGui(保存しない) -================
	int selectedIndex_ = 0;
	int nameBufferIndex_ = -1;	// nameBuffer_ が何番の名前を保持しているか
	char nameBuffer_[64] = {};
	bool pingPongEnabled_ = false;
	int pingPongA_ = 0;
	int pingPongB_ = 0;
	float pingPongInterval_ = 2.0f;
	float pingPongTimer_ = 0.0f;
	std::string saveMessage_;

private:
	DebugCamera debugCamera_;
};
