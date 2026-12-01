#include "strafe/ui/widgets/text.h"

#include "strafe/ui/theme.h"

#include <imgui.h>

#include <string_view>

namespace strafe::ui {

void textMuted(std::string_view text) {
  ImGui::PushStyleColor(ImGuiCol_Text, color(Color::TextMuted));
  ImGui::TextUnformatted(text.data(), text.data() + text.size());
  ImGui::PopStyleColor();
}

void textHelp(std::string_view text) {
  if (text.empty()) {
    return;
  }
  ImGui::PushTextWrapPos(0.0f);
  textMuted(text);
  ImGui::PopTextWrapPos();
}

void heading(std::string_view title, std::string_view subtitle) {
  ImGui::PushFont(boldFont(), 0.0f);
  ImGui::TextUnformatted(title.data(), title.data() + title.size());
  ImGui::PopFont();
  if (!subtitle.empty()) {
    textMuted(subtitle);
  }
}

} // namespace strafe::ui
