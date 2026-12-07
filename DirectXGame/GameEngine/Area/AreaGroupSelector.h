#pragma once
#include <string>
#include <vector>

/// @brief 編集するグループを1つ選ぶドロップダウン(Editor用)。一覧には GetCurrent() のグループに属するものだけを出す。
/// グループの登録や所属は呼び出し側が持ち、ここでは名前しか扱わない
class AreaGroupSelector {
public:

	/// @brief 編集するグループを選ぶ。登録済みのグループに加え、未登録でも使われているグループを出す
	/// (コードで名前を変えたときに、古い名前のものを触れなくなるのを防ぐ)
	/// @param registered 登録済みのグループ名
	/// @param used 配置済みの範囲が属しているグループ名(重複してよい)
	/// @return 編集するグループが変わったら true (使われなくなった未登録のグループから自動で移ったときも含む)
	bool DrawImGui(const char* label, const std::vector<std::string>& registered, const std::vector<std::string>& used);

	/// @brief group を別の登録済みグループへ変えるドロップダウン。変えたら編集するグループも移動先に切り替える
	/// @return 変えたら true
	bool DrawMoveToImGui(const char* label, const std::vector<std::string>& registered, std::string& group);

	/// @brief 編集中のグループ。DrawImGui を一度も呼んでいなければ空
	const std::string& GetCurrent() const { return current_; }

private:

	std::string current_;
};
