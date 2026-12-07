#include "editor_app.h"

int main(int argc, char **argv) {
  strafe::editor::EditorApp app;
  return strafe::run(
      argc, argv, app,
      {.title = "Strafe Editor",
       .width = 1600,
       .height = 900,
       .multi_window = true,
       .draw_gizmos = true,
       .app_id = "strafe-editor",
       // Shows the open game's files as they're edited, in every build.
       .hot_reload = true,
       // The content root is the open game's folder, which holds its sources.
       .source_folders = false});
}
