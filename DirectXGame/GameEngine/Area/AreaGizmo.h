#pragma once

class AreaShape;
class Camera;

/// @brief AreaShape をギズモで移動・Y軸回転する(Editor用)
class AreaGizmo {
public:

	/// @brief 表示の切り替えと操作の選択(Begin/Endは呼び出し側)
	void DrawOptionImGui(const AreaShape& shape);

	/// @brief ギズモを表示し、操作を shape に反映する。Displayの描画の後に呼ぶ
	/// @param id 他のギズモと区別するための名前(呼び出し側ごとに変える)
	/// @return 動かしたら true
	bool Manipulate(AreaShape& shape, const Camera* camera, const char* id);

private:

	enum class Operation {
		Translate,
		RotateY,
	};

	Operation operation_ = Operation::Translate;
	bool visible_ = true;
};
