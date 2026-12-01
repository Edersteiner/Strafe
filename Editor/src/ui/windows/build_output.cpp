#include "build_output.h"

#include "core/game_runner.h"

#include "strafe/ui/theme.h"

#include <imgui.h>

#include <deque>
#include <string>

namespace strafe::editor {

namespace {

ImVec4 colorOf(OutputLine::Kind kind) {
  switch (kind) {
  case OutputLine::Kind::Error:
    return ui::color(ui::Color::Error);
  case OutputLine::Kind::Warning:
    return ui::color(ui::Color::Warning);
  case OutputLine::Kind::Note:
    return ui::color(ui::Color::TextMuted);
  case OutputLine::Kind::Plain:
    break;
  }
  return ui::color(ui::Color::Text);
}

} // namespace

void BuildOutput::draw(GameRunner &runner) {
  if (!open) {
    return;
  }
  if (ImGui::Begin("Build Output", &open)) {
    if (ImGui::Button("Clear")) {
      runner.clearOutput();
    }
    ImGui::SameLine();
    if (ImGui::Button("Copy")) {
      std::string text;
      for (const OutputLine &line : runner.output()) {
        text += line.text + '\n';
      }
      ImGui::SetClipboardText(text.c_str());
    }
    if (ImGui::BeginChild("lines", {0.0f, 0.0f}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar)) {
      const std::deque<OutputLine> &lines = runner.output();
      ImGui::PushFont(ui::monoFont(), ui::kMonoFontSize);
      ImGuiListClipper clipper;
      clipper.Begin(static_cast<int>(lines.size()));
      while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
          const OutputLine &line = lines[static_cast<size_t>(row)];
          ImGui::PushStyleColor(ImGuiCol_Text, colorOf(line.kind));
          ImGui::TextUnformatted(line.text.c_str());
          ImGui::PopStyleColor();
        }
      }
      ImGui::PopFont();
      // Follows new lines while the view is at the bottom. The scroll range is
      // last frame's, so new lines this frame still count as at the bottom.
      if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0f);
      }
    }
    ImGui::EndChild();
  }
  ImGui::End();
}

} // namespace strafe::editor
