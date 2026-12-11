#pragma once
#include "Vector.h"

/// @brief 0xRRGGBBAA を 0～1 の RGBA に変換する
Vector4 ConvertColor(uint32_t color);

/// @brief 0～1 の RGBA を 0xRRGGBBAA に変換する
uint32_t ConvertColor(const Vector4& color);

/// @brief ImGuiの色(0xAABBGGRR)を 0～1 の RGBA に変換する
Vector4 ConvertColorForImGui(uint32_t color);

/// @brief 0～1 の RGBA を ImGuiの色(0xAABBGGRR)に変換する
uint32_t ConvertColorForImGui(const Vector4& color);
