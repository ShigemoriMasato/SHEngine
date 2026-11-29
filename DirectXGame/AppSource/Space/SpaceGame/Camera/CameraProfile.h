#pragma once
#include <Utility/Easing.h>
#include <Utility/Vector.h>
#include <cstdint>
#include <string>
#include <vector>

class BinaryManager;

/// @brief カメラの見た目の設定1つ分。名前でコードから切り替える
struct CameraProfile {
	std::string name = "Default";

	// ================- 見た目 -================
	float distance = 10.0f;			// 注視点からカメラまでの距離(ワールド単位, 0.1～500)
	float fovY = 0.8f;				// 縦視野角(ラジアン, 0.1～2.5)
	Vector3 focusOffset = {};		// 注視点のずらし。x = カメラ右(水平), y = ワールド上, z = カメラ前(水平)
	float followSharpness = 10.0f;	// 注視点の追従の鋭さ(1/秒, 0.1～100)
	float minPitch = -1.4f;			// 見上げの限界(ラジアン, -1.55～0)
	float maxPitch = 1.4f;			// 見下ろしの限界(ラジアン, 0～1.55)
	bool overridePitch = false;		// trueなら切り替え時に pitch へ向ける(補完後はプレイヤー操作に戻る)
	float pitch = 0.3f;				// overridePitch 時の目標ピッチ(ラジアン, 正で見下ろし)

	// ================- このプロファイルに入るときの補完 -================
	bool blendEnabled = true;		// falseなら即時切り替え
	float blendDuration = 0.5f;		// 補完にかける秒数(0～10)
	EaseType easing = EaseType::EaseInOutCubic;

	void Save(BinaryManager& manager) const;
	bool Load(BinaryManager& manager);
	/// @brief NaN/Infは既定値へ、範囲外はClampする
	void Validate();
	/// @brief 名前以外のパラメータを編集する
	void DrawImGui();
};

/// @brief CameraProfile の一覧。先頭(0番)は必ず "Default" で、削除・改名できない
class CameraProfileSet {
public:
	static constexpr uint32_t kVersion = 1;
	static inline const std::string kFileName = "SpaceCameraProfiles.bin";
	static inline const std::string kDefaultName = "Default";
	static constexpr uint32_t kMaxCount = 256;

	CameraProfileSet();

	/// @brief ファイルから読み込む。失敗時は中身を変更せず false
	bool Load();
	/// @brief ファイルへ保存する。失敗時は false
	bool Save() const;

	/// @brief Default 1つだけの状態にする
	void Reset(const CameraProfile& defaultProfile);

	/// @brief 名前から番号を探す。見つからなければ -1
	int Find(const std::string& name) const;

	int Count() const { return static_cast<int>(profiles_.size()); }
	const CameraProfile& Get(int index) const { return profiles_[index]; }
	CameraProfile& Get(int index) { return profiles_[index]; }

	/// @brief 名前が重複しないよう調整して末尾に追加する。追加した番号を返す(上限なら -1)
	int Add(CameraProfile profile);
	/// @brief 削除する(0番は削除不可)
	bool Remove(int index);
	/// @brief 名前を変更する(0番は変更不可)。空・重複は調整する
	void Rename(int index, const std::string& name);

	/// @brief 全プロファイルの値と名前を検証する
	void Validate();

private:

	/// @brief base が既に使われていれば "base (2)" のように番号を付ける。ignoreIndex の名前は比較しない
	std::string MakeUniqueName(const std::string& base, int ignoreIndex = -1) const;

	std::vector<CameraProfile> profiles_;
};
