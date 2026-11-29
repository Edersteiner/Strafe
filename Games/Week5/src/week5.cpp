#include "week5.h"

#include "collectible.h"
#include "maps.h"
#include "player.h"

#include "strafe/core/math.h"
#include "strafe/ecs/registry.h"
#include "strafe/engine.h"
#include "strafe/input.h"
#include "strafe/world.h"

#include <imgui.h>

#include <cstddef>

using namespace strafe;

namespace {

void bindActions() {
  using input::AxisDirection;
  using input::GamepadAxis;
  using input::GamepadButton;
  using input::Key;

  Input::bind("MoveForward", {Key::W, GamepadAxis::LeftY}, AxisDirection::Negative);
  Input::bind("MoveBack", {Key::S, GamepadAxis::LeftY});
  Input::bind("MoveLeft", {Key::A, GamepadAxis::LeftX}, AxisDirection::Negative);
  Input::bind("MoveRight", {Key::D, GamepadAxis::LeftX});
  Input::bind("MoveUp", {Key::Space, GamepadButton::RightShoulder});
  Input::bind("MoveDown", {Key::LeftCtrl, GamepadButton::LeftShoulder});
  Input::bind("Boost", {Key::LeftShift, GamepadButton::LeftStick});
  // The mouse looks through mouseDelta, so only the stick is bound.
  Input::bind("LookLeft", {GamepadAxis::RightX}, AxisDirection::Negative);
  Input::bind("LookRight", {GamepadAxis::RightX});
  Input::bind("LookUp", {GamepadAxis::RightY}, AxisDirection::Negative);
  Input::bind("LookDown", {GamepadAxis::RightY});

  Input::bind("Quit", {Key::Escape});
  Input::bind("CaptureMouse", {input::MouseButton::Left});
  Input::bind("NextMap", {Key::Right, GamepadButton::DpadRight});
  Input::bind("PreviousMap", {Key::Left, GamepadButton::DpadLeft});
  Input::bind("ReloadMap", {Key::R});
}

} // namespace

bool Week5::onInit() {
  bindActions();
  loadMap(0);
  Input::setRelativeMouseMode(true);
  return true;
}

void Week5::onMapLoaded() {
  for (auto [entity, transform, player] : World::entities().query<const Transform, Player>()) {
    aimFromTransform(player, transform);
  }
}

void Week5::onUpdate(float /*delta_seconds*/) {
  if (Input::isActionJustPressed("Quit")) {
    if (Input::isRelativeMouseMode()) {
      Input::setRelativeMouseMode(false);
    } else {
      Engine::quit();
    }
  } else if (!Input::isRelativeMouseMode() && Input::isActionJustPressed("CaptureMouse")) {
    Input::setRelativeMouseMode(true);
  }

  if (Input::isActionJustPressed("NextMap")) {
    loadNextMap();
  } else if (Input::isActionJustPressed("PreviousMap")) {
    loadPreviousMap();
  } else if (Input::isActionJustPressed("ReloadMap")) {
    reloadMap();
  }
}

void Week5::onRender() {
  ecs::Registry &registry = World::entities();
  const size_t left = registry.count<Collectible>();
  uint32_t collected = 0;
  for (auto [entity, player] : registry.query<const Player>()) {
    collected += player.collected;
  }

  ImGui::SetNextWindowPos(ImVec2(16.0f, 16.0f));
  ImGui::Begin(
      "##status", nullptr,
      ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
          ImGuiWindowFlags_NoSavedSettings);
  ImGui::TextUnformatted(World::mapName().data(), World::mapName().data() + World::mapName().size());
  if (left > 0) {
    ImGui::Text("Keys: %u of %zu", collected, collected + left);
  } else {
    ImGui::TextUnformatted("The rune is open");
  }
  ImGui::End();
}
