#pragma once

#include "strafe/app.h"
#include "strafe/resources/handle.h"

class Week3 : public strafe::App {
public:
  bool onInit() override;
  void onUpdate(float delta_seconds) override;
  void onRender() override;

private:
  strafe::MaterialHandle redead_material_;
  strafe::MaterialHandle grave_material_;
  strafe::MaterialHandle link_material_;
  strafe::MaterialHandle poe_material_;
  strafe::MaterialHandle poe_collector_material_;
  strafe::MaterialHandle suzanne_material_;

  bool perspective_ = true;
  // Drives the spin.
  float time_ = 0.0f;
};
