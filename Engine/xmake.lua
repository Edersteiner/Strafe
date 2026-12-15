---@diagnostic disable: param-type-not-match, redundant-parameter, need-check-nil, undefined-field

-- The engine, linked statically into every app.
target("Strafe")
    set_kind("static")
    set_languages("c++20", { public = true })
    add_rules("strafe.codegen")
    add_files("src/**.cpp")
    add_includedirs("include", { public = true })
    -- Private headers such as core/glm_interop.h, for engine sources only.
    add_includedirs("src")

    -- Public because engine headers include them, so apps need them too.
    add_packages("vulkan-headers", "volk", "vulkan-memory-allocator", "libsdl3", "imgui", { public = true })
    -- Only used inside the engine's own source files.
    add_packages("cgltf", "glm", "im3d", "slang", "stb", "yyjson")

    -- Public, so apps see the same Vulkan declarations as the engine.
    -- volk loads the Vulkan loader at runtime, so nothing links against it.
    add_defines("VK_NO_PROTOTYPES", { public = true })
    -- Vulkan clip space uses a [0, 1] depth range.
    add_defines("GLM_FORCE_DEPTH_ZERO_TO_ONE")
    -- glm puts Euler angle conversions under gtx, its extensions.
    add_defines("GLM_ENABLE_EXPERIMENTAL")

    if is_mode("debug") then
      add_defines("STRAFE_DEBUG", { public = true })
    end

-- Checks the brush geometry: xmake run BrushTests
target("BrushTests")
    set_kind("binary")
    add_deps("Strafe")
    add_files("tests/brush_tests.cpp")

-- Turns a target into a Strafe app:
--
--   target("Week5")
--       add_rules("strafe.app")
--       add_files("src/**.cpp")
--
-- The target must be named after its folder, so tools such as the editor can
-- tell an app's name, and so its .gamedata, from the folder alone.
--
-- It builds a binary linked against the engine into its own folder,
-- build/<plat>/<arch>/<mode>/<name>/, and stages the runtime files next to it:
--   engine/shaders/  the engine's Slang library and materials
--   engine/fonts/    the UI font and its license
--   engine/images/   images for the UI, like the logo
--   engine/materials/ and engine/textures/
--                    built-in materials games can use, like the prototype set
--   shaders/         the app's own shaders, searched first
--   assets/          the app's assets
-- The app's shaders/ and assets/ sit next to its xmake.lua and are optional.
-- Debug builds also get .strafe-sources.json, naming the folders these come
-- from, which AppConfig::source_folders reads instead when they exist.
--
-- It also runs the binary with --dump-reflection to write
-- .strafe/<name>.gamedata next to the xmake.lua, which is how the editor
-- learns the game's types, components and systems without linking it.
-- set_values("strafe.gamedata", false) turns that off for an app that isn't
-- a game.
rule("strafe.app")
    add_deps("strafe.codegen")
    on_load( function (target)
      local folder = path.filename(target:scriptdir())
      if folder ~= target:name() then
        raise("The app %s is in a folder named %s. Name the target after its folder.", target:name(), folder)
      end
      target:set("kind", "binary")
      target:add("deps", "Strafe")
      target:set("targetdir", path.join(target:targetdir(), target:name()))
    end)

    after_build( function (target)
      local outdir = target:targetdir()
      local staged = {
        { path.join(os.projectdir(), "Engine", "shaders"), path.join(outdir, "engine", "shaders") },
        { path.join(os.projectdir(), "Engine", "fonts"), path.join(outdir, "engine", "fonts") },
        { path.join(os.projectdir(), "Engine", "images"), path.join(outdir, "engine", "images") },
        { path.join(os.projectdir(), "Engine", "materials"), path.join(outdir, "engine", "materials") },
        { path.join(os.projectdir(), "Engine", "textures"), path.join(outdir, "engine", "textures") },
        { path.join(target:scriptdir(), "shaders"), path.join(outdir, "shaders") },
        { path.join(target:scriptdir(), "assets"), path.join(outdir, "assets") },
      }
      for _, entry in ipairs(staged) do
        local src, dst = entry[1], entry[2]
        -- Cleared first, so files deleted from the source don't linger.
        os.tryrm(dst)
        if os.isdir(src) then
          os.mkdir(path.directory(dst))
          os.cp(src, dst)
        end
      end
      cprint("${green}[+]${clear} Staged runtime files for %s", target:name())

      -- Where the staged files come from, for debug builds to read instead.
      if is_mode("debug") then
        import("core.base.json")
        json.savefile(path.join(outdir, ".strafe-sources.json"), {
          content = target:scriptdir(),
          engine = path.join(os.projectdir(), "Engine"),
        })
      end

      -- false or "false", since editors flag a plain false as the wrong type.
      local game_data_value = target:values("strafe.gamedata")
      if game_data_value ~= false and game_data_value ~= "false" then
        local game_data = path.join(target:scriptdir(), ".strafe", target:name() .. ".gamedata")
        os.vrunv(target:targetfile(), { "--dump-reflection", game_data })
        cprint("${green}[+]${clear} Wrote %s", path.relative(game_data, os.projectdir()))
      end
    end)

includes("zed.lua")

-- xmake new-app <Name>
--
-- Copies the app template and replaces AppTemplateName and app_template_name
-- with the given name in the command.
task("new-app")
    set_category("plugin")
    on_run( function ()
      import("core.base.option")

      local name = option.get("name")
      if not name or not name:match("^[%a_][%w_]*$") then
        raise("The name must be a C++ identifier, e.g. xmake new-app Week5")
      end
      if name == "Strafe" then
        raise("Strafe is the engine's target name")
      end

      local template = path.join(os.projectdir(), "Engine", "template")
      local destination = path.join(os.projectdir(), "Games", name)
      if os.exists(destination) then
        raise("%s already exists", destination)
      end

      local file_name = name:lower()
      for _, source in ipairs(os.files(path.join(template, "**"))) do
        local relative = path.relative(source, template):gsub("app_template_file", file_name)
        local text = io.readfile(source)
        text = text:gsub("AppTemplateName", name):gsub("app_template_file", file_name)
        local target_file = path.join(destination, relative)
        os.mkdir(path.directory(target_file))
        io.writefile(target_file, text)
      end

      cprint("${green}[+]${clear} Created Games/%s", name)
      os.execv(os.programfile(), { "zed" })
      cprint("    Build and run it with: ${bright}xmake build %s && xmake run %s", name, name)
    end)
    set_menu {
      usage = "xmake new-app <Name>",
      description = "Create a new Strafe app in Games/<Name> from Engine/template.",
      options = {
        { nil, "name", "v", nil, "The app's name, a C++ identifier such as Week5." },
      },
    }
