#pragma once

#include "strafe/app.h"

class Week5 : public strafe::App {
public:
  bool onInit() override;
  void onMapLoaded() override;
  void onUpdate(float delta_seconds) override;
  void onRender() override;
};
