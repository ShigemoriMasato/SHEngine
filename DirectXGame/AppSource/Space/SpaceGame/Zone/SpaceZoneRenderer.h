#pragma once
#include <Space/SpaceGame/Render/InstancedModelRenderer.h>
#include <Utility/Vector.h>
#include <cstdint>
#include <string>
#include <vector>

class BinaryManager;
class Camera;
struct SpaceZoneLayout;

/// @brief ゾーンの見た目の調整値
struct SpaceZoneVisualConfig {
	static constexpr uint32_t kVersion = 1;
	static inline const std::string kFileName = "SpaceZoneVisualConfig.bin";

	float dotRadius = 0.06f;			// 円柱の点の半径(0.005～10)
	float ringDotSpacing = 0.5f;		// 上下のリングの点の間隔(0.05～100)
	int32_t middleRingCount = 4;		// 上下の間に並べる点線リングの数(0～32)
	float middleDotSpacing = 1.2f;		// 間のリングの点の間隔(0.05～100)
	float guideDotRadius = 0.04f;		// ガイド線の点の半径(0.005～10)
	float guideDotSpacing = 1.5f;		// ガイド線の点の間隔(0.05～100)

	Vector4 idleColor = { 0.2f, 0.9f, 0.45f, 1.0f };		// 通常
	Vector4 candidateColor = { 0.6f, 1.0f, 0.75f, 1.0f };	// プレイヤーが中にいて、Interactできる
	Vector4 runningColor = { 0.1f, 0.45f, 0.2f, 1.0f };		// イベント実行中
	Vector4 middleRingScale = { 0.5f, 0.5f, 0.5f, 1.0f };	// 間のリングの色に掛ける値
	Vector4 guideColor = { 0.15f, 0.55f, 0.3f, 1.0f };

	void Save(BinaryManager& manager) const;
	bool Load(BinaryManager& manager);
	void DrawImGui();
	void Validate();
};

/// @brief ゾーンの円柱(点線のリング)とゾーン同士をつなぐガイド線を、小さな球の並びで描く
class SpaceZoneRenderer {
public:

	static constexpr uint32_t kMaxInstanceCount = 32768;
	// 1リングあたりの点の上限(半径が大きすぎるときに増えすぎないように)
	static constexpr int kMaxDotsPerRing = 1024;

	enum class ZoneLook {
		Idle,
		Candidate,
		Running,
	};

	/// @param model 点に使うモデル(ModelManager所有, 非所有)
	void Initialize(const ModelData* model);

	/// @brief 今回描くものを最初から積み直す
	void Begin();
	void AddZone(const SpaceZoneLayout& layout, ZoneLook look);
	/// @brief from から to へガイド線の点を並べる
	void AddGuide(const Vector3& from, const Vector3& to);
	/// @brief 積んだインスタンスをGPUへ転送する
	void End();

	void Draw(DCC* dcc, const Camera* camera);
	void DrawImGui();

	void LoadConfig();
	void SaveConfig() const;

private:

	void AddRing(const Vector3& center, float radius, float spacing, float dotScale, const Vector4& color);
	void AddDot(const Vector3& position, float dotScale, const Vector4& color);

	SpaceZoneVisualConfig config_{};

	InstancedModelRenderer renderer_;
	std::vector<ModelInstance> instances_;
	float modelRadius_ = 0.5f;
};
