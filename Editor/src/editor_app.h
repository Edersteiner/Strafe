#pragma once

#include "strafe/app.h"

namespace strafe::editor {

class EditorApp : public App {
public:
  bool onInit() override;
  void onRender() override;
};

} // namespace strafe::editor
