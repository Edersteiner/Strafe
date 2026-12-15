<p align="center">
  <img src="Meta/strafe.png" alt="Strafe" width="600">
</p>

A C++ Game Engine, built on Vulkan 1.4.

Made for my game engine specialization course. So far it has:

- A renderer with Slang shaders, bindless textures, materials typed by shader
  reflection, material instances, primitives and splitscreen views
- An entity component system: components and systems are plain structs and
  functions marked `[[component]]` and `[[system]]`, registered by codegen
- A resource manager that loads models, textures and materials by path and
  hands out handles. Models are glTF files, whose meshes keep their own
  materials and place in the model
- Maps and entity definitions as JSON files: a map is brushes plus placed
  entities, each of which can only change values on its definition
- Reflection through `[[reflect]]` attributes and a codegen step, with a runtime
  type registry and JSON serialization built on it
- Hot reload: shaders, textures, materials, models, maps and entity definitions
  reload when their files change, and a file that fails to load keeps what was
  loaded before
- Save states: `save` and `load` write and restore the whole world
- Demos: `record` saves the input and frame times of a play session, which
  `playdemo` and `timedemo` replay, checking that the world matches the
  recording as it goes
- A developer console with commands from `[[command]]` functions
- Named input actions over keyboard, mouse and gamepads.
- Dear ImGui for Editor and Debug UI (No real game UI system yet)
- An editor that builds and runs games, with a file browser and editors for
  entity definitions, maps and materials:
  - The map editor places entity definitions, selects, moves, turns, scales,
    duplicates and deletes them, changes their exposed fields, and saves with
    undo and redo
  - The material editor edits a material's parameters, with the values it
    inherits from its parent, and previews it on a sphere, cube, plane or any
    model

## Requirements

- [xmake](https://xmake.io)
- A C++20 compiler (Clang, GCC or MSVC)
- A GPU and driver with Vulkan 1.4 support
- Python 3.10 or newer on the PATH, for the codegen tool
- Optional: the Vulkan validation layers, for validation in debug builds

Everything else (SDL3, volk, VMA, Slang, glm, stb, yyjson, ImGui, Im3d,
cgltf) is fetched and built by xmake the first time you build, so that
takes a while. The first build also sets up a Python environment in
`build/.codegen/` with the codegen's pinned packages, so it needs internet
access.

Tested on Linux and Windows.

## Layout

- `Engine/` is the engine, built as a static library, with tests in `Engine/tests/`.
- `Editor/` is the editor, an app built on the engine. It never links a game,
  and reads what a game has from the `.gamedata` file each of its builds writes.
- `Games/<Name>/` holds one app each, linked against the engine. Create a new one
  with `xmake new-app <Name>`.
- `Tools/codegen/` is the Python tool that generates reflection code at build
  time.
- `Tools/imhex/demo.hexpat` is an [ImHex](https://imhex.werwolv.net) pattern
  that shows how a `.demo` file is laid out.
- `Meta/` holds the logo.

## Building

```sh
xmake f -m debug    # or -m release
xmake
xmake run Week5     # or any other app in Games/
xmake run Editor    # then open a game's folder, like Games/Week5
xmake run BrushTests  # checks the brush geometry
```

Debug builds turn on the validation layers if they're installed. Release builds
skip them.

Shaders are compiled at startup. The engine's shaders come from `Engine/shaders/`
and an app's own from its `shaders/` folder, both copied next to the app's
binary on every build along with its `assets/`.

Engine files like fonts, the icons, the logo and the built-in materials are
copied to each app's output folder. Games and maps name the engine's files with
`engine:`, like `engine:materials/prototype/dark/grid.material`.

Debug builds read the engine's and the app's files from their source folders
instead, named in `.strafe-sources.json` next to the binary, so edits to them
hot reload. Release builds use the copies.

## For Teachers!

Each week's assessment is pushed with a tag, `week-1` to `week-7`, so the
releases page lets you download the version of the repo where that assessment is
completed.

Going forward, I may not keep some parts that were developed for assessments,
so the current code will not always reflect the work I've done for each week's
assessment. Week 3's scene and Week 4's splitscreen game, for example, are only
in their tags now.

## Development

- `compile_commands.json` is regenerated on every build, so clangd works out of
  the box.
- Due to codegen, a build is required before the LSP works correctly.
- Every build of an app also writes `Games/<Name>/.strafe/<Name>.gamedata` by
  running it with `--dump-reflection <path>`. It lists the game's types,
  components, built-in entities and systems for the editor, and git ignores it.
- Formatting and linting follow `.clang-format`, `.clang-tidy` and `.clangd`.
- `xmake zed` writes Zed tasks (build and run) and debugger configs for every
  app. `xmake new-app` runs it for you, so new apps show up in Zed on their own.
  Run it once after cloning, since the files hold this machine's build paths.
- The codegen's Python follows `Tools/codegen/ruff.toml`. `pyrightconfig.json`
  points basedpyright at the codegen's environment, so build once before
  opening the Python files.
