#pragma once
// Where the caret stands in a line of typed text as DrawString draws it, for
// the fields the window paints itself: the Feedback page, the searches and
// the filters. What a field holds is TextField.h; drawing it stays with the
// field.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <gdiplus.h>
#include <string>

namespace SCMiner {

// The x of the caret before letter `at` (0 to line.size()) of `line`, drawn
// by DrawString in one line from `origin` - the point it is drawn at, or the
// left of its box - in `format` (GDI+'s default without one; near-aligned).
// Spaces at the line's end count: a space typed moves the caret on.
//
// GDI+ draws a line's letters at their hinted widths and takes what that
// adds back out of the line, out of its spaces most: the text before the
// caret measured on its own comes out wider than it is drawn, the more spaces
// the wider. So it is measured inside the whole line.
float typedCaretX(Gdiplus::Graphics& g, const std::wstring& line, size_t at, const Gdiplus::Font& font,
                  const Gdiplus::PointF& origin, const Gdiplus::StringFormat* format = nullptr);

}  // namespace SCMiner
