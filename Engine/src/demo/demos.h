#pragma once

#include "demo/demo_file.h"
#include "strafe/core/types/transform.h"
#include "strafe/ecs/entity.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace strafe::input {
class InputManager;
} // namespace strafe::input

namespace strafe::world {
class World;
} // namespace strafe::world

namespace strafe::demo {

// Records demos and plays them back, as .demo files in AppData's folder.
class Demos {
public:
  void initialize(std::string title, input::InputManager &input, world::World &world);
  // Stops, writing what was recorded.
  void shutdown();

  // From the next update on: the world then, and each frame's input and delta
  // seconds after it, until stop. Ends a demo that's playing.
  void record(std::string name);
  // From the next update on: replaces the world with the demo's, and the
  // game reads the demo's input and delta seconds instead of its own until
  // the demo ends or stop.
  void play(std::string name, bool timed);
  // Ends a recording, writing it, or a demo playing, leaving the game in the
  // demo's world to play on from.
  void stop();

  bool recording() const { return recording_.has_value(); }
  bool playing() const { return playing_.has_value(); }

  // Starts a frame's updates. Reads the clock that playback keeps pace with.
  void beginFrame();
  // The delta seconds the next update runs with, or empty when there's no
  // more this frame.
  std::optional<float> update(float delta_seconds);
  // Between these, around the render stage, a demo playing in time with the
  // clock shows each Transform blended between its last two played frames,
  // so a demo recorded at a low frame rate still moves smoothly. endRender
  // puts back the values the next update goes on from.
  void beginRender();
  void endRender();
  // A note in a corner while recording or playing.
  void drawOverlay() const;

private:
  using Clock = std::chrono::steady_clock;

  struct Pose {
    ecs::Entity entity;
    Transform transform;
  };

  struct Request {
    std::string name;
    bool record = false;
    bool timed = false;
  };

  struct Recording {
    std::string name;
    std::filesystem::path path;
    Writer writer;
    // The recorded seconds at which the world is hashed next.
    double next_check = 0.0;
  };

  struct Playing {
    std::string name;
    Reader reader;
    // Read one ahead, so its delta seconds say whether its time has come.
    std::optional<Frame> next;
    bool timed = false;
    Clock::time_point start;
    // The played frames' delta seconds added up.
    double seconds = 0.0;
    uint32_t frames = 0;
    uint32_t checks = 0;
    // The first frame whose world differs from the recording's, and its time.
    std::optional<uint32_t> desync_frame;
    double desync_seconds = 0.0;
    // Each Transform before the last played frame's update. Empty when the
    // frame was played to catch up, and isn't the last before drawing.
    std::vector<Pose> previous;
    // Whether it fell behind the clock and was told so.
    bool fell_behind = false;
  };

  void startRecording(const std::string &name);
  void startPlaying(const std::string &name, bool timed);
  void finishPlaying(bool ended);
  // Compares the world to the recording's hashes before the frame to play.
  void check(Playing &playing, const std::vector<StateHash> &recorded);
  // Seconds since playing started, at the start of this frame.
  double playClock() const;

  std::string title_;
  input::InputManager *input_ = nullptr;
  world::World *world_ = nullptr;
  std::optional<Request> request_;
  std::optional<Recording> recording_;
  std::optional<Playing> playing_;
  Clock::time_point frame_start_;
  // How many updates this frame has run.
  uint32_t updates_ = 0;
  // The Transforms that beginRender blended, as they were. Outside Playing,
  // since a console command during the render can stop the demo.
  std::vector<Pose> blended_;
};

} // namespace strafe::demo
