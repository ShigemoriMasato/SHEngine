#pragma once
#include <string>
#include <Windows.h>


/// @brief UTF-8 → ワイド文字列
std::wstring ConvertString(const std::string& str);

/// @brief ワイド文字列 → UTF-8
std::string ConvertString(const std::wstring& str);