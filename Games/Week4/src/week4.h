#pragma once

#include "fly_camera.h"

#include "strafe/app.h"
#include "strafe/console/command.h"
#include "strafe/resources/handle.h"

#include <array>
#include <cstddef>
#include <cstdint>

// Week 4: fly through three maps to their goals, alone or in splitscreen.
class Week4 : public strafe::App {
public:
  bool onInit() override;
  void onUpdate(float delta_seconds) override;
  void onMapLoaded() override;
  void onRender() override;

  // Switches to the map at index, or the next one if index is out of bounds.
  [[command]] void switchMap(size_t index);

private:
  static constexpr uint8_t kPlayerCount = 2;

  // Loads at the start of the next frame, then onMapLoaded moves every player
  // to the map's starts. A map that fails leaves the current one.
  void loadMap(size_t index);
  void setMouseCaptured(bool captured);

  size_t map_index_ = 0;
  size_t requested_map_index_ = 0;

  std::array<strafe::MaterialHandle, kPlayerCount> player_materials_;
  strafe::MeshHandle player_mesh_;

  std::array<FlyCamera, kPlayerCount> cameras_;
  bool mouse_captured_ = false;
};
