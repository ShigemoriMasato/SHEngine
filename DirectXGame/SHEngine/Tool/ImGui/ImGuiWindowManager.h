#pragma once
#include <string>
#include <unordered_map>
#include <functional>
#include <vector>

class ImGuiWindowManager {
public:

	ImGuiWindowManager();
	~ImGuiWindowManager();

	// @brief 今後追加されるアイテムをこのグループに所属させる。
	void PushGroup(const std::string& groupName);
	// @brief ひとつ前のグループに戻る。グループがない場合は何もしない。
	void PopGroup();

	//Begin,EndをのぞいたImGuiの関数
	// @return 登録キー(グループを含むフルパス)。Removeに渡す
	std::string Add(std::function<void()> drawImGui, const std::string& name, std::string group = "");

	// @brief Addで登録したアイテムを外す。空になった親グループも消す。存在しないキーなら何もしない。
	// DrawImGui中(登録した関数の中)から呼んだ場合は、描画の後に外す。
	void Remove(const std::string& key);

	void DrawImGui();

private:

	// @brief 登録キーを即座に外す
	void RemoveImmediate(const std::string& key);

	struct Conf {
		bool isOpen = false;
	};

	struct Branch {
		Conf conf;
		std::unordered_map<std::string, Branch> children;
	};

	std::vector<std::string> groupStack_;

	std::unordered_map<std::string, std::function<void()>> drawImGuiList_;
	std::unordered_map<std::string, Branch> confTree_;

	// DrawImGui中はコンテナを走査しているため、Removeを遅らせる
	bool isDrawing_ = false;
	std::vector<std::string> pendingRemoves_;

};
