#pragma once
#include <Utility/Vector.h>
#include <memory>
#include <string_view>
#include <vector>

class BinaryManager;

/// @brief 点線で描く線分(デバッグ表示用)
struct AreaLine {
	Vector3 from;
	Vector3 to;
};

/// @brief 範囲の形状(抽象)。移動制限など、範囲を使うもので共有する。判定は「半径 r の球」に対して行う。
/// 形状を増やすときは、このクラス(またはYRangeShape)を継承し、AreaShape.cpp の生成表に1行足す
class AreaShape {
public:

	virtual ~AreaShape() = default;

	// ================- 判定 -================
	/// @brief 球を内側へ戻した中心。既に内側ならそのまま返す
	virtual Vector3 ClampInside(const Vector3& p, float r) const = 0;
	/// @brief 球を外側へ押し出した中心。当たっていなければそのまま返す
	virtual Vector3 PushOutside(const Vector3& p, float r) const = 0;
	/// @brief 点から形状までの距離。内側(境界を含む)なら 0
	float Distance(const Vector3& p) const;
	/// @brief 点が内側(境界を含む)にあるか
	bool Contains(const Vector3& p) const { return Distance(p) <= 0.0f; }

	// ================- 生成・保存 -================
	/// @brief 保存に使う型名(生成表の名前と一致させる)
	virtual const char* GetTypeName() const = 0;
	virtual std::unique_ptr<AreaShape> Clone() const = 0;
	virtual void Save(BinaryManager& manager) const = 0;
	virtual bool Load(BinaryManager& manager) = 0;
	/// @brief NaN/Infは既定値へ、範囲外はClampする
	virtual void Validate() = 0;

	// ================- Editor -================
	/// @return 値を変更したら true
	virtual bool DrawImGui() = 0;
	/// @brief デバッグ表示の線分を out に追加する
	virtual void CollectLines(std::vector<AreaLine>& out) const = 0;

	/// @brief ギズモの位置(ワールド)
	virtual Vector3 GetPivot() const = 0;
	/// @brief ギズモで動かした位置を反映する
	virtual void SetPivot(const Vector3& pivot) = 0;
	/// @brief ギズモでY軸回転できるか
	virtual bool CanRotateY() const { return false; }
	/// @brief Y軸回転(ラジアン)。左手系・Y上で、正の値は +Z を +X へ向ける向き
	virtual float GetYaw() const { return 0.0f; }
	virtual void SetYaw([[maybe_unused]] float yaw) {}
	/// @brief ギズモでYを動かすときのスナップ量(0ならスナップしない)
	virtual float GetSnapY() const { return 0.0f; }
};

/// @brief XZ平面の形状 + Yの区間 [bottomY, topY] を持つ形状(抽象)。
/// 内側へ戻すときはXZとYの両方を補正し、外側へ押し出すときはYが重なっている場合だけXZで押し出す
class YRangeShape : public AreaShape {
public:

	/// @brief Yを編集するときの丸め単位(ワールド単位)。bottomY / topY はこの倍数に揃える
	static constexpr float kYSnap = 0.5f;

	Vector3 ClampInside(const Vector3& p, float r) const final;
	Vector3 PushOutside(const Vector3& p, float r) const final;

	void Save(BinaryManager& manager) const override;
	bool Load(BinaryManager& manager) override;
	void Validate() override;
	bool DrawImGui() override;

	Vector3 GetPivot() const final;
	void SetPivot(const Vector3& pivot) final;
	float GetSnapY() const final { return kYSnap; }

	/// @brief kYSnap の倍数に丸める
	static float SnapY(float y);

	float GetBottomY() const { return bottomY_; }
	float GetTopY() const { return topY_; }

protected:

	/// @brief XZで円を内側へ戻す / 外側へ押し出す
	virtual Vector2 ClampInsideXZ(const Vector2& p, float r) const = 0;
	virtual Vector2 PushOutsideXZ(const Vector2& p, float r) const = 0;

	/// @brief Yの両端をそれぞれ丸める(値を直接編集したとき用)
	void SnapEdgesY();
	/// @brief Yの下端を丸めて揃え、高さを保ったまま上端も揃える(移動用)
	void SnapMoveY();

	Vector2 center_ = { 0.0f, 0.0f };	// XZの中心(x = ワールドX, y = ワールドZ)
	float bottomY_ = 0.0f;				// Yの下端(kYSnap の倍数)
	float topY_ = 2.0f;					// Yの上端(kYSnap の倍数, bottomY + kYSnap 以上)
};

/// @brief Y軸に沿った円柱
class CylinderShape final : public YRangeShape {
public:

	static constexpr const char* kTypeName = "Cylinder";

	CylinderShape() = default;
	/// @param bottomCenter 底の中心(ワールド)
	CylinderShape(const Vector3& bottomCenter, float radius, float height);

	float GetRadius() const { return radius_; }

	const char* GetTypeName() const override { return kTypeName; }
	std::unique_ptr<AreaShape> Clone() const override { return std::make_unique<CylinderShape>(*this); }
	void Save(BinaryManager& manager) const override;
	bool Load(BinaryManager& manager) override;
	void Validate() override;
	bool DrawImGui() override;
	void CollectLines(std::vector<AreaLine>& out) const override;

protected:

	Vector2 ClampInsideXZ(const Vector2& p, float r) const override;
	Vector2 PushOutsideXZ(const Vector2& p, float r) const override;

private:

	float radius_ = 1.0f;	// 半径(0.05～100000)
};

/// @brief Y軸回転だけできる箱(XZは回転した矩形、Yは区間)
class BoxShape final : public YRangeShape {
public:

	static constexpr const char* kTypeName = "Box";

	const char* GetTypeName() const override { return kTypeName; }
	std::unique_ptr<AreaShape> Clone() const override { return std::make_unique<BoxShape>(*this); }
	void Save(BinaryManager& manager) const override;
	bool Load(BinaryManager& manager) override;
	void Validate() override;
	bool DrawImGui() override;
	void CollectLines(std::vector<AreaLine>& out) const override;

	bool CanRotateY() const override { return true; }
	float GetYaw() const override { return yaw_; }
	void SetYaw(float yaw) override;

protected:

	Vector2 ClampInsideXZ(const Vector2& p, float r) const override;
	Vector2 PushOutsideXZ(const Vector2& p, float r) const override;

private:

	/// @brief ローカルのX軸・Z軸(XZ平面, ワールド)
	Vector2 GetAxisX() const;
	Vector2 GetAxisZ() const;
	Vector2 ToLocal(const Vector2& p) const;
	Vector2 ToWorld(const Vector2& local) const;

	Vector2 halfExtent_ = { 1.0f, 1.0f };	// ローカルXZの半分の大きさ(0.05～100000)
	float yaw_ = 0.0f;						// Y軸回転(ラジアン, -π～π)
};

/// @brief 形状の生成表
namespace AreaShapeFactory {

	/// @brief 生成できる型名の一覧(Editorの選択肢)
	const std::vector<const char*>& GetTypeNames();
	/// @brief 型名から生成する。未知の型名なら nullptr
	std::unique_ptr<AreaShape> Create(std::string_view typeName);
}
