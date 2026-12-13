// ImHex pattern for Strafe's .demo files, as Engine/src/demo/demo_file.cpp
// writes them. Open a demo in ImHex and load this from the Pattern Editor.
#pragma author Strafe
#pragma description Strafe demo recording (.demo)
#pragma magic [ 53 54 52 41 46 45 44 4D ] @ 0x00
#pragma endian little
#pragma array_limit 4000000
#pragma pattern_limit 8000000

import std.io;
import std.string;
import type.magic;

// Actions get numbers in the order frames add them, and Change refers to them
// by number. Counting here lets each added action show its number.
u16 next_action = 0;
u32 next_frame = 0;

struct String {
  u32 length;
  char text[length];
} [[format("format_string")]];

fn format_string(ref String value) {
  return std::format("\"{}\"", value.text);
};

struct Header {
  type::Magic<"STRAFEDM"> magic [[color("D0A040")]];
  u32 version [[color("D0A040")]];
  String title [[color("5090E0")]];
  String build [[color("5090E0")]];
  u32 frame_count [[color("5090E0")]];
  double seconds [[color("5090E0")]];
  // The world when recording started, in .save JSON.
  String save [[color("707070")]];
};

bitfield Parts {
  mouse : 1;
  new_actions : 1;
  changes : 1;
  relative_mouse : 1;
  check : 1;
  padding : 3;
};

struct NewAction {
  u16 number = next_action;
  next_action += 1;
  String name;
} [[format("format_new_action")]];

fn format_new_action(ref NewAction value) {
  return std::format("action {} = \"{}\"", value.number, value.name.text);
};

bitfield ChangeFlags {
  pressed : 1;
  just_pressed : 1;
  just_released : 1;
  padding : 5;
};

struct Change {
  u16 action;
  u8 player;
  float axis_value;
  ChangeFlags flags;
} [[format("format_change")]];

fn format_change(ref Change value) {
  str state = value.flags.pressed ? "down" : "up";
  if (value.flags.just_pressed) state = "pressed";
  if (value.flags.just_released) state = "released";
  return std::format("action {} player {}: {} axis {}", value.action, value.player, state, value.axis_value);
};

struct StateHash {
  String name;
  u64 hash [[format("format_hex"), color("C060C0")]];
} [[format("format_hash")]];

fn format_hex(u64 value) {
  return std::format("{:016X}", value);
};

fn format_hash(ref StateHash value) {
  return std::format("{} {:016X}", value.name.text, value.hash);
};

struct Frame {
  u32 number = next_frame;
  next_frame += 1;
  float delta_seconds [[color("60B060")]];
  Parts parts [[color("A0A0A0")]];
  if (parts.mouse) {
    float mouse_x [[color("E08040")]];
    float mouse_y [[color("E08040")]];
  }
  if (parts.new_actions) {
    u32 new_action_count [[color("40C0C0")]];
    NewAction new_actions[new_action_count] [[color("40C0C0")]];
  }
  if (parts.changes) {
    u32 change_count [[color("E05050")]];
    Change changes[change_count] [[color("E05050")]];
  }
  if (parts.check) {
    u32 check_count [[color("C060C0")]];
    StateHash check[check_count] [[color("C060C0")]];
  }
} [[format("format_frame")]];

fn count(u32 number, str thing) {
  return std::format(", {} {}{}", number, thing, number == 1 ? "" : "s");
};

fn format_frame(ref Frame value) {
  str text = std::format("#{} {:.2f} ms", value.number, value.delta_seconds * 1000.0);
  if (value.parts.mouse) text += std::format(", mouse {:.1f} {:.1f}", value.mouse_x, value.mouse_y);
  if (value.parts.new_actions) text += count(value.new_action_count, "new action");
  if (value.parts.changes) text += count(value.change_count, "change");
  if (value.parts.check) text += ", check";
  return text;
};

Header header @ 0x00;
Frame frames[header.frame_count] @ $;
