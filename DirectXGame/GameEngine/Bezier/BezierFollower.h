#pragma once
#include <Tool/BezierEditor/Data/BezierFrameLUT.h>
#include <Utility/Matrix.h>
#include <cstdint>
#include <string>

class BezierEditor;

/// @brief ベジエ曲線に沿って、曲線上の距離 s を時間で進める。
/// 返すのはフレーム(位置と向き)か行列だけなので、何を動かすか(エミッターの親行列・モデル・カメラ等)は知らない。
///
/// 使い方:
///   follower.SetPath(bezierEditor, "StartTrain");
///   follower.Play();					// 加速して最高速度まで (Stop で減速して止まる)
///   follower.Update(deltaTime);
///   emitter->SetParentMatrix(follower.GetMatrix());
///   carEmitter->SetParentMatrix(follower.GetMatrix(-carSpacing));	// 後ろの車両は距離をずらす
///
/// 行列は 行ベクトル(v * M) で、行が right, up, tangent(前), position。モデルの前は +Z として向く
class BezierFollower {
public:

	/// @brief 開いた曲線の端に着いたときの動き (閉じた曲線は常にループする)
	enum class EndMode : uint32_t {
		Stop,		// 端で止まる
		Loop,		// 始点に戻る
		PingPong,	// 折り返す
	};

	/// @brief 調整値。実行中にいつ変えてもよい
	struct Config {
		float maxSpeed = 10.0f;		// Play したときの速さ [m/s]
		float acceleration = 3.0f;	// 加速の大きさ [m/s^2]
		float deceleration = 5.0f;	// 減速の大きさ [m/s^2]
		EndMode endMode = EndMode::Loop;
	};

	/// @brief 沿わせる曲線。LUT は毎回 editor から名前で引く(パスの追加・削除でポインタが変わるため保持しない)
	void SetPath(const BezierEditor* editor, const std::string& name);

	/// @brief 速さを目標へ近づけ、距離を進める
	void Update(float deltaTime);

	/// @brief 最高速度へ向けて加速し始める
	void Play() { playing_ = true; }
	/// @brief 減速して止まる
	void Stop() { playing_ = false; }
	/// @brief 距離 distance の位置に置き、止める (速さ 0)
	void Reset(float distance = 0.0f);

	/// @param offset 今の距離からのずれ [m]。後ろは負。開いた曲線では両端で止まる (Loop なら閉じた曲線と同じく回り込む)
	BezierFrame GetFrame(float offset = 0.0f) const;
	/// @brief GetFrame を行列にしたもの (BezierFrameLUT::ToMatrix)
	Matrix4x4 GetMatrix(float offset = 0.0f) const;

	/// @brief 曲線があり、LUT が作られているか
	bool HasPath() const;
	/// @brief 曲線の全長 (曲線が無ければ 0)
	float GetLength() const;

	float GetDistance() const { return distance_; }
	float GetSpeed() const { return speed_; }
	bool IsPlaying() const { return playing_; }
	/// @brief 動いているか (Stop の後も止まりきるまで true)
	bool IsMoving() const { return speed_ > 0.0f; }

	Config& GetConfig() { return config_; }
	const Config& GetConfig() const { return config_; }
	void SetConfig(const Config& config) { config_ = config; }

	void DrawImGui();

private:

	const BezierFrameLUT* GetLUT() const;
	/// @brief EndMode と曲線の開閉に合わせて、距離を曲線の範囲へ収める
	float WrapDistance(const BezierFrameLUT& lut, float distance) const;

	const BezierEditor* editor_ = nullptr;
	std::string pathName_;

	Config config_;

	float distance_ = 0.0f;
	float speed_ = 0.0f;		// 速さ (0 以上)
	float direction_ = 1.0f;	// 進む向き (PingPong で反転する)
	bool playing_ = false;
};
