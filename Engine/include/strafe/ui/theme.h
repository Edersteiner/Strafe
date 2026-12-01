#pragma once

#include <imgui.h>

#include <cstdint>

namespace strafe::ui {

// The theme's palette. Every ImGui style color is made from these, so UI code
// that draws its own colors uses them too and stays in the same palette.
enum class Color : uint8_t {
  // Title bars, menu bar, docking space, tab strip.
  Deep,
  // Windows.
  Surface,
  // Popups, headers, table headers.
  Raised,
  // Inputs, buttons.
  Control,
  // Tabs that aren't selected.
  TabIdle,
  // The contents of a tab inside a window, and the selected tab above them.
  Panel,
  Hover,
  Pressed,
  Border,
  BorderStrong,
  Text,
  TextMuted,
  Accent,
  AccentBright,
  // Messages, such as log lines in the console.
  Error,
  Warning,
  Info,
};

// As 0xRRGGBB.
constexpr uint32_t rgb(Color token) {
  switch (token) {
  case Color::Deep:
    return 0x09090B;
  case Color::Surface:
    return 0x0D0E10;
  case Color::Raised:
    return 0x17181B;
  case Color::Control:
    return 0x1B1C20;
  case Color::TabIdle:
    return 0x101114;
  case Color::Panel:
    return 0x141518;
  case Color::Hover:
    return 0x232429;
  case Color::Pressed:
    return 0x2B2D33;
  case Color::Border:
    return 0x222327;
  case Color::BorderStrong:
    return 0x2E3036;
  case Color::Text:
    return 0xD8D9DC;
  case Color::TextMuted:
    return 0x6B6E76;
  case Color::Accent:
    return 0x5E8BFF;
  case Color::AccentBright:
    return 0x7EA2FF;
  case Color::Error:
    return 0xF26363;
  case Color::Warning:
    return 0xEDBF59;
  case Color::Info:
    return 0xABB3BF;
  }
  return 0xFF00FF;
}

// For ImGui calls that take an ImVec4, such as ImGui::TextColored.
constexpr ImVec4 color(Color token, float alpha = 1.0f) {
  const uint32_t value = rgb(token);
  return {
      static_cast<float>((value >> 16) & 0xFF) / 255.0f, static_cast<float>((value >> 8) & 0xFF) / 255.0f,
      static_cast<float>(value & 0xFF) / 255.0f, alpha};
}

// For ImDrawList calls, which take a packed ImU32. Packed the way ImGui packs
// its own colors.
inline ImU32 colorU32(Color token, float alpha = 1.0f) { return ImGui::ColorConvertFloat4ToU32(color(token, alpha)); }

void applyTheme(float dpi_scale = 1.0f);

// The UI font's bold face, for ImGui::PushFont(boldFont(), 0.0f), which keeps
// the current size.
ImFont *boldFont();

// A monospace face
ImFont *monoFont();
inline constexpr float kMonoFontSize = 14.0f;

} // namespace strafe::ui
