#include "demo/demos.h"

#include "input/input_manager.h"
#include "strafe/app.h"
#include "strafe/app_data.h"
#include "strafe/core/json.h"
#include "strafe/core/log.h"
#include "strafe/core/types/quat.h"
#include "strafe/core/types/vec3.h"
#include "strafe/ecs/registry.h"
#include "strafe/world/save_file.h"
#include "strafe/world/world.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace strafe::demo {

namespace {

constexpr std::string_view kBuild = kDebugBuild ? "debug" : "release";
constexpr std::string_view kExtension = ".demo";
constexpr float kMargin = 10.0f;
constexpr double kCheckSeconds = 1.0;
// The longest a frame spends catching up with the clock. Past it, playback
// falls behind instead, so a machine that can't keep up still draws.
constexpr std::chrono::milliseconds kCatchUpBudget(50);
constexpr std::string_view kEntityIds = "entity ids";

bool validName(std::string_view name) {
  if (!AppData::isValidName(name)) {
    log::error("'{}' can't name a demo, which takes letters, digits, - and _", name);
    return false;
  }
  return true;
}

std::filesystem::path pathOf(const std::string &name) { return AppData::folder() / (name + std::string(kExtension)); }

// FNV-1a. Only compared with hashes from the same code, so any stable hash does.
uint64_t hashText(std::string_view text) {
  uint64_t hash = 0xcbf29ce484222325ULL;
  for (const char c : text) {
    hash ^= static_cast<unsigned char>(c);
    hash *= 0x100000001b3ULL;
  }
  return hash;
}

// Hashes the world as a save writes it, so whatever a save restores is
// covered, one part at a time. Empty after logging when it can't be saved.
std::optional<std::vector<StateHash>> hashWorld(world::World &world) {
  const std::optional<world::SaveFile> save = world.makeSave();
  if (!save) {
    return std::nullopt;
  }
  std::vector<StateHash> hashes;
  hashes.reserve(save->pools.size() + 1);
  const std::optional<std::string> generations = json::detail::toString(save->generations, kEntityIds);
  const std::optional<std::string> free_slots = json::detail::toString(save->free_slots, kEntityIds);
  if (!generations || !free_slots) {
    return std::nullopt;
  }
  hashes.push_back({.name = std::string(kEntityIds), .hash = hashText(*generations + *free_slots)});
  for (const world::SavedPool &pool : save->pools) {
    const std::optional<std::string> text = json::detail::toString(pool.components, pool.component);
    if (!text) {
      return std::nullopt;
    }
    hashes.push_back({.name = pool.component, .hash = hashText(*text)});
  }
  return hashes;
}

// The names whose hashes differ or that only one side has, as "A differs"
// or "A, B differ".
std::string differences(const std::vector<StateHash> &recorded, const std::vector<StateHash> &played) {
  std::vector<std::string_view> names;
  for (const StateHash &state : recorded) {
    const auto found = std::ranges::find(played, state.name, &StateHash::name);
    if (found == played.end() || found->hash != state.hash) {
      names.push_back(state.name);
    }
  }
  for (const StateHash &state : played) {
    if (std::ranges::find(recorded, state.name, &StateHash::name) == recorded.end()) {
      names.push_back(state.name);
    }
  }
  std::string text;
  for (const std::string_view name : names) {
    text += text.empty() ? "" : ", ";
    text += name;
  }
  return text + (names.size() == 1 ? " differs" : " differ");
}

} // namespace

void Demos::initialize(std::string title, input::InputManager &input, world::World &world) {
  title_ = std::move(title);
  input_ = &input;
  world_ = &world;
}

void Demos::shutdown() { stop(); }

void Demos::record(std::string name) {
  if (validName(name)) {
    request_ = Request{.name = std::move(name), .record = true};
  }
}

void Demos::play(std::string name, bool timed) {
  if (validName(name)) {
    request_ = Request{.name = std::move(name), .timed = timed};
  }
}

void Demos::stop() {
  request_.reset();
  if (recording_) {
    const Header &header = recording_->writer.header();
    if (recording_->writer.write(recording_->path)) {
      log::info(
          "Recorded demo {}: {} frames, {:.1f} s, to {}", recording_->name, header.frame_count, header.seconds,
          recording_->path.string());
    } else {
      log::error("Demo {} wasn't written", recording_->name);
    }
    recording_.reset();
    world_->holdReloads(false);
  }
  finishPlaying(false);
}

void Demos::beginFrame() {
  frame_start_ = Clock::now();
  updates_ = 0;
}

double Demos::playClock() const {
  return playing_ ? std::chrono::duration<double>(frame_start_ - playing_->start).count() : 0.0;
}

std::optional<float> Demos::update(float delta_seconds) {
  if (updates_ > 0 && !playing_) {
    return std::nullopt;
  }
  if (request_) {
    Request request = std::move(*request_);
    request_.reset();
    stop();
    if (request.record) {
      startRecording(request.name);
    } else {
      startPlaying(request.name, request.timed);
    }
  }
  if (recording_) {
    Frame frame{.delta_seconds = delta_seconds, .input = input_->snapshot()};
    const double seconds = recording_->writer.header().seconds;
    if (seconds >= recording_->next_check) {
      frame.check = hashWorld(*world_);
      recording_->next_check = seconds + kCheckSeconds;
    }
    recording_->writer.add(frame);
    ++updates_;
    return delta_seconds;
  }
  if (!playing_) {
    ++updates_;
    return delta_seconds;
  }

  Playing &playing = *playing_;
  if (!playing.next) {
    finishPlaying(true);
    // The game goes on from the next frame, with the devices' input.
    return std::nullopt;
  }
  const double clock = playClock();
  if (playing.timed) {
    if (updates_ > 0) {
      return std::nullopt;
    }
  } else {
    if (playing.seconds + playing.next->delta_seconds > clock) {
      return std::nullopt;
    }
    if (updates_ > 0 && Clock::now() - frame_start_ > kCatchUpBudget) {
      // The clock starts again from here, so playback runs slower rather
      // than spending every frame catching up.
      playing.start =
          frame_start_ - std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(playing.seconds));
      if (!playing.fell_behind) {
        playing.fell_behind = true;
        log::warn("Demo {} plays slower than it was recorded, since updates can't keep up", playing.name);
      }
      return std::nullopt;
    }
  }
  const Frame frame = std::move(*playing.next);
  playing.next = playing.reader.next();
  if (frame.check) {
    check(playing, *frame.check);
  }
  // Only the last update before drawing is blended from.
  const double seconds = playing.seconds + frame.delta_seconds;
  const bool last = !playing.next || seconds + playing.next->delta_seconds > clock;
  playing.previous.clear();
  if (!playing.timed && last) {
    for (auto [entity, transform] : world_->entities().query<const Transform>()) {
      playing.previous.push_back({.entity = entity, .transform = transform});
    }
  }
  input_->apply(frame.input);
  playing.seconds = seconds;
  ++playing.frames;
  ++updates_;
  return frame.delta_seconds;
}

void Demos::startRecording(const std::string &name) {
  if (AppData::folder().empty()) {
    log::error("Can't record demo {}, since the app has no data folder", name);
    return;
  }
  const std::optional<world::SaveFile> save = world_->makeSave();
  std::optional<std::string> text = save ? json::detail::toString(*save, name) : std::nullopt;
  if (!text) {
    log::error("Can't record demo {}, since the world can't be saved", name);
    return;
  }
  recording_.emplace(
      Recording{.name = name, .path = pathOf(name), .writer = Writer(title_, std::string(kBuild), std::move(*text))});
  world_->holdReloads(true);
  log::info("Recording demo {}", name);
}

void Demos::startPlaying(const std::string &name, bool timed) {
  if (AppData::folder().empty()) {
    log::error("Can't play demo {}, since the app has no data folder", name);
    return;
  }
  const std::filesystem::path path = pathOf(name);
  std::error_code error;
  if (!std::filesystem::exists(path, error)) {
    log::error("There is no demo {}", path.string());
    return;
  }
  std::optional<Reader> reader = Reader::open(path);
  if (!reader) {
    return;
  }
  const Header &header = reader->header();
  if (header.title != title_) {
    log::error("{}: was recorded by {}, so {} can't play it", path.string(), header.title, title_);
    return;
  }
  if (header.build != kBuild) {
    log::warn(
        "{}: was recorded by a {} build, so this {} build may play it differently", path.string(), header.build,
        kBuild);
  }
  std::optional<world::SaveFile> save = world::parseSave(header.save, path.string());
  if (!save || !world_->restore(std::move(*save), path.string())) {
    log::error("{}: can't be played, since its world can't be loaded", path.string());
    return;
  }
  log::info("Playing demo {}: {} frames, {:.1f} s", name, header.frame_count, header.seconds);
  std::optional<Frame> first = reader->next();
  playing_.emplace(
      Playing{
          .name = name,
          .reader = std::move(*reader),
          .next = std::move(first),
          .timed = timed,
          .start = Clock::now(),
      });
  world_->holdReloads(true);
}

void Demos::check(Playing &playing, const std::vector<StateHash> &recorded) {
  const std::optional<std::vector<StateHash>> played = hashWorld(*world_);
  if (!played) {
    return;
  }
  ++playing.checks;
  if (playing.desync_frame || *played == recorded) {
    return;
  }
  // The frame about to play, counted from 1.
  playing.desync_frame = playing.frames + 1;
  playing.desync_seconds = playing.seconds;
  log::warn(
      "Demo {} is out of sync at frame {} ({:.2f} s): {} from the recording", playing.name, *playing.desync_frame,
      playing.desync_seconds, differences(recorded, *played));
}

void Demos::finishPlaying(bool ended) {
  if (!playing_) {
    return;
  }
  const Playing &playing = *playing_;
  const double seconds = std::chrono::duration<double>(Clock::now() - playing.start).count();
  if (playing.timed && ended) {
    log::info(
        "Timed demo {}: {} frames in {:.2f} s, {:.1f} frames per second", playing.name, playing.frames, seconds,
        seconds > 0.0 ? playing.frames / seconds : 0.0);
  } else {
    log::info("Demo {} {} after {} frames", playing.name, ended ? "ended" : "stopped", playing.frames);
  }
  if (playing.desync_frame) {
    log::warn(
        "Demo {} was out of sync from frame {} ({:.2f} s) on", playing.name, *playing.desync_frame,
        playing.desync_seconds);
  } else if (playing.checks > 0) {
    log::info("Demo {} matched the recording at all {} checks", playing.name, playing.checks);
  }
  playing_.reset();
  world_->holdReloads(false);
}

void Demos::beginRender() {
  if (!playing_ || playing_->timed || !playing_->next) {
    return;
  }
  const Playing &playing = *playing_;
  // The clock's way from the last played frame to the next. The world shows
  // the last frame only once the next is due, so drawing lags a frame behind.
  const double clock = std::chrono::duration<double>(Clock::now() - playing.start).count();
  const double next_seconds = playing.next->delta_seconds;
  const float t =
      next_seconds > 0.0 ? static_cast<float>(std::clamp((clock - playing.seconds) / next_seconds, 0.0, 1.0)) : 1.0f;
  if (t >= 1.0f) {
    return;
  }
  ecs::Registry &registry = world_->entities();
  for (const Pose &pose : playing.previous) {
    Transform *transform = registry.alive(pose.entity) ? registry.tryGet<Transform>(pose.entity) : nullptr;
    if (transform == nullptr) {
      continue;
    }
    blended_.push_back({.entity = pose.entity, .transform = *transform});
    transform->position = lerp(pose.transform.position, transform->position, t);
    transform->rotation = slerp(pose.transform.rotation, transform->rotation, t);
    transform->scale = lerp(pose.transform.scale, transform->scale, t);
  }
}

void Demos::endRender() {
  ecs::Registry &registry = world_->entities();
  for (const Pose &pose : blended_) {
    if (Transform *transform = registry.alive(pose.entity) ? registry.tryGet<Transform>(pose.entity) : nullptr) {
      *transform = pose.transform;
    }
  }
  blended_.clear();
}

void Demos::drawOverlay() const {
  if (!recording_ && !playing_) {
    return;
  }
  const ImGuiViewport &viewport = *ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(
      ImVec2(viewport.WorkPos.x + kMargin, viewport.WorkPos.y + viewport.WorkSize.y - kMargin), ImGuiCond_Always,
      ImVec2(0.0f, 1.0f));
  // An overlay on the game, so never a window of its own with multi_window.
  ImGui::SetNextWindowViewport(viewport.ID);
  ImGui::SetNextWindowBgAlpha(0.6f);
  constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
      ImGuiWindowFlags_NoInputs;
  if (ImGui::Begin("##demo_overlay", nullptr, kFlags)) {
    const std::string text = recording_
        ? std::format("Recording {}  {:.1f} s", recording_->name, recording_->writer.header().seconds)
        : std::format(
              "{} {}  {:.1f} / {:.1f} s", playing_->timed ? "Timing" : "Playing", playing_->name, playing_->seconds,
              playing_->reader.header().seconds);
    ImGui::TextUnformatted(text.c_str());
    if (playing_ && playing_->desync_frame) {
      const std::string desync = std::format("Out of sync since {:.1f} s", playing_->desync_seconds);
      ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s", desync.c_str());
    }
  }
  ImGui::End();
}

} // namespace strafe::demo
