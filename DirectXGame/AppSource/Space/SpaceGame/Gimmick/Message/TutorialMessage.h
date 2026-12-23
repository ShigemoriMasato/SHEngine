#pragma once
#include "AreaMessage.h"
#include <Common/KeyConfig/InputDevice.h>

namespace SHEngine {
	class TextureManager;
}

/// @brief 操作説明。エリアトリガー "Tutorial" の中で、パーティクルが操作説明の画像の形に集まる。
/// 画像は、今使っているデバイス(キーボード / コントローラー)に合わせて切り替わる
class TutorialMessage {
public:

	/// @param planeParticle 画像を出す ParticleSystem
	TutorialMessage(SHEngine::TextureManager* textureManager, ParticleSystem* planeParticle, ICC* icc,
		AreaTriggerSystem* areaTriggerSystem);

	/// @param device 今使っているデバイス
	void Update(float deltaTime, InputDevice device);

	void DrawImGui();

	/// @brief 調整値を書き込む / 読み込む。読み込みに失敗した場合は今の値を維持する
	void SaveData(BinaryManager& file) const { message_.SaveData(file); }
	bool LoadData(BinaryManager& file) { return message_.LoadData(file); }

private:

	// TextureManager が所有する。粒の数を共有するので、2枚とも同じ大きさにすること
	SHEngine::TextureData* keyboardTexture_ = nullptr;
	SHEngine::TextureData* controllerTexture_ = nullptr;

	AreaMessage message_;
};
