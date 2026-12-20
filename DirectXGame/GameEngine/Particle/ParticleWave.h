#pragma once
#include <Render/Buffer/BufferContainer.h>
#include <Utility/Vector.h>
#include <cstdint>

class ParticleSystem;

/// @brief ParticleSystem のプール全体を、origin を中心とした XZ 平面上の円が広がるのに合わせて波状に出現させる。
/// 円の縁が通り過ぎた粒から見えていき、見えた粒はその瞬間から cycles 回だけ上下に揺れて止まる (出現するときだけ波打つ)。
/// どの Emitter から出した粒でも、このシステムで描かれるものは全て対象になる。
/// 描画時 (MeshShader) に見た目の位置と大きさをずらすだけなので、粒の位置のバッファは書き換えない。
/// 円の半径は Expand で広がり (maxRadius まで)、Shrink で狭まる (0 まで)。
///
/// 使い方:
///   ParticleWave wave(&fieldParticle, ParticleWave::Shape::Quad);	// MS を差し替えて b2 に Bind する
///   wave.SetOrigin(center);
///   wave.Expand();			// 広げる (Shrink で狭める)
///   wave.Update(deltaTime);	// 毎フレーム (Draw より前に) 呼ぶ
///
/// @note MS を差し替えるので、同じ ParticleSystem で SetMeshShader を別に呼ぶと波が消える
/// @note 計算は Assets/Shader/Mesh/Particle/Wave.hlsli
class ParticleWave {
public:

	/// @brief 元にする MeshShader (ParticleSystem で使っているものに合わせる)
	enum class Shape {
		Quad,	// Quad.MS.hlsl (ビルボード。isCube = false の既定)
		Plane,	// Plane.MS.hlsl (ビルボードしない板)
		Cube,	// Cube.MS.hlsl (isCube = true の既定)
		Surface,	// Surface.MS.hlsl (粒ごとの法線を向く板。rotations に法線が入っていること)
	};

	/// @brief 波の調整値。実行中にいつ変えてもよい (次の Update で反映)
	struct Config {
		float amplitude = 0.5f;		// 波の高さ [m]
		float length = 4.0f;		// 波の間隔 [m]
		float cycles = 1.0f;		// 出現してから揺れる回数。0.5 刻み (揺れ終わりで元の位置に戻って止まる)。0 なら揺れない
		float revealWidth = 2.0f;	// 0 より大きければ、範囲の外の粒を隠し、縁からこの距離[m]で大きさを 0 → 1 にする

		float expandSpeed = 10.0f;	// 範囲が広がる速さ = 波が進む速さ [m/s]
		float shrinkSpeed = 15.0f;	// 範囲が狭まる速さ [m/s]
		float maxRadius = 60.0f;	// 範囲の半径の上限 [m]
	};

	/// @param system 波をかける ParticleSystem (所有権は持たない。こちらより長く生存していること)
	/// @param shape system で使っている MeshShader の形
	ParticleWave(ParticleSystem* system, Shape shape);

	/// @brief 波の中心 (ワールド)
	void SetOrigin(const Vector3& origin) { origin_ = origin; }
	/// @brief 範囲を広げ始める。今見えている範囲は揺らさず、そこから外が波打ちながら出現する
	void Expand();
	/// @brief 範囲を狭め始める
	void Shrink() { expanding_ = false; }
	/// @brief 範囲を 0 にして止める
	void Reset();

	/// @brief 範囲と波を進めて、GPU へ送る。毎フレーム呼ぶ
	void Update(float deltaTime);

	void DrawImGui();

	// ---- 調整値 ----
	Config& GetConfig() { return config_; }
	const Config& GetConfig() const { return config_; }
	void SetConfig(const Config& config) { config_ = config; }

	/// @brief 波が進む速さ (= 範囲が広がる速さ)
	void SetSpeed(float speed) { config_.expandSpeed = speed; }
	void SetAmplitude(float amplitude) { config_.amplitude = amplitude; }

	// ---- 状態 ----
	bool IsExpanding() const { return expanding_; }
	/// @brief 範囲の半径 [m]
	float GetRadius() const { return radius_; }
	/// @brief 範囲が 0 (何も波打っていない)
	bool IsEmpty() const { return radius_ <= 0.0f; }
	const Vector3& GetOrigin() const { return origin_; }

	/// @brief Wave.hlsli の ParticleWave と同じレジスタ
	static constexpr int kRegister = 2;

private:

	static const char* GetShaderPath(Shape shape);

	/// @brief Wave.hlsli の cbuffer ParticleWave と同じ並び
	struct GPUData {
		Vector3 origin;
		float front = 0.0f;

		float time = 0.0f;
		float expandSpeed = 0.0f;
		float amplitude = 0.0f;
		float length = 0.0f;

		float cycles = 0.0f;
		float revealWidth = 0.0f;
		float settledRadius = 0.0f;
		float padding = 0.0f;
	};
	static_assert(sizeof(GPUData) == 48, "Wave.hlsli の ParticleWave と合わせる");

	ParticleSystem* system_ = nullptr;
	SHEngine::GPUBuffer* buffer_ = nullptr;

	Config config_;

	Vector3 origin_ = { 0.0f, 0.0f, 0.0f };
	float radius_ = 0.0f;
	/// @brief 半径 0 から expandSpeed で広がったとみなした経過秒数 (Expand で今の半径に合わせ直す)
	float time_ = 0.0f;
	/// @brief 広がり始める前から見えていた範囲 (揺らさない)
	float settledRadius_ = 0.0f;
	bool expanding_ = false;
};
