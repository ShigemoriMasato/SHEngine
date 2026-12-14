#pragma once
#include "Data/PathProfile.h"
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class BezierFrameLUT;
class ViewportProjector;
namespace SHEngine {
	class TextureManager;
	class ModelManager;
}

/// @brief ブロック単位のコピー・貼り付け用。種類の違う部品の間でも、同じブロックなら貼り付けられる
struct PathPartClipboard {
	std::optional<PathPartRange> range;
	std::optional<PathPartTransform> transform;
	std::optional<PathPartParticle> particle;
};

/// @brief モデルのAABBのキャッシュ(プレビューとインスペクターで使う)
class ModelBoundsCache {
public:
	explicit ModelBoundsCache(SHEngine::ModelManager* modelManager) : modelManager_(modelManager) {}

	/// @brief モデルのAABB。モデルが無い・読めない場合は false
	/// @note 初めて呼ばれたモデルは読み込む
	bool Get(const std::string& model, Vector3& outMin, Vector3& outMax);

private:
	struct Bounds {
		bool valid = false;
		Vector3 min;
		Vector3 max;
	};
	SHEngine::ModelManager* modelManager_ = nullptr;
	std::unordered_map<std::string, Bounds> cache_;
};

/// @brief インスペクターに渡す、エディタ側の情報
struct PathPartEditContext {
	SHEngine::TextureManager* textureManager = nullptr;
	SHEngine::ModelManager* modelManager = nullptr;
	/// @brief 選べるモデル名の一覧
	const std::vector<std::string>* modelNames = nullptr;
	ModelBoundsCache* modelBounds = nullptr;
	PathPartClipboard* clipboard = nullptr;
	/// @brief パーティクル数の表示に使う曲線の長さ[m]
	float previewLength = 0.0f;
};

/// @brief ビューポートでのプレビューに渡す情報
struct PathPartPreviewContext {
	const ViewportProjector* projector = nullptr;
	const BezierFrameLUT* lut = nullptr;
	ModelBoundsCache* modelBounds = nullptr;
	bool selected = false;
};

/// @brief 部品の種類ごとの編集 UI。種類を増やすときはこのクラスを継承して Get / GetAll に登録する。
/// データ(PathPart)は持たず、外から借りて編集する。状態を持たないので種類ごとに1つだけ作る(コピー不可)。
class PathPartEditor {
public:

	PathPartEditor() = default;
	virtual ~PathPartEditor() = default;
	PathPartEditor(const PathPartEditor&) = delete;
	PathPartEditor& operator=(const PathPartEditor&) = delete;

	virtual PathPartType GetType() const = 0;
	/// @brief ヒエラルキーに出す短い名前
	const char* GetTypeName() const { return ToString(GetType()); }
	/// @brief 追加メニューの説明
	virtual const char* GetDescription() const = 0;

	/// @brief 新しく作った部品に、この種類の初期値を入れる
	virtual void InitializePart(PathPart& part) const = 0;
	/// @brief 種類ごとのインスペクター(名前・有効/無効などの共通部分はエディタ側で描く)
	virtual void DrawInspector(PathPart& part, PathPartEditContext& context) const = 0;
	/// @brief ビューポートに形の目安を描く
	virtual void DrawPreview(const PathPart& part, const PathPartPreviewContext& context) const = 0;

	/// @brief 種類に対応するエディタ(無ければ nullptr)
	static const PathPartEditor* Get(PathPartType type);
	/// @brief 登録されているすべてのエディタ(追加メニューの順)
	static const std::vector<const PathPartEditor*>& GetAll();

protected:

	// ---- 共通ブロックの UI。ブロックの見出しを右クリックするとコピー・貼り付けできる ----

	/// @brief ブロックの見出し(右クリックでコピー・貼り付け)
	/// @return 貼り付けが行われたか
	template<typename T>
	static bool DrawBlockHeader(const char* label, T& block, std::optional<T>* clipboard);

	/// @brief 範囲ブロックのUI
	static void DrawRangeBlock(PathPartRange& range, PathPartEditContext& context);
	/// @brief 色ブロックのUI
	static void DrawColor(PathPartParticle& particle);

	/// @brief 部品の色(選択中は明るく)
	static unsigned int PreviewColor(const PathPartPreviewContext& context, unsigned int baseColor);
};

/// @brief 連続: マスクテクスチャの断面を曲線に沿って押し出す
class ContinuousPartEditor final : public PathPartEditor {
public:
	PathPartType GetType() const override { return PathPartType::kContinuous; }
	const char* GetDescription() const override { return "断面(マスクテクスチャ)を曲線に沿って押し出す。レール・手すりなど"; }
	void InitializePart(PathPart& part) const override;
	void DrawInspector(PathPart& part, PathPartEditContext& context) const override;
	void DrawPreview(const PathPart& part, const PathPartPreviewContext& context) const override;

private:
	static void DrawMaskBlock(PathPart& part, PathPartEditContext& context);
	static void DrawMaskPreview(const PathPart& part, PathPartEditContext& context);
};

/// @brief 周期: モデルを一定間隔で並べる
class PeriodicPartEditor final : public PathPartEditor {
public:
	PathPartType GetType() const override { return PathPartType::kPeriodic; }
	const char* GetDescription() const override { return "モデルを一定の間隔で並べる。枕木・柱・装飾など"; }
	void InitializePart(PathPart& part) const override;
	void DrawInspector(PathPart& part, PathPartEditContext& context) const override;
	void DrawPreview(const PathPart& part, const PathPartPreviewContext& context) const override;

private:
	static void DrawModelBlock(PathPart& part, PathPartEditContext& context);
};
