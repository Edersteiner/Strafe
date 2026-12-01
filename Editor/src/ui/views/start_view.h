#pragma once

#include "ui/view.h"

#include <string>
#include <string_view>

namespace strafe::editor {

class EditorApp;

// What the editor shows until a game is open: a card in the middle of the tab
// with the editor's name and a way to open a game. Opening one closes it for
// good, since a session edits one game.
class StartView : public View {
public:
  static constexpr std::string_view kKey = "start";

  explicit StartView(EditorApp &app) : app_(app) {}

  const std::string &key() const override { return key_; }
  std::string title() const override { return "Start"; }

  void drawContents() override;

private:
  // Under the button, one row each, which opens it.
  void drawRecentProjects();

  EditorApp &app_;
  std::string key_{kKey};
  // The card's height from the last frame, which it's centered by, since it
  // sizes itself to its contents.
  float card_height_ = 0.0f;
};

} // namespace strafe::editor
