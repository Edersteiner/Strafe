#include "strafe/ui/theme.h"

#include "strafe/core/log.h"
#include "strafe/core/utils.h"

#include <imgui.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

namespace strafe::ui {

namespace {

// For the shades of black and white that sit outside the palette.
constexpr ImVec4 hex(uint32_t rgb, float alpha = 1.0f) {
  return {
      static_cast<float>((rgb >> 16) & 0xFF) / 255.0f, static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
      static_cast<float>(rgb & 0xFF) / 255.0f, alpha};
}

void applySizes(ImGuiStyle &style) {
  style.WindowPadding = {8.0f, 8.0f};
  style.FramePadding = {7.0f, 4.0f};
  style.CellPadding = {4.0f, 2.0f};
  style.ItemSpacing = {7.0f, 5.0f};
  style.ItemInnerSpacing = {4.0f, 4.0f};
  // Wide enough that tree lines reach visibly from a parent to its children.
  style.IndentSpacing = 18.0f;
  style.ScrollbarSize = 10.0f;
  style.GrabMinSize = 8.0f;

  style.WindowRounding = 6.0f;
  style.ChildRounding = 4.0f;
  style.PopupRounding = 6.0f;
  style.FrameRounding = 4.0f;
  style.ScrollbarRounding = 8.0f;
  style.GrabRounding = 3.0f;
  style.TabRounding = 4.0f;

  style.WindowBorderSize = 1.0f;
  style.ChildBorderSize = 1.0f;
  style.PopupBorderSize = 1.0f;
  style.FrameBorderSize = 1.0f;
  style.TabBorderSize = 0.0f;
  style.TabBarBorderSize = 1.0f;
  style.TabBarOverlineSize = 1.0f;

  // Every tree draws lines from a folder to its children, like a file tree.
  style.TreeLinesFlags = ImGuiTreeNodeFlags_DrawLinesToNodes;
  style.TreeLinesRounding = 4.0f;
  style.DockingSeparatorSize = 1.0f;
  style.SeparatorTextBorderSize = 1.0f;
  style.SeparatorTextPadding = {8.0f, 2.0f};

  style.WindowTitleAlign = {0.0f, 0.5f};
  style.WindowMenuButtonPosition = ImGuiDir_None;
  style.ColorButtonPosition = ImGuiDir_Right;
}

void applyColors(ImGuiStyle &style) {
  ImVec4 *c = style.Colors;

  c[ImGuiCol_Text] = color(Color::Text);
  c[ImGuiCol_TextDisabled] = color(Color::TextMuted);
  c[ImGuiCol_TextLink] = color(Color::AccentBright);
  c[ImGuiCol_TextSelectedBg] = color(Color::Accent, 0.30f);
  c[ImGuiCol_InputTextCursor] = color(Color::Text);

  c[ImGuiCol_WindowBg] = color(Color::Surface);
  c[ImGuiCol_ChildBg] = color(Color::Surface, 0.0f);
  c[ImGuiCol_PopupBg] = color(Color::Raised);
  c[ImGuiCol_MenuBarBg] = color(Color::Deep);
  c[ImGuiCol_ModalWindowDimBg] = hex(0x000000, 0.60f);

  c[ImGuiCol_Border] = color(Color::Border);
  c[ImGuiCol_BorderShadow] = hex(0x000000, 0.0f);

  c[ImGuiCol_FrameBg] = color(Color::Control);
  c[ImGuiCol_FrameBgHovered] = color(Color::Hover);
  c[ImGuiCol_FrameBgActive] = color(Color::Pressed);

  c[ImGuiCol_TitleBg] = color(Color::Deep);
  c[ImGuiCol_TitleBgActive] = color(Color::Deep);
  c[ImGuiCol_TitleBgCollapsed] = color(Color::Deep);

  c[ImGuiCol_ScrollbarBg] = hex(0x000000, 0.0f);
  c[ImGuiCol_ScrollbarGrab] = color(Color::Pressed);
  c[ImGuiCol_ScrollbarGrabHovered] = color(Color::BorderStrong);
  c[ImGuiCol_ScrollbarGrabActive] = color(Color::TextMuted);

  c[ImGuiCol_CheckMark] = color(Color::Accent);
  c[ImGuiCol_CheckboxSelectedBg] = color(Color::Control);
  c[ImGuiCol_SliderGrab] = color(Color::Accent);
  c[ImGuiCol_SliderGrabActive] = color(Color::AccentBright);

  c[ImGuiCol_Button] = color(Color::Control);
  c[ImGuiCol_ButtonHovered] = color(Color::Hover);
  c[ImGuiCol_ButtonActive] = color(Color::Pressed);

  c[ImGuiCol_Header] = color(Color::Raised);
  c[ImGuiCol_HeaderHovered] = color(Color::Hover);
  c[ImGuiCol_HeaderActive] = color(Color::Pressed);

  c[ImGuiCol_Separator] = color(Color::Border);
  c[ImGuiCol_SeparatorHovered] = color(Color::Accent, 0.60f);
  c[ImGuiCol_SeparatorActive] = color(Color::Accent);

  c[ImGuiCol_ResizeGrip] = hex(0x000000, 0.0f);
  c[ImGuiCol_ResizeGripHovered] = color(Color::Accent, 0.50f);
  c[ImGuiCol_ResizeGripActive] = color(Color::Accent);

  c[ImGuiCol_Tab] = color(Color::TabIdle);
  c[ImGuiCol_TabHovered] = color(Color::Hover);
  c[ImGuiCol_TabSelected] = color(Color::Surface);
  c[ImGuiCol_TabSelectedOverline] = color(Color::Accent);
  c[ImGuiCol_TabDimmed] = color(Color::TabIdle);
  c[ImGuiCol_TabDimmedSelected] = color(Color::Surface);
  c[ImGuiCol_TabDimmedSelectedOverline] = hex(0x000000, 0.0f);

  c[ImGuiCol_DockingPreview] = color(Color::Accent, 0.35f);
  c[ImGuiCol_DockingEmptyBg] = color(Color::Deep);

  c[ImGuiCol_PlotLines] = color(Color::Accent);
  c[ImGuiCol_PlotLinesHovered] = color(Color::AccentBright);
  c[ImGuiCol_PlotHistogram] = color(Color::Accent);
  c[ImGuiCol_PlotHistogramHovered] = color(Color::AccentBright);

  c[ImGuiCol_TableHeaderBg] = color(Color::Raised);
  c[ImGuiCol_TableBorderStrong] = color(Color::Border);
  c[ImGuiCol_TableBorderLight] = color(Color::Border, 0.60f);
  c[ImGuiCol_TableRowBg] = hex(0x000000, 0.0f);
  c[ImGuiCol_TableRowBgAlt] = hex(0xFFFFFF, 0.02f);
  c[ImGuiCol_TreeLines] = color(Color::TextMuted, 0.45f);

  c[ImGuiCol_DragDropTarget] = color(Color::Accent);
  c[ImGuiCol_DragDropTargetBg] = color(Color::Accent, 0.12f);
  c[ImGuiCol_UnsavedMarker] = color(Color::Text);

  c[ImGuiCol_NavCursor] = color(Color::Accent);
  c[ImGuiCol_NavWindowingHighlight] = hex(0xFFFFFF, 0.60f);
  c[ImGuiCol_NavWindowingDimBg] = hex(0x000000, 0.50f);
}

// Shipped in Engine/fonts and staged next to every app, so the UI looks the
// same on every machine. Relative to the engine root.
constexpr std::string_view kRegularFont = "fonts/Cantarell-Regular.otf";
constexpr std::string_view kBoldFont = "fonts/Cantarell-Bold.otf";
// Merged into both, so strafe/ui/icons.h works in regular and bold text.
constexpr std::string_view kIconFont = "fonts/Phosphor-Fill.ttf";
// For program output, whose columns only line up in a monospace font.
constexpr std::string_view kMonoFont = "fonts/MesloLGS-Regular.ttf";

ImFont *&boldSlot() {
  static ImFont *font = nullptr;
  return font;
}

ImFont *&monoSlot() {
  static ImFont *font = nullptr;
  return font;
}

constexpr float kFontSize = 15.0f;
constexpr float kTextOffsetY = -1.0f;
constexpr float kIconOffsetY = 1.0f;

ImFont *addFont(std::string_view relative_path, const ImFontConfig &config) {
  const std::string path = utils::engineRoot() + std::string(relative_path);
  std::error_code error;
  if (!std::filesystem::exists(path, error)) {
    log::error("{}: a UI font is missing", path);
    return nullptr;
  }
  return ImGui::GetIO().Fonts->AddFontFromFileTTF(path.c_str(), kFontSize, &config);
}

ImFont *addTextFont(std::string_view relative_path) {
  ImFontConfig config;
  config.GlyphOffset.y = kTextOffsetY;
  return addFont(relative_path, config);
}

// Into the font added just before, which is how ImGui merges.
void mergeIcons() {
  ImFontConfig config;
  config.MergeMode = true;
  config.GlyphOffset.y = kIconOffsetY;
  addFont(kIconFont, config);
}

void loadFonts() {
  // The first font added is the default.
  ImFont *regular = addTextFont(kRegularFont);
  if (regular == nullptr) {
    regular = ImGui::GetIO().Fonts->AddFontDefaultVector();
  }
  mergeIcons();
  ImFont *bold = addTextFont(kBoldFont);
  if (bold != nullptr) {
    mergeIcons();
  }
  boldSlot() = bold != nullptr ? bold : regular;
  // Centred in its line as it is, unlike Cantarell, so it needs no offset.
  ImFont *mono = addFont(kMonoFont, ImFontConfig{});
  monoSlot() = mono != nullptr ? mono : regular;
}

} // namespace

ImFont *boldFont() { return boldSlot(); }

ImFont *monoFont() { return monoSlot(); }

void applyTheme(float dpi_scale) {
  ImGuiStyle &style = ImGui::GetStyle();
  ImGui::StyleColorsDark(&style);
  applySizes(style);
  applyColors(style);

  style.ScaleAllSizes(dpi_scale);
  style.FontScaleDpi = dpi_scale;

  loadFonts();
  style.FontSizeBase = kFontSize;
}

} // namespace strafe::ui
