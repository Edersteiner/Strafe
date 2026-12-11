#include "demo/demo_file.h"

#include "strafe/app_data.h"
#include "strafe/core/log.h"

#include <algorithm>
#include <bit>
#include <concepts>
#include <fstream>
#include <iterator>
#include <limits>
#include <string_view>
#include <utility>

namespace strafe::demo {

namespace {

constexpr std::string_view kMagic = "STRAFEDM";

// The parts a frame holds besides its delta seconds, as bits.
constexpr uint8_t kMouse = 1;
constexpr uint8_t kNewActions = 2;
constexpr uint8_t kChanges = 4;
constexpr uint8_t kRelativeMouse = 8;
constexpr uint8_t kCheck = 16;
constexpr uint8_t kParts = kMouse | kNewActions | kChanges | kRelativeMouse | kCheck;

// A changed state's flags, as bits.
constexpr uint8_t kPressed = 1;
constexpr uint8_t kJustPressed = 2;
constexpr uint8_t kJustReleased = 4;

// Appends little endian values, whatever the machine's order.
class ByteWriter {
public:
  explicit ByteWriter(std::string &out) : out_(out) {}

  template <std::unsigned_integral T> void number(T value) {
    for (size_t byte = 0; byte < sizeof(T); ++byte) {
      out_.push_back(static_cast<char>((value >> (8 * byte)) & 0xFF));
    }
  }
  void f32(float value) { number(std::bit_cast<uint32_t>(value)); }
  void f64(double value) { number(std::bit_cast<uint64_t>(value)); }
  void string(std::string_view text) {
    number(static_cast<uint32_t>(text.size()));
    out_.append(text);
  }

private:
  std::string &out_;
};

// Reads what ByteWriter wrote. Each read fails, reading nothing, when too few
// bytes are left.
class ByteReader {
public:
  ByteReader(std::string_view bytes, size_t &position) : bytes_(bytes), position_(position) {}

  template <std::unsigned_integral T> bool number(T &value) {
    if (bytes_.size() - position_ < sizeof(T)) {
      return false;
    }
    value = 0;
    for (size_t byte = 0; byte < sizeof(T); ++byte) {
      value |= static_cast<T>(static_cast<uint8_t>(bytes_[position_ + byte])) << (8 * byte);
    }
    position_ += sizeof(T);
    return true;
  }
  bool f32(float &value) {
    uint32_t bits = 0;
    if (!number(bits)) {
      return false;
    }
    value = std::bit_cast<float>(bits);
    return true;
  }
  bool f64(double &value) {
    uint64_t bits = 0;
    if (!number(bits)) {
      return false;
    }
    value = std::bit_cast<double>(bits);
    return true;
  }
  bool string(std::string &value) {
    uint32_t size = 0;
    if (!number(size) || bytes_.size() - position_ < size) {
      return false;
    }
    value.assign(bytes_.substr(position_, size));
    position_ += size;
    return true;
  }

private:
  std::string_view bytes_;
  size_t &position_;
};

} // namespace

Writer::Writer(std::string title, std::string build, std::string save)
    : header_{.title = std::move(title), .build = std::move(build), .save = std::move(save)} {}

void Writer::add(const Frame &frame) {
  ++header_.frame_count;
  header_.seconds += frame.delta_seconds;

  std::vector<std::string_view> added;
  std::string changes;
  ByteWriter change_out(changes);
  uint32_t change_count = 0;
  const auto change = [&](uint16_t number, const States &now) {
    for (uint8_t player = 0; player < input::kMaxPlayers; ++player) {
      const input::InputAction::PlayerState &state = now[player];
      if (state == states_[number][player]) {
        continue;
      }
      change_out.number(number);
      change_out.number(player);
      change_out.f32(state.axis_value);
      change_out.number(
          static_cast<uint8_t>(
              (state.pressed ? kPressed : 0) | (state.just_pressed ? kJustPressed : 0) |
              (state.just_released ? kJustReleased : 0)));
      ++change_count;
    }
    states_[number] = now;
  };

  std::vector<bool> present(states_.size(), false);
  for (const input::InputSnapshot::Action &action : frame.input.actions) {
    auto found = numbers_.find(action.name);
    if (found == numbers_.end()) {
      if (states_.size() == std::numeric_limits<uint16_t>::max()) {
        log::error("A demo can't hold more than {} actions, so '{}' isn't recorded", states_.size(), action.name);
        continue;
      }
      found = numbers_.emplace(action.name, static_cast<uint16_t>(states_.size())).first;
      added.push_back(action.name);
      states_.emplace_back();
      present.push_back(false);
    }
    present[found->second] = true;
    change(found->second, action.players);
  }
  // An action the game removed reads as released.
  for (size_t number = 0; number < present.size(); ++number) {
    if (!present[number]) {
      change(static_cast<uint16_t>(number), {});
    }
  }

  const bool moved = frame.input.mouse_delta != Vec2{};
  ByteWriter out(frames_);
  out.f32(frame.delta_seconds);
  out.number(
      static_cast<uint8_t>(
          (moved ? kMouse : 0) | (added.empty() ? 0 : kNewActions) | (change_count == 0 ? 0 : kChanges) |
          (frame.input.relative_mouse ? kRelativeMouse : 0) | (frame.check ? kCheck : 0)));
  if (moved) {
    out.f32(frame.input.mouse_delta.x);
    out.f32(frame.input.mouse_delta.y);
  }
  if (!added.empty()) {
    out.number(static_cast<uint32_t>(added.size()));
    for (const std::string_view name : added) {
      out.string(name);
    }
  }
  if (change_count > 0) {
    out.number(change_count);
    frames_.append(changes);
  }
  if (frame.check) {
    out.number(static_cast<uint32_t>(frame.check->size()));
    for (const StateHash &state : *frame.check) {
      out.string(state.name);
      out.number(state.hash);
    }
  }
}

bool Writer::write(const std::filesystem::path &path) const {
  std::string bytes(kMagic);
  ByteWriter out(bytes);
  out.number(kFormatVersion);
  out.string(header_.title);
  out.string(header_.build);
  out.number(header_.frame_count);
  out.f64(header_.seconds);
  out.string(header_.save);
  bytes.append(frames_);
  return AppData::replaceFile(path, bytes);
}

std::optional<Reader> Reader::open(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    log::error("{}: can't read it", path.string());
    return std::nullopt;
  }
  Reader reader;
  reader.path_ = path.string();
  reader.bytes_.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  if (!reader.bytes_.starts_with(kMagic)) {
    log::error("{}: isn't a demo", reader.path_);
    return std::nullopt;
  }
  reader.position_ = kMagic.size();
  ByteReader in(reader.bytes_, reader.position_);
  uint32_t version = 0;
  if (in.number(version) && version != kFormatVersion) {
    log::error("{}: is format version {}, and this build reads {}", reader.path_, version, kFormatVersion);
    return std::nullopt;
  }
  Header &header = reader.header_;
  if (!in.string(header.title) || !in.string(header.build) || !in.number(header.frame_count) ||
      !in.f64(header.seconds) || !in.string(header.save)) {
    log::error("{}: is cut short", reader.path_);
    return std::nullopt;
  }
  return reader;
}

std::optional<Frame> Reader::next() {
  if (frames_read_ >= header_.frame_count) {
    return std::nullopt;
  }
  ByteReader in(bytes_, position_);
  Frame frame;
  uint8_t parts = 0;
  if (!in.f32(frame.delta_seconds) || !in.number(parts) || (parts & ~kParts) != 0) {
    return damaged();
  }
  if ((parts & kMouse) != 0 && !(in.f32(frame.input.mouse_delta.x) && in.f32(frame.input.mouse_delta.y))) {
    return damaged();
  }
  if ((parts & kNewActions) != 0) {
    uint32_t count = 0;
    if (!in.number(count)) {
      return damaged();
    }
    for (uint32_t i = 0; i < count; ++i) {
      input::InputSnapshot::Action &action = actions_.emplace_back();
      if (!in.string(action.name)) {
        return damaged();
      }
    }
  }
  if ((parts & kChanges) != 0) {
    uint32_t count = 0;
    if (!in.number(count)) {
      return damaged();
    }
    for (uint32_t i = 0; i < count; ++i) {
      uint16_t number = 0;
      uint8_t player = 0;
      float axis_value = 0.0f;
      uint8_t flags = 0;
      if (!in.number(number) || !in.number(player) || !in.f32(axis_value) || !in.number(flags) ||
          number >= actions_.size() || player >= input::kMaxPlayers) {
        return damaged();
      }
      actions_[number].players[player] = {
          .axis_value = axis_value,
          .pressed = (flags & kPressed) != 0,
          .just_pressed = (flags & kJustPressed) != 0,
          .just_released = (flags & kJustReleased) != 0,
      };
    }
  }
  if ((parts & kCheck) != 0) {
    uint32_t count = 0;
    if (!in.number(count)) {
      return damaged();
    }
    std::vector<StateHash> &check = frame.check.emplace();
    for (uint32_t i = 0; i < count; ++i) {
      StateHash &state = check.emplace_back();
      if (!in.string(state.name) || !in.number(state.hash)) {
        return damaged();
      }
    }
  }
  ++frames_read_;
  frame.input.relative_mouse = (parts & kRelativeMouse) != 0;
  frame.input.actions = actions_;
  std::ranges::sort(frame.input.actions, {}, &input::InputSnapshot::Action::name);
  return frame;
}

std::optional<Frame> Reader::damaged() {
  log::error("{}: frame {} is damaged, so the demo ends there", path_, frames_read_ + 1);
  frames_read_ = header_.frame_count;
  return std::nullopt;
}

} // namespace strafe::demo
