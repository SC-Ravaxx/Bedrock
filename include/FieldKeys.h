#pragma once
// The keys of a field the window paints itself - the Feedback page's, and the
// searches of the Blueprints window, the Grind Planner and the Missions
// Database - the same in every one: what a key does to the TextField that
// has the caret, and what a character typed does. What the field holds is
// TextField.h; where its caret stands as drawn, TypedLine.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <cstddef>
#include <string>

#include "TextField.h"

namespace SCMiner {

// The place `at` of a typed text (TextField counts characters) in the wide
// string the window draws, where a letter beyond the Basic Multilingual
// Plane takes two
size_t wideAt(const std::u32string& text, size_t at);

// The clipboard's text, as a field takes it in
std::u32string clipboardTyped(HWND owner);

// A key in a painted field: Left and Right (Shift marks, Ctrl goes by
// words), Home and End, Backspace and Delete (Ctrl: a word), Ctrl+A, the
// clipboard (Ctrl+C, Ctrl+X, Ctrl+V, Shift+Del, Ctrl+Insert, Shift+Insert)
// and Ctrl+Z, Ctrl+Y. `owner` opens the clipboard. `locked`: the words stay
// as they are; the caret still moves and Copy still copies.
// Other: a key of the window's own. Kept: the field's, and nothing changed
// (Copy, or a locked field). Moved: the caret or what is marked. Edited: the
// words.
enum class FieldKey { Other, Kept, Moved, Edited };
FieldKey fieldKey(TextField& field, WPARAM key, HWND owner, bool locked = false);
// ...with Shift and Ctrl given rather than read off the keyboard - as the
// self-test presses them
FieldKey fieldKey(TextField& field, WPARAM key, bool shift, bool ctrl, HWND owner, bool locked = false);

// A typed character (WM_CHAR) for a painted field: true where the field took
// it. One beyond the Basic Multilingual Plane comes in two halves, the first
// kept in `half` till the second; control characters - Backspace, Enter,
// Ctrl with a letter - are keys (fieldKey), never typed.
bool fieldChar(TextField& field, WPARAM typed, char32_t& half, bool locked = false);

}  // namespace SCMiner
