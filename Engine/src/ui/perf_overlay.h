#pragma once

#include <array>
#include <cstddef>

namespace strafe::ui {

// Frames per second and frame time in a corner, over a graph of recent frames.
class PerfOverlay {
public:
  // Every frame, shown or not, so the numbers are ready when it opens.
  void record(float delta_seconds);
  void draw() const;

  bool shown = false;

private:
  // Frame times in milliseconds, oldest at next_.
  std::array<float, 240> history_{};
  size_t next_ = 0;

  // The numbers shown are refreshed a few times a second so they stay readable.
  float window_seconds_ = 0.0f;
  size_t window_frames_ = 0;
  float window_max_ms_ = 0.0f;
  float fps_ = 0.0f;
  float average_ms_ = 0.0f;
  float max_ms_ = 0.0f;
};

} // namespace strafe::ui
