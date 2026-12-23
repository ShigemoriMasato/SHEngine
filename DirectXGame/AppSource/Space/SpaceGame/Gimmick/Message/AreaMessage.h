#pragma once
#include <UI/ParticleImage.h>
#include <AreaTrigger/AreaTriggerSystem.h>
#include <Utility/Vector.h>
#include <memory>
#include <string>

class BinaryManager;

/// @brief エリアに入っている間だけ、パーティクルで画像を表示する
class AreaMessage {
public:

	/// @brief 調整値
	struct Config {
		Vector3 position = { 0.0f, 0.0f, 0.0f };	// 画像の中心(ワールド)
		float fadeTime = 0.7f;						// 集まりきる / 霧散しきるまで[秒]
		Particle::Image::Config image;
	};

	/// @param textureData 最初に表示する画像(非所有)
	/// @param triggerName 登録済みのエリアトリガーの名前
	AreaMessage(SHEngine::TextureData* textureData, ParticleSystem* planeParticle, ICC* icc,
		AreaTriggerSystem* areaTriggerSystem, const std::string& triggerName);

	/// @brief 表示する画像を変える。見えている間は、いったん霧散させてから新しい画像で集め直す
	/// @note 粒の数は最初の画像で決まるので、それより大きい画像は渡さないこと
	void SetTexture(SHEngine::TextureData* textureData);

	void SetConfig(const Config& config);

	/// @brief AreaTriggerSystem::Update より後、ParticleSystem::Update より前に呼ぶ
	void Update(float deltaTime);

	void DrawImGui();

	/// @brief 調整値を書き込む / 読み込む。読み込みに失敗した場合は今の値を維持する
	void SaveData(BinaryManager& file) const;
	bool LoadData(BinaryManager& file);

private:

	std::unique_ptr<Particle::Image> image_;
	Config config_{};
	float visibility_ = 0.0f;	// 1: 画像の形 / 0: 霧散して見えない

	SHEngine::TextureData* currentTexture_ = nullptr;	// 今、粒が表している画像
	SHEngine::TextureData* targetTexture_ = nullptr;	// 表示したい画像。違う間は霧散させる

	AreaTriggerSystem* areaTriggerSystem_ = nullptr;
	const std::string triggerName_;
};
