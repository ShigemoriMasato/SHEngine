#pragma once
#include <string>
#include <map>
#include <unordered_map>
#include <functional>
#include <vector>

// @brief ImGuiの調整項目をグループごとにまとめ、ウィンドウとして表示する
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

	// @brief ウィンドウの開閉状態をファイルから読み込む
	void LoadOpenStates();
	// @brief ウィンドウの開閉状態をファイルに書き出す
	void SaveOpenStates();
	// @brief 開閉状態を記録する。変化があれば保存待ちにする
	void RecordOpenState(const std::string& key, bool isOpen);

	static inline const std::string kSaveDirectory = "Assets/Json/";
	static inline const std::string kSaveFilePath = kSaveDirectory + "ImGuiWindowState.json";

	// 登録キー -> 開いているか。現在登録されていないキーも消さずに保持し、次回以降に引き継ぐ
	std::map<std::string, bool> savedOpenStates_;
	bool isOpenStateDirty_ = false;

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
