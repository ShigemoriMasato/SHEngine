#pragma once
#include <Windows.h>
#include <Core/DXDevice.h>
#include <Core/Command/CommandObject.h>

namespace SHEngine::Screen {

	/**
	 * @class WindowsAPI
	 * @brief Windows APIを管理するクラス
	 *
	 * ウィンドウの作成、メッセージループの管理、入力処理など、
	 * Windows APIに関連する機能を提供する。
	 */
	class WindowsAPI {
	public:

		~WindowsAPI();

		/// @brief ウィンドウの作成に使う設定
		struct WindowDesc {
			int width;					///< ウィンドウの幅
			int height;					///< ウィンドウの高さ
			std::wstring windowName;	///< ウィンドウのタイトル
			std::function<LRESULT(HWND, UINT, WPARAM, LPARAM)> wndProc;			///< ウィンドウプロシージャの関数ポインタ
		};
		void Initialize(WindowDesc& desc, HINSTANCE hInstance);

		/// @brief Windowsから呼ばれるウィンドウプロシージャ
		static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

		bool IsCloseButtonPushed() const { return isPushCloseButton_; }

		HWND GetHwnd() const { return hwnd_; }
		std::pair<int, int> GetWindowSize() const { return { width_, height_ }; }

		bool IsDestroy() const { return isDestoroy_; }

		/// @brief WM_SIZEで要求されたリサイズを受け取る(受け取ると要求は消える)。
		/// 最小化や0サイズのときは要求を出さない
		/// @return 要求があれば true
		bool ConsumeResizeRequest(int& width, int& height);

	private:

		HWND hwnd_ = nullptr;	///< ウィンドウハンドル
		WNDCLASS wc_;

		WindowDesc desc_;		///< ウィンドウの説明
		Logger logger_;			///< ロガー

		int width_ = 0;			///< ウィンドウの幅
		int height_ = 0;		///< ウィンドウの高さ

		bool isPushCloseButton_ = false;	///< ウィンドウのクローズボタンが押されたかどうか

		bool isDestoroy_ = false;	///< ウィンドウが破棄されたかどうか

		bool resizeRequested_ = false;	///< WM_SIZEでリサイズが要求されたか
		int requestedWidth_ = 0;		///< 要求されたクライアント幅
		int requestedHeight_ = 0;		///< 要求されたクライアント高さ
	};
}
