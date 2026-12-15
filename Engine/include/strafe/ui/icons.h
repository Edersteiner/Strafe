#pragma once

// Icons from Phosphor's filled set (engine/fonts/Phosphor-Fill.ttf), merged into
// the UI font, so they work in any ImGui text: ImGui::Text("%s Maps", icon::kMap).
// More are at https://phosphoricons.com. A name's code point is in the "fill"
// style.css of the @phosphor-icons/web package, written here as UTF-8.
namespace strafe::ui::icon {

// A folder with folders inside, closed. Phosphor "folder", U+E24A.
inline constexpr const char *kFolder = "\xEE\x89\x8A";
// A folder, open. Phosphor "folder-open", U+E256.
inline constexpr const char *kFolderOpen = "\xEE\x89\x96";
// A folder with no folders inside. Phosphor "folder-simple", U+E25A.
inline constexpr const char *kFolderSimple = "\xEE\x89\x9A";
// Any file. Phosphor "file", U+E230.
inline constexpr const char *kFile = "\xEE\x88\xB0";
// A text file. Phosphor "file-text", U+E23A.
inline constexpr const char *kFileText = "\xEE\x88\xBA";
// A texture. Phosphor "image", U+E2CA.
inline constexpr const char *kImage = "\xEE\x8B\x8A";
// An entity or an entity definition, put together from components. Phosphor
// "puzzle-piece", U+E596.
inline constexpr const char *kEntity = "\xEE\x96\x96";
// Placing something at a spot. Phosphor "map-pin", U+E316.
inline constexpr const char *kPlace = "\xEE\x8C\x96";
// A mesh. Phosphor "cube-transparent", U+EC7C.
inline constexpr const char *kMesh = "\xEE\xB1\xBC";
// A map. Phosphor "map-trifold", U+E31A.
inline constexpr const char *kMap = "\xEE\x8C\x9A";
// A material. Phosphor "palette", U+E6C8.
inline constexpr const char *kPalette = "\xEE\x9B\x88";
// Source code or a shader. Phosphor "code", U+E1BC.
inline constexpr const char *kCode = "\xEE\x86\xBC";
// Reload or rescan. Phosphor "arrows-clockwise", U+E094.
inline constexpr const char *kRefresh = "\xEE\x82\x94";
// Search or filter. Phosphor "magnifying-glass", U+E30C.
inline constexpr const char *kSearch = "\xEE\x8C\x8C";
// Add. Phosphor "plus", U+E3D4.
inline constexpr const char *kPlus = "\xEE\x8F\x94";
// Close or remove. Phosphor "x", U+E4F6.
inline constexpr const char *kClose = "\xEE\x93\xB6";
// Done or valid. Phosphor "check", U+E182.
inline constexpr const char *kCheck = "\xEE\x86\x82";
// A warning. Phosphor "warning", U+E4E0.
inline constexpr const char *kWarning = "\xEE\x93\xA0";
// Information. Phosphor "info", U+E2CE.
inline constexpr const char *kInfo = "\xEE\x8B\x8E";
// Between the parts of a path, and a closed section. Phosphor "caret-right", U+E13A.
inline constexpr const char *kCaretRight = "\xEE\x84\xBA";
// Build and run. Phosphor "play", U+E3D0.
inline constexpr const char *kPlay = "\xEE\x8F\x90";
// Stop what's running. Phosphor "stop", U+E46C.
inline constexpr const char *kStop = "\xEE\x91\xAC";
// Build. Phosphor "hammer", U+E80E.
inline constexpr const char *kHammer = "\xEE\xA0\x8E";
// Something in progress, like a build. Phosphor "circle-notch", U+EB44.
inline constexpr const char *kBusy = "\xEE\xAD\x84";
// Output of a program, like a build's. Phosphor "terminal-window", U+EAE8.
inline constexpr const char *kTerminal = "\xEE\xAB\xA8";
// Settings. Phosphor "gear", U+E270.
inline constexpr const char *kGear = "\xEE\x89\xB0";
// Back to a default. Phosphor "arrow-counter-clockwise", U+E038.
inline constexpr const char *kReset = "\xEE\x80\xB8";
// Undo. Phosphor "arrow-arc-left", U+E014.
inline constexpr const char *kUndo = "\xEE\x80\x94";
// Redo. Phosphor "arrow-arc-right", U+E016.
inline constexpr const char *kRedo = "\xEE\x80\x96";
// Save. Phosphor "floppy-disk", U+E248.
inline constexpr const char *kSave = "\xEE\x89\x88";
// Delete. Phosphor "trash", U+E4A6.
inline constexpr const char *kTrash = "\xEE\x92\xA6";
// The home view. Phosphor "house", U+E2C2.
inline constexpr const char *kHouse = "\xEE\x8B\x82";
// Selecting by clicking. Phosphor "cursor", U+E1DC.
inline constexpr const char *kSelect = "\xEE\x87\x9C";
// A brush in a map. Phosphor "wall", U+E688.
inline constexpr const char *kBrush = "\xEE\x9A\x88";
// Cutting brushes in two. Phosphor "scissors", U+EAE0.
inline constexpr const char *kClip = "\xEE\xAB\xA0";
// Moving with handles. Phosphor "arrows-out-cardinal", U+E0A4.
inline constexpr const char *kMove = "\xEE\x82\xA4";
// Turning with handles. Phosphor "arrow-clockwise", U+E036.
inline constexpr const char *kRotate = "\xEE\x80\xB6";
// Scaling with handles. Phosphor "resize", U+ED6E.
inline constexpr const char *kScale = "\xEE\xB5\xAE";
// A field maps may change. Phosphor "eye", U+E220.
inline constexpr const char *kEye = "\xEE\x88\xA0";
// A field maps can't change. Phosphor "eye-slash", U+E224.
inline constexpr const char *kEyeSlash = "\xEE\x88\xA4";

} // namespace strafe::ui::icon
