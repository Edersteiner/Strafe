#pragma once

#include "input/input_manager.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

// A .demo file: the world when recording started, then what the game read of
// time and input in each frame after it. Binary and little endian:
//
//   header   "STRAFEDM", u32 version, string title, string build,
//            u32 frame count, f64 seconds, string save
//   frame    f32 delta seconds, u8 parts, then each part its flags name:
//            kMouse      f32 x, f32 y
//            kNewActions u32 count, each a string, numbered on from the last
//            kChanges    u32 count, each u16 action, u8 player, f32 axis value
//                        and u8 flags: 1 pressed, 2 just pressed, 4 just released
//            kRelativeMouse, which holds nothing, while the mouse is relative
//            kCheck      u32 count, each a string name and u64 hash
//
// A string is a u32 length and its bytes. An action's state only appears in
// the frames where it changed, and starts released.
namespace strafe::demo {

// Bumped whenever a reader of an older file would misread a newer one.
inline constexpr uint32_t kFormatVersion = 1;

// A hash of one part of the world, by name: a component's pool or the entity
// ids. Playback compares them to find where it drifts from the recording.
struct StateHash {
  std::string name;
  uint64_t hash = 0;

  bool operator==(const StateHash &) const = default;
};

// One recorded frame.
struct Frame {
  float delta_seconds = 0.0f;
  input::InputSnapshot input;
  // The world before this frame's update, in some frames only.
  std::optional<std::vector<StateHash>> check;

  bool operator==(const Frame &) const = default;
};

struct Header {
  // The game's, which a demo can only play in.
  std::string title;
  // "debug" or "release". Floats only repeat exactly in the build that
  // recorded them.
  std::string build;
  uint32_t frame_count = 0;
  // Every frame's delta seconds added up.
  double seconds = 0.0;
  // The world when recording started, as a .save file holds it.
  std::string save;
};

// Builds a demo in memory, one frame at a time.
class Writer {
public:
  Writer(std::string title, std::string build, std::string save);

  void add(const Frame &frame);
  const Header &header() const { return header_; }
  // Replaces path whole, so a demo is never half written.
  bool write(const std::filesystem::path &path) const;

private:
  using States = std::array<input::InputAction::PlayerState, input::kMaxPlayers>;

  Header header_;
  std::string frames_;
  // Each action's number in the file, and its state in the last frame.
  std::unordered_map<std::string, uint16_t> numbers_;
  std::vector<States> states_;
};

// Plays a demo back one frame at a time.
class Reader {
public:
  // Empty after logging when path isn't a demo this build reads.
  static std::optional<Reader> open(const std::filesystem::path &path);

  const Header &header() const { return header_; }
  // Empty at the end, or after logging a damaged frame.
  std::optional<Frame> next();

private:
  Reader() = default;

  // Empty after logging, so the demo ends there.
  std::optional<Frame> damaged();

  std::string path_;
  Header header_;
  std::string bytes_;
  size_t position_ = 0;
  uint32_t frames_read_ = 0;
  std::vector<input::InputSnapshot::Action> actions_;
};

} // namespace strafe::demo
