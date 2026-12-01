#include "editor_log.h"

#include "strafe/core/log.h"
#include "strafe/core/reflect.h"
#include "strafe/ui/theme.h"
#include "strafe/ui/widgets/text.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <deque>
#include <format>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

namespace strafe::editor {

namespace {

// Oldest lines are dropped past this, in the window and in what waits for it.
constexpr size_t kMaxLines = 10000;

// Padded like the terminal's, so copied lines line up the same way.
constexpr std::array<const char *, 5> kLevelNames{"TRACE", "DEBUG", "INFO ", "WARN ", "ERROR"};

const char *levelName(log::Level level) {
  const auto index = static_cast<size_t>(level);
  return index < kLevelNames.size() ? kLevelNames[index] : "?    ";
}

ImVec4 levelColor(log::Level level) {
  switch (level) {
  case log::Level::Error:
    return ui::color(ui::Color::Error);
  case log::Level::Warn:
    return ui::color(ui::Color::Warning);
  case log::Level::Info:
    return ui::color(ui::Color::Info);
  case log::Level::Debug:
    return ui::color(ui::Color::AccentBright);
  default:
    return ui::color(ui::Color::TextMuted);
  }
}

template <typename T> void trim(std::deque<T> &lines) {
  while (lines.size() > kMaxLines) {
    lines.pop_front();
  }
}

} // namespace

EditorLog::EditorLog() {
  if (!log::addSink(&EditorLog::onLog, this)) {
    log::warn("The editor log can't show the log, because there are too many log sinks");
  }
}

EditorLog::~EditorLog() { log::removeSink(&EditorLog::onLog, this); }

void EditorLog::onLog(void *user, const log::Record &record) {
  auto &window = *static_cast<EditorLog *>(user);
  const std::string location = record.plain ? std::string() : std::format("{}:{}", record.file, record.line);

  const std::scoped_lock lock(window.pending_mutex_);
  // One entry per line of text, so every row has the same height and the
  // clipper can skip the ones out of view.
  size_t start = 0;
  while (start <= record.message.size()) {
    const size_t end = std::min(record.message.find('\n', start), record.message.size());
    window.pending_.push_back(
        {.level = record.level,
         .plain = record.plain,
         .seconds = record.seconds,
         .location = location,
         .text = std::string(record.message.substr(start, end - start))});
    start = end + 1;
  }
  trim(window.pending_);
}

void EditorLog::collect() {
  std::deque<Line> pending;
  {
    const std::scoped_lock lock(pending_mutex_);
    pending.swap(pending_);
  }
  std::ranges::move(pending, std::back_inserter(lines_));
  trim(lines_);
}

bool EditorLog::shows(const Line &line) const {
  const size_t filter = line.plain ? kFilters - 1 : static_cast<size_t>(line.level);
  return shown_[filter] && (filter_.PassFilter(line.text.c_str()) || filter_.PassFilter(line.location.c_str()));
}

void EditorLog::copyShown() const {
  std::string text;
  for (const Line &line : lines_) {
    if (!shows(line)) {
      continue;
    }
    if (line.plain) {
      std::format_to(std::back_inserter(text), "[{:10.3f}] {}\n", line.seconds, line.text);
    } else {
      std::format_to(
          std::back_inserter(text), "[{:10.3f}] {} {} {}\n", line.seconds, levelName(line.level), line.location,
          line.text);
    }
  }
  ImGui::SetClipboardText(text.c_str());
}

void EditorLog::draw() {
  collect();
  if (!open) {
    return;
  }
  if (ImGui::Begin("Editor Log", &open)) {
    for (size_t filter = 0; filter < kFilters; ++filter) {
      const bool plain = filter == kFilters - 1;
      const auto level = static_cast<log::Level>(filter);
      const std::string label = plain ? std::string("Output") : reflect::enumLabel(level);
      if (!plain) {
        ImGui::PushStyleColor(ImGuiCol_Text, levelColor(level));
      }
      ImGui::Checkbox(label.c_str(), &shown_[filter]);
      if (!plain) {
        ImGui::PopStyleColor();
      }
      ImGui::SameLine();
    }
    filter_.Draw("##filter", 200.0f);
    ImGui::SameLine();
    if (ImGui::Button("Copy")) {
      copyShown();
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear")) {
      lines_.clear();
    }

    std::vector<const Line *> shown;
    shown.reserve(lines_.size());
    for (const Line &line : lines_) {
      if (shows(line)) {
        shown.push_back(&line);
      }
    }

    constexpr ImGuiTableFlags kFlags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
        ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingFixedFit;
    if (ImGui::BeginTable("lines", 4, kFlags)) {
      ImGui::TableSetupScrollFreeze(0, 1);
      ImGui::TableSetupColumn("Time");
      ImGui::TableSetupColumn("Level");
      ImGui::TableSetupColumn("Location");
      ImGui::TableSetupColumn("Message", ImGuiTableColumnFlags_WidthStretch);
      ImGui::TableHeadersRow();

      ImGuiListClipper clipper;
      clipper.Begin(static_cast<int>(shown.size()));
      while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
          const Line &line = *shown[static_cast<size_t>(row)];
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          ImGui::TextColored(ui::color(ui::Color::TextMuted), "%10.3f", line.seconds);
          ImGui::TableNextColumn();
          if (!line.plain) {
            ImGui::TextColored(levelColor(line.level), "%s", levelName(line.level));
          }
          ImGui::TableNextColumn();
          ui::textMuted(line.location);
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(line.text.c_str());
        }
      }
      // Follows new lines while the view is at the bottom. The scroll range is
      // last frame's, so new lines this frame still count as at the bottom.
      if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0f);
      }
      ImGui::EndTable();
    }
  }
  ImGui::End();
}

} // namespace strafe::editor
