#include "ui/perf_overlay.h"

#include <imgui.h>

#include <algorithm>

namespace strafe::ui {

namespace {

constexpr float kRefreshSeconds = 0.5f;
constexpr float kMargin = 10.0f;
constexpr ImVec2 kGraphSize(200.0f, 40.0f);
constexpr float kMinGraphMs = 1000.0f / 30.0f;

} // namespace

void PerfOverlay::record(float delta_seconds) {
  const float ms = delta_seconds * 1000.0f;
  history_[next_] = ms;
  next_ = (next_ + 1) % history_.size();

  window_seconds_ += delta_seconds;
  ++window_frames_;
  window_max_ms_ = std::max(window_max_ms_, ms);
  if (window_seconds_ >= kRefreshSeconds) {
    fps_ = static_cast<float>(window_frames_) / window_seconds_;
    average_ms_ = window_seconds_ * 1000.0f / static_cast<float>(window_frames_);
    max_ms_ = window_max_ms_;
    window_seconds_ = 0.0f;
    window_frames_ = 0;
    window_max_ms_ = 0.0f;
  }
}

void PerfOverlay::draw() const {
  if (!shown) {
    return;
  }
  const ImGuiViewport &viewport = *ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(
      ImVec2(viewport.WorkPos.x + viewport.WorkSize.x - kMargin, viewport.WorkPos.y + kMargin), ImGuiCond_Always,
      ImVec2(1.0f, 0.0f));
  // An overlay on the game, so never a window of its own with multi_window.
  ImGui::SetNextWindowViewport(viewport.ID);
  ImGui::SetNextWindowBgAlpha(0.6f);
  constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
      ImGuiWindowFlags_NoInputs;
  if (ImGui::Begin("##perf_overlay", nullptr, kFlags)) {
    ImGui::Text("%.0f FPS", fps_);
    ImGui::Text("%.2f ms, max %.2f ms", average_ms_, max_ms_);
    const float top = std::max(kMinGraphMs, *std::ranges::max_element(history_));
    ImGui::PlotLines(
        "##frame_times", history_.data(), static_cast<int>(history_.size()), static_cast<int>(next_), nullptr, 0.0f,
        top, kGraphSize);
  }
  ImGui::End();
}

} // namespace strafe::ui
