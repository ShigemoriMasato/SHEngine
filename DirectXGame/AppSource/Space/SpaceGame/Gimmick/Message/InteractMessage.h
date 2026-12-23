#pragma once
#include <UI/ParticleImage.h>
#include <Common/KeyConfig/InputDevice.h>
#include <InteractArea/InteractAreaHandle.h>
#include <memory>

class BinaryManager;

namespace SHEngine {
	class TextureManager;
}

/// @brief 押すボタンの案内。インタラクトエリアの中でしばらくインタラクトしないと、床面にボタンの画像が集まる。
/// インタラクトするか、エリアから出ると霧散し、待ち時間は最初から数え直す。
/// エリアが枯れている間 (WaitInitialize) は表示しない。
/// 画像は、今使っているデバイス(キーボード / コントローラー)に合わせて切り替わる
class InteractMessage {
public:

	/// @brief 調整値
	struct Config {
		float waitTime = 3.0f;	// インタラクトせずにこの時間が経つと表示する[秒]
		float fadeTime = 0.7f;	// 集まりきる / 霧散しきるまで[秒]
		float height = 0.05f;	// 床からの高さ。床と重なってちらつくのを防ぐ
		Particle::Image::Config image;

		Config();
		/// @brief 非有限の値は既定値へ戻し、範囲外の値は丸める
		void Validate();
	};

	/// @param planeParticle 画像を出す ParticleSystem
	/// @param area 案内を出すエリア(非所有)
	InteractMessage(SHEngine::TextureManager* textureManager, ParticleSystem* planeParticle, ICC* icc,
		const InteractAreaHandle* area);

	/// @brief InteractAreaSystem::Update より後、ParticleSystem::Update より前に呼ぶ
	/// @param device 今使っているデバイス
	/// @param cameraYaw カメラの向き。集まり始めたときの向きに合わせて、文字が正しく読めるように置く
	void Update(float deltaTime, InputDevice device, float cameraYaw);

	void DrawImGui();

	/// @brief 調整値を書き込む / 読み込む。読み込みに失敗した場合は今の値を維持する
	void SaveData(BinaryManager& file) const;
	bool LoadData(BinaryManager& file);

private:

	void SetConfig(const Config& config);

	const InteractAreaHandle* area_ = nullptr;

	// TextureManager が所有する。粒の数を共有するので、2枚とも同じ大きさにすること
	SHEngine::TextureData* keyboardTexture_ = nullptr;
	SHEngine::TextureData* controllerTexture_ = nullptr;
	SHEngine::TextureData* currentTexture_ = nullptr;	// 今、粒が表している画像

	std::unique_ptr<Particle::Image> image_;
	Config config_{};
	float idleTime_ = 0.0f;		// エリアの中で、インタラクトせずに経った時間[秒]
	float visibility_ = 0.0f;	// 1: 画像の形 / 0: 霧散して見えない
	float yaw_ = 0.0f;
};
