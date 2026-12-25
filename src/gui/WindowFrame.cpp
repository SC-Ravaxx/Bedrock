// The main window's frame: fonts and header controls and where they sit,
// the rail down the left, the header with the page title, the footer and
// the owner-drawn buttons. The pages inside the frame live in their own files.
#include "GuiInternal.h"
#include "Lang.h"
#include "RailOrder.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace SCMiner {

#define ID_BTN_AUTO_REGION  1014

namespace {

// A gear, for the settings: eight flat-topped teeth round a ring, and a
// hole in the middle that the button shows through. Drawn rather than a
// glyph, because not every system has a font with one in it.
void drawGear(Gdiplus::Graphics& g, float cx, float cy, float radius, const Gdiplus::Color& ink) {
    constexpr int TEETH = 8;
    constexpr float PI_F = 3.14159265f;
    const float outer = radius, inner = radius * 0.72f;
    const auto at = [&](float r, float degrees) {
        const float a = degrees * PI_F / 180.0f;
        return Gdiplus::PointF(cx + r * std::cos(a), cy + r * std::sin(a));
    };
    std::vector<Gdiplus::PointF> ring;
    for (int i = 0; i < TEETH; i++) {
        const float middle = i * 360.0f / TEETH;
        ring.push_back(at(inner, middle - 14.0f));
        ring.push_back(at(outer, middle - 8.0f));
        ring.push_back(at(outer, middle + 8.0f));
        ring.push_back(at(inner, middle + 14.0f));
    }
    Gdiplus::GraphicsPath path;
    path.SetFillMode(Gdiplus::FillModeAlternate);
    for (size_t i = 0; i + 1 < ring.size(); i++) path.AddLine(ring[i].X, ring[i].Y, ring[i + 1].X, ring[i + 1].Y);
    path.CloseFigure();
    const float hole = radius * 0.34f;
    path.AddEllipse(cx - hole, cy - hole, 2 * hole, 2 * hole);
    Gdiplus::SolidBrush brush(ink);
    g.FillPath(&brush, &path);
}

// A piece of a jigsaw, for the header's button: a square with a knob on its
// top and one on its right. Drawn rather than a glyph, like the gear.
void drawPuzzle(Gdiplus::Graphics& g, float cx, float cy, float size, const Gdiplus::Color& ink) {
    const float s = size;
    const float k = s * 0.44f;
    const float x = cx - s * 0.56f, y = cy - s * 0.42f;
    Gdiplus::GraphicsPath path;
    path.SetFillMode(Gdiplus::FillModeWinding);
    path.AddRectangle(Gdiplus::RectF(x, y, s, s));
    path.AddEllipse(x + s / 2.0f - k / 2.0f, y - k * 0.72f, k, k);
    path.AddEllipse(x + s - k * 0.28f, y + s / 2.0f - k / 2.0f, k, k);
    Gdiplus::SolidBrush brush(ink);
    g.FillPath(&brush, &path);
}

// A plugin's own icon, by its plugin.json's "icon": a crate, an alien's
// head, a round arrow going back. False where it names none of them (the
// rail then draws the plugin's first letter in a square).
bool drawPluginIcon(Gdiplus::Graphics& g, const std::string& icon, float x, float y, float s,
                    const Gdiplus::Color& ink) {
    // (paths of lines and arcs alone: what the Linux build's GDI+ has too)
    Gdiplus::Pen pen(ink, 1.6f * s);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    struct Pt {
        float u, v;
    };
    // a figure through points on the 20 grid, closed or not
    const auto figure = [&](Gdiplus::GraphicsPath& path, const std::vector<Pt>& pts, bool closed) {
        for (size_t k = 1; k < pts.size(); k++) {
            path.AddLine(x + pts[k - 1].u * s, y + pts[k - 1].v * s, x + pts[k].u * s, y + pts[k].v * s);
        }
        if (closed) path.CloseFigure();
    };
    const auto line = [&](float u1, float v1, float u2, float v2) {
        g.DrawLine(&pen, x + u1 * s, y + v1 * s, x + u2 * s, y + v2 * s);
    };
    // a cubic curve's points, the first left out (it ends the curve before)
    const auto curve = [](std::vector<Pt>& out, Pt a, Pt b, Pt c, Pt d) {
        for (int k = 1; k <= 8; k++) {
            const float t = k / 8.0f, m = 1 - t;
            out.push_back({m * m * m * a.u + 3 * m * m * t * b.u + 3 * m * t * t * c.u + t * t * t * d.u,
                           m * m * m * a.v + 3 * m * m * t * b.v + 3 * m * t * t * c.v + t * t * t * d.v});
        }
    };
    if (icon == "crate") {
        // a box seen from above a corner: its lid and two sides
        Gdiplus::GraphicsPath lid, sides;
        figure(lid, {{10, 2.5f}, {17, 6}, {10, 9.5f}, {3, 6}}, true);
        figure(sides, {{3, 6}, {3, 13.5f}, {10, 17.5f}, {17, 13.5f}, {17, 6}}, false);
        g.DrawPath(&pen, &lid);
        g.DrawPath(&pen, &sides);
        line(10, 9.5f, 10, 17.5f);
        return true;
    }
    if (icon == "alien") {
        // a head wide at the top and narrow at the chin, two slanted eyes
        std::vector<Pt> outline = {{10, 17.5f}};
        curve(outline, {10, 17.5f}, {6, 16}, {3, 12}, {3, 8});
        curve(outline, {3, 8}, {3, 4.5f}, {6, 2.5f}, {10, 2.5f});
        curve(outline, {10, 2.5f}, {14, 2.5f}, {17, 4.5f}, {17, 8});
        curve(outline, {17, 8}, {17, 12}, {14, 16}, {10, 17.5f});
        Gdiplus::GraphicsPath head;
        figure(head, outline, true);
        g.DrawPath(&pen, &head);
        Gdiplus::SolidBrush fill(ink);
        for (int side = -1; side <= 1; side += 2) {
            // an almond, its outer end higher
            const float cx = 10 + side * 3.1f, cy = 10.1f, turn = side * -0.45f;
            std::vector<Pt> eye;
            for (int k = 0; k < 16; k++) {
                const float a = k * 6.2831853f / 16;
                const float ex = 2.3f * std::cos(a), ey = 1.15f * std::sin(a);
                eye.push_back({cx + ex * std::cos(turn) - ey * std::sin(turn), cy + ex * std::sin(turn) + ey * std::cos(turn)});
            }
            Gdiplus::GraphicsPath path;
            figure(path, eye, true);
            g.FillPath(&fill, &path);
        }
        return true;
    }
    if (icon == "history") {
        // a round arrow going back (anticlockwise), open at the top left,
        // its head there
        const float r = 6.5f, cx = 10, cy = 10.5f;
        Gdiplus::GraphicsPath arc;
        arc.AddArc(x + (cx - r) * s, y + (cy - r) * s, 2 * r * s, 2 * r * s, 150.0f, -300.0f);
        g.DrawPath(&pen, &arc);
        const float a = -150.0f * 3.14159265f / 180.0f;
        const float ex = cx + r * std::cos(a), ey = cy + r * std::sin(a);
        const float dx = std::sin(a), dy = -std::cos(a);   // the way it goes there
        for (float turn : {0.65f, -0.65f}) {
            const float c = std::cos(turn), sn = std::sin(turn);
            const float bx = -(dx * c - dy * sn), by = -(dx * sn + dy * c);
            line(ex, ey, ex + 3.6f * bx, ey + 3.6f * by);
        }
        return true;
    }
    return false;
}

}  // namespace

namespace gui_detail {

// The rail's icons: lines on a 20 by 20 grid, its top left at x, y, one
// unit `s` pixels - a scope for the scan, a flask for the refinery, a lens
// for the Ore Finder, a laser head for the gear, a sheet for the blueprints,
// a pencil for the notes, an arrow up for the Datarunner, a jigsaw piece for
// the plugins, a sun of spokes for the settings, two people for the
// community, a wallet for the wallet
void drawRailIcon(Gdiplus::Graphics& g, MinerGUI::RailItem item, float x, float y, float s,
                  const Gdiplus::Color& ink) {
    using R = MinerGUI::RailItem;
    Gdiplus::Pen pen(ink, 1.6f * s);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    const auto line = [&](float x1, float y1, float x2, float y2) {
        g.DrawLine(&pen, x + x1 * s, y + y1 * s, x + x2 * s, y + y2 * s);
    };
    const auto ring = [&](float cx, float cy, float r) {
        g.DrawEllipse(&pen, x + (cx - r) * s, y + (cy - r) * s, 2 * r * s, 2 * r * s);
    };
    const auto shape = [&](std::initializer_list<Gdiplus::PointF> points, bool closed) {
        Gdiplus::GraphicsPath path;
        const Gdiplus::PointF* last = nullptr;
        for (const Gdiplus::PointF& p : points) {
            if (last) path.AddLine(x + last->X * s, y + last->Y * s, x + p.X * s, y + p.Y * s);
            last = &p;
        }
        if (closed) path.CloseFigure();
        g.DrawPath(&pen, &path);
    };
    switch (item) {
        case R::Scan:
            ring(10, 10, 7);
            ring(10, 10, 3);
            line(10, 10, 15, 5);
            break;
        case R::Datarunner:
            line(10, 13, 10, 4);
            shape({{6.5f, 7.5f}, {10, 4}, {13.5f, 7.5f}}, false);
            line(4, 16, 16, 16);
            break;
        case R::Refinery:
            line(8, 3, 12, 3);
            shape({{9, 3}, {9, 8}, {5, 16}, {15, 16}, {11, 8}, {11, 3}}, false);
            line(6.5f, 13, 13.5f, 13);
            break;
        case R::Finder:
            ring(9, 9, 5);
            line(13, 13, 17, 17);
            break;
        case R::Gear: {
            // a laser head from the side: its body, the nozzle narrowing out
            // of it, and the beam
            Gdiplus::GraphicsPath body;
            addRoundRect(body, Gdiplus::RectF(x + 1.5f * s, y + 6 * s, 8 * s, 8 * s), 1.5f * s);
            g.DrawPath(&pen, &body);
            Gdiplus::GraphicsPath nozzle;
            nozzle.AddLine(x + 9.5f * s, y + 7.5f * s, x + 13 * s, y + 9 * s);
            nozzle.AddLine(x + 13 * s, y + 9 * s, x + 13 * s, y + 11 * s);
            nozzle.AddLine(x + 13 * s, y + 11 * s, x + 9.5f * s, y + 12.5f * s);
            nozzle.CloseFigure();
            Gdiplus::SolidBrush fill(ink);
            g.FillPath(&fill, &nozzle);
            line(15, 10, 18.5f, 10);
            break;
        }
        case R::Shops:
            // a shopping bag and its handle
            shape({{4.2f, 7.2f}, {15.8f, 7.2f}, {15, 17.2f}, {5, 17.2f}}, true);
            {
                // (as a path: the Linux build's Graphics draws no arc of its own)
                Gdiplus::GraphicsPath handle;
                handle.AddLine(x + 7.4f * s, y + 7.2f * s, x + 7.4f * s, y + 5.6f * s);
                handle.AddArc(x + 7.4f * s, y + 3 * s, 5.2f * s, 5.2f * s, 180.0f, 180.0f);
                handle.AddLine(x + 12.6f * s, y + 5.6f * s, x + 12.6f * s, y + 7.2f * s);
                g.DrawPath(&pen, &handle);
            }
            break;
        case R::Blueprints: {
            Gdiplus::GraphicsPath sheet;
            addRoundRect(sheet, Gdiplus::RectF(x + 4 * s, y + 3 * s, 12 * s, 14 * s), 1.5f * s);
            g.DrawPath(&pen, &sheet);
            line(7, 7, 13, 7);
            line(7, 10, 13, 10);
            line(7, 13, 11, 13);
            break;
        }
        case R::Missions:
            // a flag on its pole: a mission marker
            line(5, 2.5f, 5, 17.5f);
            shape({{5, 3.5f}, {15.5f, 3.5f}, {12.5f, 7.5f}, {15.5f, 11.5f}, {5, 11.5f}}, false);
            break;
        case R::Notes:
            shape({{4, 16}, {5, 12}, {13, 4}, {16, 7}, {8, 15}}, true);
            line(11, 6, 14, 9);
            break;
        case R::Plugins: {
            // a knob on top and one on the right, a socket on the left
            Gdiplus::GraphicsPath piece;
            const auto at = [&](float u) { return u * s; };
            piece.AddLine(x + at(5), y + at(7), x + at(8), y + at(7));
            piece.AddArc(x + at(8), y + at(5), at(4), at(4), 180.0f, 180.0f);
            piece.AddLine(x + at(12), y + at(7), x + at(15), y + at(7));
            piece.AddLine(x + at(15), y + at(7), x + at(15), y + at(10));
            piece.AddArc(x + at(13), y + at(10), at(4), at(4), 270.0f, 180.0f);
            piece.AddLine(x + at(15), y + at(14), x + at(15), y + at(17));
            piece.AddLine(x + at(15), y + at(17), x + at(5), y + at(17));
            piece.AddLine(x + at(5), y + at(17), x + at(5), y + at(14));
            piece.AddArc(x + at(3), y + at(10), at(4), at(4), 90.0f, -180.0f);
            piece.CloseFigure();
            g.DrawPath(&pen, &piece);
            break;
        }
        case R::Settings:
            ring(10, 10, 3);
            line(10, 2.5f, 10, 5.5f);
            line(10, 14.5f, 10, 17.5f);
            line(2.5f, 10, 5.5f, 10);
            line(14.5f, 10, 17.5f, 10);
            line(4.7f, 4.7f, 6.8f, 6.8f);
            line(13.2f, 13.2f, 15.3f, 15.3f);
            line(4.7f, 15.3f, 6.8f, 13.2f);
            line(13.2f, 6.8f, 15.3f, 4.7f);
            break;
        case R::Plugin: {
            // its first letter is drawn by the rail; here the square round it
            Gdiplus::GraphicsPath square;
            addRoundRect(square, Gdiplus::RectF(x + 3 * s, y + 3 * s, 14 * s, 14 * s), 4.0f * s);
            g.DrawPath(&pen, &square);
            break;
        }
        case R::Community: {
            // two people: the one in front a head and shoulders, the other's
            // head and shoulder behind it at the right. The shoulders are
            // curves, drawn in short straight pieces.
            ring(7.5f, 6.5f, 3);
            const auto curve = [&](std::vector<Gdiplus::PointF>& out, Gdiplus::PointF a, Gdiplus::PointF b,
                                   Gdiplus::PointF c, Gdiplus::PointF d) {
                for (int k = out.empty() ? 0 : 1; k <= 8; k++) {
                    const float t = (float)k / 8.0f, u = 1.0f - t;
                    const float wa = u * u * u, wb = 3 * u * u * t, wc = 3 * u * t * t, wd = t * t * t;
                    out.push_back(Gdiplus::PointF(x + (wa * a.X + wb * b.X + wc * c.X + wd * d.X) * s,
                                                  y + (wa * a.Y + wb * b.Y + wc * c.Y + wd * d.Y) * s));
                }
            };
            std::vector<Gdiplus::PointF> front, back;
            curve(front, {2, 17}, {2, 13.2f}, {4.4f, 11.5f}, {7.5f, 11.5f});
            curve(front, {7.5f, 11.5f}, {10.6f, 11.5f}, {13, 13.2f}, {13, 17});
            g.DrawLines(&pen, front.data(), (INT)front.size());
            curve(back, {15, 11.3f}, {16.9f, 11.9f}, {18, 13.6f}, {18, 16.2f});
            g.DrawLines(&pen, back.data(), (INT)back.size());
            // the other's head: half a ring from its top round to its foot
            const float r = 2.741f;
            Gdiplus::GraphicsPath head;
            head.AddArc(x + (12.9f - r) * s, y + (6.25f - r) * s, 2 * r * s, 2 * r * s, 255.2f, 180.0f);
            g.DrawPath(&pen, &head);
            break;
        }
        case R::Wallet: {
            // a wallet: its body, the flap's edge over it, the clasp at its side
            Gdiplus::GraphicsPath body;
            addRoundRect(body, Gdiplus::RectF(x + 2.5f * s, y + 5.5f * s, 15 * s, 11 * s), 2.0f * s);
            g.DrawPath(&pen, &body);
            line(4.5f, 5.5f, 13.5f, 3);
            line(13.5f, 3, 14.5f, 5.5f);
            Gdiplus::GraphicsPath clasp;
            addRoundRect(clasp, Gdiplus::RectF(x + 12 * s, y + 9 * s, 5.5f * s, 4 * s), 1.2f * s);
            g.DrawPath(&pen, &clasp);
            break;
        }
    }
}

// A count on the rail, at the top right of its item: a pill of `face` with
// the figure in the ink that reads on it, its right edge at `right`; where it
// lies over an icon, a ring of `ring` round it parts the two
void railBadge(Gdiplus::Graphics& g, float right, float top, int count, const Gdiplus::Color& face, float s,
               const Gdiplus::Color& ring) {
    const std::wstring n = std::to_wstring(count);
    Gdiplus::GraphicsPath numeral;
    numeral.AddString(n.c_str(), -1, &numeralFamily(), Gdiplus::FontStyleBold, Type::MICRO.px * s, Gdiplus::PointF(0, 0),
                      nullptr);
    Gdiplus::RectF outline;
    numeral.GetBounds(&outline);
    const float h = 15.0f * s, w = (std::max)(h, outline.Width + 10.0f * s);
    const Gdiplus::RectF pill(right - w, top, w, h);
    if (ring.GetA() > 0) {
        const float r = 2.0f * s;
        fillRoundRect(g, Gdiplus::RectF(pill.X - r, pill.Y - r, pill.Width + 2 * r, pill.Height + 2 * r), h / 2 + r,
                      ring);
    }
    fillRoundRect(g, pill, h / 2, face);
    // the numeral centred by its own outline, as the Refinery button's is
    Gdiplus::Matrix into;
    into.Translate(pill.X + (pill.Width - outline.Width) / 2 - outline.X,
                   pill.Y + (pill.Height - outline.Height) / 2 - outline.Y);
    numeral.Transform(&into);
    Gdiplus::SolidBrush ink(inkOn(face));
    g.FillPath(&ink, &numeral);
}

}  // namespace gui_detail

void MinerGUI::createFonts() {
    if (controlFont_) DeleteObject(controlFont_);
    controlFont_ = CreateFontW(
        -scale(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}

void MinerGUI::createControls() {
    const DWORD editStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER | ES_CENTER;
    const DWORD btnStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW;

    // The header's buttons: live, overlay, keys, the gear (settings) and the
    // ? (about).
    btnLiveMode_ = CreateWindowW(L"BUTTON", tr(L"Live off"), btnStyle,
        0, 0, 10, 10, hwnd_, (HMENU)ID_BTN_LIVEMODE, hInstance_, nullptr);

    btnOverlay_ = CreateWindowW(L"BUTTON", tr(L"Overlay"), btnStyle,
        0, 0, 10, 10, hwnd_, (HMENU)ID_BTN_OVERLAY, hInstance_, nullptr);

    btnKeys_ = CreateWindowW(L"BUTTON", tr(L"Keys"), btnStyle,
        0, 0, 10, 10, hwnd_, (HMENU)ID_BTN_KEYS, hInstance_, nullptr);

    btnAbout_ = CreateWindowW(L"BUTTON", L"?", btnStyle,
        0, 0, 10, 10, hwnd_, (HMENU)ID_BTN_ABOUT, hInstance_, nullptr);

    // ...and beside the ? the gear, for the settings: drawn, its name there
    // for a screen reader only (paintOwnerButton)
    btnSettings_ = CreateWindowW(L"BUTTON", tr(L"Settings"), btnStyle,
        0, 0, 10, 10, hwnd_, (HMENU)ID_BTN_SETTINGS, hInstance_, nullptr);

    // ...and beside the gear a piece of a jigsaw, for the plugins - drawn
    // the same way
    btnPlugins_ = CreateWindowW(L"BUTTON", tr(L"Plugins"), btnStyle,
        0, 0, 10, 10, hwnd_, (HMENU)ID_BTN_PLUGINS, hInstance_, nullptr);

    // The action row holds the things to look something up in; LIVE is in
    // the header.
    btnRefinery_ = CreateWindowW(L"BUTTON", tr(L"Refinery"), btnStyle,
        0, 0, 10, 10, hwnd_, (HMENU)ID_BTN_REFINERY, hInstance_, nullptr);

    btnPlan_ = CreateWindowW(L"BUTTON", tr(L"Ore Finder"), btnStyle,
        0, 0, 10, 10, hwnd_, (HMENU)ID_BTN_PLAN, hInstance_, nullptr);

    btnCraft_ = CreateWindowW(L"BUTTON", tr(L"Blueprints"), btnStyle,
        0, 0, 10, 10, hwnd_, (HMENU)ID_BTN_CRAFT, hInstance_, nullptr);

    btnNotes_ = CreateWindowW(L"BUTTON", tr(L"Notes"), btnStyle,
        0, 0, 10, 10, hwnd_, (HMENU)ID_BTN_NOTES, hInstance_, nullptr);

    // The overlay's own: a rock's ores one to a row or all on one line
    // (placeOreRowsButton)
    btnOreRows_ = CreateWindowW(L"BUTTON", tr(L"Rows"), btnStyle & ~WS_VISIBLE,
        0, 0, 10, 10, hwnd_, (HMENU)ID_BTN_ORE_ROWS, hInstance_, nullptr);


}

void MinerGUI::layoutControls() {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const auto move = [&](const ButtonPlace& place, int dx) {
        MoveWindow(place.button, place.rect.left + dx, place.rect.top, place.rect.right - place.rect.left,
                   place.rect.bottom - place.rect.top, TRUE);
    };

    // Controls that only exist in the full window
    HWND fullOnly[] = {btnPlan_, btnCraft_, btnNotes_, btnKeys_, btnRefinery_, btnAbout_, btnSettings_, btnPlugins_};
    // A card drawn by the parent cannot cover a child window: under one,
    // no button is up (buttonsUnderCard)
    const bool underCard = uexWelcome_.step || datarunnerOpen_ || keysOpen_ || aboutOpen_ || backupOpen_ || whatsNewOpen_;
    // LIVE and OVERLAY (FULL) are in both
    for (HWND h : {btnLiveMode_, btnOverlay_}) {
        if (h) ShowWindow(h, underCard ? SW_HIDE : SW_SHOW);
    }

    if (overlayMode_) {
        for (HWND h : fullOnly) ShowWindow(h, SW_HIDE);
        // (Rows is placed by placeOreRowsButton, which also says whether it
        // is up at all)
        for (const ButtonPlace& place : buttonPlaces(true, rc.right, rc.bottom, overlayZoom_)) {
            if (place.button != btnOreRows_) move(place, 0);
        }
        placeOreRowsButton();
        placeStripWindow();   // ...and its strip's window, at the overlay's size beside it
        return;
    }

    // Beside the rail, the tools are on the rail: the action row, the gear
    // and the jigsaw piece are not up at all
    const bool rail = railShown();
    for (HWND h : fullOnly) {
        const bool onRail = h == btnPlan_ || h == btnCraft_ || h == btnNotes_ || h == btnRefinery_ ||
                            h == btnSettings_ || h == btnPlugins_;
        ShowWindow(h, rail && onRail ? SW_HIDE : SW_SHOW);
    }
    placeOreRowsButton();
    // ...except those a panel is lying over. These are real child windows, so
    // they draw themselves on top of anything the parent paints - a card over
    // them is a card with four buttons punched through it.
    if (lookingOpen_ || loadoutOpen_ || shipPickerOpen_ || placePickerOpen_) {
        for (HWND b : {btnRefinery_, btnPlan_, btnCraft_, btnNotes_}) {
            if (b) ShowWindow(b, SW_HIDE);
        }
    }
    // ...and the first start's UEX offer lies over all of them, the header's
    // too - as do the Datarunner's card and the others
    if (underCard) {
        for (HWND b : {btnLiveMode_, btnPlan_, btnCraft_, btnNotes_, btnKeys_, btnOverlay_, btnRefinery_, btnAbout_,
                       btnSettings_, btnPlugins_}) {
            if (b) ShowWindow(b, SW_HIDE);
        }
    }
    for (const ButtonPlace& place : buttonPlaces(false, rc.right - railWidth(), rc.bottom, 1.0f, rail)) {
        move(place, railWidth());
    }
}

std::vector<MinerGUI::ButtonPlace> MinerGUI::buttonPlaces(bool overlay, int cw, int ch, float zoom, bool rail) const {
    std::vector<ButtonPlace> places;
    const auto put = [&](HWND button, int x, int y, int w, int h) {
        if (button) places.push_back({button, {x, y, x + w, y + h}});
    };
    if (overlay) {
        // Compact: LIVE toggle + FULL button in the top-right corner, grown
        // or shrunk with the overlay
        const auto z = [&](int pixels) { return (int)std::lround(pixels * zoom); };
        const int btnH = z(scale(20));
        const int btnY = z(scale(8));
        put(btnOverlay_, cw - z(scale(8)) - z(scale(46)), btnY, z(scale(46)), btnH);
        put(btnLiveMode_, cw - z(scale(8)) - z(scale(46)) - z(scale(4)) - z(scale(58)), btnY, z(scale(58)), btnH);
        // ...and Rows left of the grip in the corner, as tall as LIVE and
        // Full: at 18 its words did not fit grown or shrunk, and were left out
        put(btnOreRows_, cw - z(scale(14 + ORE_ROWS_BUTTON_W)), ch - z(scale(5 + 20)), z(scale(ORE_ROWS_BUTTON_W)),
            z(scale(20)));
        return places;
    }
    const int M = scale(MARGIN);
    const int gap = scale(8);

    // The header row, right to left: ?, the gear, the jigsaw piece,
    // OVERLAY, KEYS, LIVE. LIVE sits with them because it is a switch, not a
    // place to look something up, and the ? is last because it is the one
    // nobody needs twice - the gear, the settings, next to it for the same
    // reason, and the plugins beside the settings.
    const int qW = scale(24);
    if (rail) {
        // Beside the rail: the ? at the end, OVERLAY, KEYS and LIVE before
        // it as they were - the gear and the jigsaw piece are on the rail
        put(btnAbout_, cw - M - qW, scale(14), qW, scale(24));
        const int right = cw - M - qW - scale(4);
        put(btnOverlay_, right - scale(78), scale(14), scale(78), scale(24));
        put(btnKeys_, right - scale(78) - scale(52), scale(14), scale(48), scale(24));
        put(btnLiveMode_, right - scale(78) - scale(52) - scale(66), scale(14), scale(62), scale(24));
        return places;
    }
    put(btnAbout_, cw - M - qW, scale(14), qW, scale(24));
    put(btnSettings_, cw - M - qW - scale(4) - qW, scale(14), qW, scale(24));
    put(btnPlugins_, cw - M - 3 * qW - scale(8), scale(14), qW, scale(24));
    const int headRight = cw - M - 3 * qW - scale(12);
    put(btnOverlay_, headRight - scale(78), scale(14), scale(78), scale(24));
    put(btnKeys_, headRight - scale(78) - scale(52), scale(14), scale(48), scale(24));
    put(btnLiveMode_, headRight - scale(78) - scale(52) - scale(66), scale(14), scale(62), scale(24));

    // The ore pick is drawn rather than a child window - see drawLookingField.

    // Action row: refinery, ore finder, blueprints and notes, a quarter of the
    // width each. Tracking has no switch; it is always on.
    const int rowY = scale(LY_CONTROLS) + extraTop();
    const int rowH = scale(28);
    const int actW = (cw - 2 * M - 3 * gap) / 4;
    put(btnRefinery_, M, rowY, actW, rowH);
    put(btnPlan_, M + actW + gap, rowY, actW, rowH);
    put(btnCraft_, M + 2 * (actW + gap), rowY, actW, rowH);
    put(btnNotes_, M + 3 * (actW + gap), rowY, cw - M - (M + 3 * (actW + gap)), rowH);
    return places;
}

// ---- the rail ---------------------------------------------------------------
// Down the full window's left, a step darker than the window: Bedrock's
// mark at the head, the pages - the scan, each plugin and the plugins' list -
// and the tools that have windows of their own, lit while those are open;
// the feedback, the settings and the Datarunner at the foot. A count where
// the window has one: the Datarunner's pictures waiting, the Refinery's work
// orders done.
void MinerGUI::drawRail(Gdiplus::Graphics& g, int rw, int ch) {
    railHits_.clear();
    if (rw <= 0) return;
    using R = RailItem;
    const float s = scaleF(1.0f);
    Gdiplus::SolidBrush railBrush(COL_RAIL);
    g.FillRectangle(&railBrush, 0.0f, 0.0f, (float)rw, (float)ch);

    Gdiplus::Font labelFont(&markFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    // under the Wallet's icon its balance, in figures
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Color walletInk;
    bool walletFigure = false;
    const std::wstring walletWord = railWalletWord(walletInk, walletFigure);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    centred.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    const float itemW = 60 * s, itemH = 52 * s, gap = 2 * s;
    const float x = ((float)rw - itemW) / 2.0f;
    // the foot: the plugins' list, the feedback - where the build can send
    // it -, the settings under it and the Datarunner last
    const int footItems = communityAvailable_ ? 4 : 3;
    const float footY = (float)ch - 12 * s - footItems * itemH - (footItems - 1) * gap;
    // Bedrock's amber square at the head, over the pages
    const float mark = 14 * s;
    fillRoundRect(g, Gdiplus::RectF(((float)rw - mark) / 2.0f, 12 * s + (40 * s - mark) / 2.0f, mark, mark), 4 * s,
                  COL_ACCENT);
    float y = 52 * s;
    // the scan's page, or the Datarunner's over it
    const bool page = !pluginPage_ && !gearPage_ && !shopsPage_ && !communityPage_ && !walletPage_;
    const auto item = [&](R kind, const std::wstring& label, const std::string& id, bool active, int count,
                          const Gdiplus::Color& face, bool lifted = false, const std::string& icon = "") {
        const Gdiplus::RectF box(x, y, itemW, itemH);
        // (nothing lit under an item being dragged; the dragged one stands out)
        const bool hot = !active && !railDrag_.moving && isHot(hoverMain_, box);
        if (lifted) fillRoundRect(g, box, 10 * s, COL_CARD_HI);
        if (active) fillRoundRect(g, box, 10 * s, COL_CARD_HI);
        else if (hot) fillRoundRect(g, box, 10 * s, COL_CARD);
        const Gdiplus::Color ink = active ? COL_ACCENT : hot ? COL_TEXT : COL_TEXT_DIM;
        const float iconX = box.X + (itemW - 20 * s) / 2.0f, iconY = box.Y + 8 * s;
        const bool own = kind == R::Plugin && drawPluginIcon(g, icon, iconX, iconY, s, ink);
        if (!own) drawRailIcon(g, kind, iconX, iconY, s, ink);
        if (kind == R::Plugin && !own && !label.empty()) {
            // a plugin's first letter, centred in the square by its own
            // outline (DrawString's box leaves a W a pixel and a half left)
            const std::wstring letter(1, (wchar_t)std::towupper(label[0]));
            Gdiplus::GraphicsPath glyph;
            glyph.AddString(letter.c_str(), -1, &markFamily(), Gdiplus::FontStyleRegular, scaleF(Type::LABEL),
                            Gdiplus::PointF(0, 0), nullptr);
            Gdiplus::RectF outline;
            glyph.GetBounds(&outline);
            Gdiplus::Matrix into;
            into.Translate(iconX + 10 * s - outline.Width / 2 - outline.X, iconY + 10 * s - outline.Height / 2 - outline.Y);
            glyph.Transform(&into);
            Gdiplus::SolidBrush letterInk(ink);
            g.FillPath(&letterInk, &glyph);
        }
        // the word under it, as wide as the rail: Datarunner is. The Wallet's
        // is its balance, green or red by how the session has gone.
        const bool wallet = kind == R::Wallet;
        Gdiplus::SolidBrush words(wallet && walletInk.GetA() ? walletInk : active || hot ? COL_TEXT : COL_TEXT_DIM);
        g.DrawString(label.c_str(), -1, wallet && walletFigure ? &figureFont : &labelFont,
                     Gdiplus::RectF(0.0f, box.Y + 31 * s, (float)rw, 14 * s), &centred, &words);
        if (count > 0) railBadge(g, box.GetRight() - 6 * s, box.Y + 4 * s, count, face, s);
        if (!lifted) railHits_.push_back({box, kind, id});
        y += itemH + gap;
    };
    // A group of items in the player's order (RailOrder.h): where one of it
    // is being dragged, the others make room where it would go, and it is
    // drawn last, under the pointer; `bottom` as far down as they may go
    struct Entry {
        R kind;
        std::wstring label;
        std::string id;
        bool active;
        int count;
        Gdiplus::Color face;
        std::string icon;   // a plugin's own (drawPluginIcon)
    };
    const auto group = [&](const std::vector<Entry>& entries, float bottom) {
        std::vector<std::string> keys;
        for (const Entry& e : entries) keys.push_back(railKey(e.kind, e.id));
        const std::vector<std::string> order = RailOrder::arranged(keys, railOrder_);
        const auto entryOf = [&](const std::string& key) -> const Entry& {
            return entries[(size_t)(std::find(keys.begin(), keys.end(), key) - keys.begin())];
        };
        const bool dragging = railDrag_.moving && std::find(keys.begin(), keys.end(), railDrag_.key) != keys.end();
        const float top = y, step = itemH + gap;
        int slot = -1;
        if (dragging) {
            const int others = (int)order.size() - 1;
            slot = std::clamp((int)std::lround((railDrag_.y - railDrag_.grab - top) / step), 0, others);
            railDropGroup_ = RailOrder::moved(order, railDrag_.key, slot);
        }
        int at = 0;
        for (const std::string& key : order) {
            if (dragging && key == railDrag_.key) continue;
            if (at == slot) y += step;   // the room it would be dropped into
            if (y + itemH > bottom) break;
            const Entry& e = entryOf(key);
            item(e.kind, e.label, e.id, e.active, e.count, e.face, false, e.icon);
            at++;
        }
        if (dragging && slot >= at) y = top + (float)(order.size()) * step;   // (dropped last: its room after them)
        if (dragging) {
            const float end = y;
            y = std::clamp(railDrag_.y - railDrag_.grab, top, top + (float)(order.size() - 1) * step);
            const Entry& e = entryOf(railDrag_.key);
            item(e.kind, e.label, e.id, e.active, e.count, e.face, true, e.icon);
            y = end;
        }
    };

    group({{R::Scan, tr(L"Scan"), "", page && !datarunnerOpen_, 0, COL_ACCENT},
           {R::Refinery, tr(L"Refinery"), "", refineryVisible_, refineryDoneCount(), COL_GREEN},
           {R::Finder, tr(L"Ore Finder"), "", plannerVisible_, 0, COL_ACCENT},
           {R::Gear, tr(L"Gear"), "", gearPage_, 0, COL_ACCENT},
           {R::Shops, tr(L"Shops"), "", shopsPage_, 0, COL_ACCENT},
           {R::Blueprints, tr(L"Blueprints"), "", craftingVisible_, 0, COL_ACCENT},
           {R::Missions, tr(L"Missions"), "", grindVisible_, 0, COL_ACCENT},
           {R::Wallet, walletWord, "", walletPage_, 0, COL_ACCENT},
           {R::Notes, tr(L"Notes"), "", notesVisible_, 0, COL_ACCENT}},
          footY);

    // a short line, then each plugin put in that can run and is to be shown
    // (its Show box in the list), as many as there is room for
    std::vector<Entry> plugins;
    for (const auto& e : pluginList_) {
        if (!e.installed || !e.problem.empty() || !e.shown) continue;
        plugins.push_back({R::Plugin, toW(e.name.empty() ? e.id : e.name), e.id, pluginPage_ && pluginShown_ == e.id, 0,
                           COL_ACCENT, e.icon});
    }
    if (!plugins.empty()) {
        const float lineY = std::round(y + 6 * s);
        hairline(g, x + (itemW - 32 * s) / 2.0f, lineY, x + (itemW + 32 * s) / 2.0f);
        y = lineY + 9 * s;
        group(plugins, footY - gap);
    }

    // the foot: the plugins' list - with how many of them have an update -
    // over the community
    y = (std::max)(y, footY);
    item(R::Plugins, tr(L"Plugins"), "", pluginPage_ && pluginShown_.empty(), pluginUpdates(), COL_ACCENT);
    if (communityAvailable_) item(R::Community, tr(L"Community"), "", communityPage_, 0, COL_ACCENT);
    item(R::Settings, tr(L"Settings"), "", settingsVisible_, 0, COL_ACCENT);
    item(R::Datarunner, tr(L"Datarunner"), "", page && datarunnerOpen_, datarunnerWaiting(), COL_ACCENT);
}

void MinerGUI::railPick(RailItem item, const std::string& id) {
    using R = RailItem;
    const bool datarunnerWasOpen = datarunnerOpen_;
    const bool aPage = item == R::Scan || item == R::Gear || item == R::Shops || item == R::Datarunner ||
                       item == R::Plugins || item == R::Plugin || item == R::Community || item == R::Wallet;
    // a card over the page goes, as a click beside it would take it away;
    // the Datarunner's is a page, and goes for another page only
    if (aPage) closeOtherSheets(pluginPage_);
    else closeOtherSheets(datarunnerOpen_);
    switch (item) {
        case R::Scan:
            toScanPage();
            break;
        case R::Gear:
            showGearPage();
            break;
        case R::Shops:
            showShopsPage();
            break;
        case R::Datarunner:
            // its card, the page; a second click shuts it. How it works over
            // it, until "Don't show next time" was ticked once.
            if (!datarunnerWasOpen) {
                showDatarunner(true, true);
                if (!uexAccount_.introOff) showDatarunnerIntro(true);
            }
            break;
        case R::Refinery:
            toggleRefinery();
            break;
        case R::Finder:
            togglePlanner();
            break;
        case R::Blueprints:
            toggleCrafting();
            break;
        case R::Missions:
            toggleGrind();
            break;
        case R::Notes:
            toggleNotes();
            break;
        case R::Settings:
            toggleSettings();
            break;
        case R::Plugins:
            showPluginPage("");
            break;
        case R::Plugin:
            showPluginPage(id);
            break;
        case R::Community:
            showCommunityPage();
            break;
        case R::Wallet:
            showWalletPage();
            break;
    }
    // the page has the keys: a search typed into, the arrows scrolling
    if (aPage && hwnd_ && !headless_) SetFocus(hwnd_);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::toScanPage() {
    // the Gear page goes, the Shops page, the Community page or the Wallet's
    leaveShopsPage();
    leaveCommunityPage();
    leaveWalletPage();
    if (gearPage_) {
        gearPage_ = false;
        if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    }
    if (!pluginPage_) return;
    endPluginTyping(false);
    pluginPage_ = false;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::railRepaint() {
    if (hwnd_ && railShown()) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::buttonsUnderCard(bool on) {
    if (on) {
        for (HWND b : {btnLiveMode_, btnPlan_, btnCraft_, btnNotes_, btnKeys_, btnOverlay_, btnRefinery_, btnAbout_,
                       btnSettings_, btnPlugins_}) {
            if (b) ShowWindow(b, SW_HIDE);
        }
    } else {
        layoutControls();   // back as the window has them: beside the rail, or the overlay's few
    }
}

void MinerGUI::drawHeader(Gdiplus::Graphics& g, int cw, bool stripOnly) {
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);

    const float M = (float)scale(MARGIN);
    // where the buttons begin, from the right: the gear and the jigsaw piece
    // are not among them - beside the rail they are on it, and on a phone's
    // picture they would open nothing
    const float buttonsW = scaleF(206);
    // The words on the left end before the pulse and the LIVE button, or a
    // ship name behind the version runs in under them
    const float subRight = (float)cw - M - buttonsW - scaleF(10);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    // The game's version - and once Game.log names a ship, the ship in place
    // of "Mining companion", which is the less useful of the two words. Out
    // of the seat the ship is shown fainter, not longer.
    const auto gameLine = [&](const Gdiplus::Font& font, float x, float y) {
        const float h = font.GetSize() * 1.4f;
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
        // a session recording (Ctrl+Alt+R) runs: REC and its time first
        if (!recLabel_.empty()) {
            const std::wstring rec = recLabel_ + L"  \u00B7";
            Gdiplus::SolidBrush recBrush(COL_RED);
            g.DrawString(rec.c_str(), -1, &font, Gdiplus::PointF(x, y), &recBrush);
            Gdiplus::RectF recUsed;
            g.MeasureString(rec.c_str(), -1, &font, Gdiplus::PointF(0, 0), &recUsed);
            x += recUsed.Width + scaleF(2);
        }
#endif
        if (shipLabel_.empty()) {
            g.DrawString(tr(L"Mining companion  ·  Star Citizen 5.0"), -1, &font, Gdiplus::RectF(x, y, subRight - x, h),
                         &oneLine, &dimBrush);
            return;
        }
        const wchar_t* lead = tr(L"Star Citizen 5.0  ·");
        g.DrawString(lead, -1, &font, Gdiplus::PointF(x, y), &dimBrush);
        Gdiplus::RectF used;
        g.MeasureString(lead, -1, &font, Gdiplus::PointF(0, 0), &used);
        const float shipX = x + used.Width + scaleF(2);
        Gdiplus::RectF shipRect(shipX, y, (std::max)(subRight - shipX, scaleF(20)), h);
        Gdiplus::SolidBrush shipBrush(shipInSeat_ ? COL_TEXT : COL_TEXT_FAINT);
        g.DrawString(shipLabel_.c_str(), -1, &font, shipRect, &oneLine, &shipBrush);
    };

    if (railShown() || phonePageUp_ != 0) {
        // The page's name, and under it what it is about: the game and the
        // ship on the scan page, a plugin's own line on its page. Bedrock's
        // amber square stands at the head of the rail. (The phone's Wallet
        // and plugin views have the page's name too.)
        Gdiplus::Font titleFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font metaFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        // their first strokes on the margin, where the buttons' last ends
        // (GDI+ keeps a sixth of the em clear before a string)
        const float x = M - scaleF(5), metaX = M - scaleF(3);
        const bool plugin = pluginPageUp();
        const bool gear = gearPageUp();
        const bool shops = shopsPageUp();
        const bool community = communityPageUp();
        const bool wallet = walletPageUp();
        const std::wstring title =
            plugin ? shownW(pluginCurrent_.title)
                   : std::wstring(gear ? tr(L"Gear") : shops ? tr(L"Shops") : community ? tr(L"Community")
                                  : wallet ? tr(L"Wallet") : tr(L"Scan"));
        g.DrawString(title.c_str(), -1, &titleFont, Gdiplus::RectF(x, scaleF(5), subRight - x, scaleF(31)), &oneLine,
                     &textBrush);
        if (plugin) {
            g.DrawString(shownW(pluginCurrent_.subtitle).c_str(), -1, &metaFont,
                         Gdiplus::RectF(metaX, scaleF(33), subRight - metaX, scaleF(17)), &oneLine, &dimBrush);
        } else if (community) {
            g.DrawString(tr(L"Crews, Discord and feedback"), -1, &metaFont,
                         Gdiplus::RectF(metaX, scaleF(33), subRight - metaX, scaleF(17)), &oneLine, &dimBrush);
        } else if (wallet) {
            g.DrawString(tr(L"aUEC from Game Telemetry"), -1, &metaFont,
                         Gdiplus::RectF(metaX, scaleF(33), subRight - metaX, scaleF(17)), &oneLine, &dimBrush);
        } else if (gear || shops) {
            // the game, and where the shops' distances are from
            std::string where = whereSystem_;
            if (!wherePlace_.empty()) where += (where.empty() ? "" : " - ") + wherePlace_;
            const std::wstring line = tr(L"Star Citizen 5.0") + (where.empty() ? std::wstring() : L"  ·  " + toW(where));
            g.DrawString(line.c_str(), -1, &metaFont, Gdiplus::RectF(metaX, scaleF(33), subRight - metaX, scaleF(17)),
                         &oneLine, &dimBrush);
        } else {
            gameLine(metaFont, metaX, scaleF(33));
        }
    } else {
        // Wordmark: an amber square, the name, the long name beneath
        fillRoundRect(g, Gdiplus::RectF(M, (float)scale(18), scaleF(8), scaleF(8)), scaleF(2), COL_ACCENT);
        g.DrawString(L"Bedrock", -1, &markFont, Gdiplus::PointF(M + scaleF(14), (float)scale(8)), &textBrush);
        {
            // "by Ravaxx" beside the name, in the quiet ink: whose app this is
            Gdiplus::RectF markW;
            g.MeasureString(L"Bedrock", -1, &markFont, Gdiplus::PointF(0, 0), &markW);
            Gdiplus::Font byFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            g.DrawString(tr(L"by Ravaxx"), -1, &byFont,
                         Gdiplus::PointF(M + scaleF(16) + markW.Width, (float)scale(20)), &dimBrush);
        }
        gameLine(subFont, M + scaleF(15), (float)scale(36));
    }

    // The scanning pulse, left of the LIVE button. No word with it: the
    // button already says on or off.
    if (liveModeActive_) {
        Gdiplus::SolidBrush dot(pulseOn_ ? COL_WANTED : tint(COL_WANTED, 110));
        // ...and it moves with them: the ? and the gear take 56 px on the right
        const float dotX = (float)cw - M - buttonsW, dotY = (float)scale(23);
        if (pulseOn_) {
            // the beat has a glow round it, which is what makes it read as
            // light rather than as a red full stop: faint rings that pile
            // up towards the dot, since one flat disc read as a dark fringe.
            // No wider than the gap to LIVE, which is a window of its own
            // and would cut it off.
            Gdiplus::SolidBrush glow(tint(COL_WANTED, 16));
            for (int k = 3; k >= 1; k--) {
                const float grow = scaleF(0.8f) * (float)k;
                g.FillEllipse(&glow, dotX - grow, dotY - grow, scaleF(7) + 2 * grow, scaleF(7) + 2 * grow);
            }
        }
        g.FillEllipse(&dot, dotX, dotY, scaleF(7), scaleF(7));
    }
    if (stripOnly) return;

    // The one setting the capture stands or falls with, where nobody can
    // miss it: a game in exclusive full screen hands Desktop Duplication -
    // and GDI - a black picture, and "it reads nothing" is all anyone sees.
    //
    // It comes down once the app has read a signature, though. At that point
    // the capture has demonstrably worked, and an instruction about a setting
    // the player has evidently got right is a strip of window nobody reads
    // any more. The space goes to the ship, which the rock view needs anyway.
    //
    // The notice as a callout where the context card stands until then: a
    // warm wash, an amber mark with the one thing to do beside it, and where
    // in the game's menus it is done.
    if (!everRead_) {
        Gdiplus::Font noteBold(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font noteFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font markGlyph(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        const float top = (float)scale(LY_CONTEXT);
        const float h = (float)scale(NOTICE_H);
        const Gdiplus::RectF notice(M - scaleF(6), top, (float)cw - 2 * M + scaleF(12), h);
        fillRoundRect(g, notice, scaleF(R_CONTROL), tint(COL_ACCENT, 22));
        strokeRoundRect(g, notice, scaleF(R_CONTROL), tint(COL_ACCENT, 110));
        const float disc = scaleF(18);
        const Gdiplus::RectF mark(notice.X + scaleF(12), top + (h - disc) / 2, disc, disc);
        g.FillEllipse(&accentBrush, mark);
        Gdiplus::StringFormat centred;
        centred.SetAlignment(Gdiplus::StringAlignmentCenter);
        centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::SolidBrush ink(COL_ACCENT_INK);
        g.DrawString(L"!", -1, &markGlyph, mark, &centred, &ink);
        const float words = mark.X + disc + scaleF(10);
        g.DrawString(tr(L"Star Citizen must run in Borderless Window mode"), -1, &noteBold,
                     Gdiplus::PointF(words, top + scaleF(3)), &accentBrush);
        g.DrawString(tr(L"Set in Options \u203A Graphics \u203A Window Mode - Capture stays black in Fullscreen"), -1,
                     &noteFont, Gdiplus::PointF(words, top + scaleF(18)), &dimBrush);
    }
}

void MinerGUI::setUpdateStatus(int state, const std::string& version, const std::string& note,
                               int percent) {
    if (state == updateState_ && percent == updatePercent_ && version == updateVersion_) return;
    updateState_ = state;
    updateVersion_ = version;
    updateNote_ = note;
    updatePercent_ = percent;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::setFabricatorFoot(const FabricatorFoot& foot) {
    if (foot == fabricatorFoot_) return;
    fabricatorFoot_ = foot;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

// The blueprints read last at the fabrication kiosk, over the foot's line: a
// row each, the latest on top and the brightest, the new ones named so. The
// foot grows up over the page's end for them, from `bottom` to the height
// returned.
float MinerGUI::drawKioskReads(Gdiplus::Graphics& g, int cw, float bottom) {
    const std::vector<FabricatorFoot::Read>& last = fabricatorFoot_.last;
    const float M = (float)scale(MARGIN), rowH = scaleF(18), pad = scaleF(6), markW = scaleF(48);
    const float top = bottom - rowH * (float)last.size() - 2 * pad;
    kioskReads_ = Gdiplus::RectF(0, top, (float)cw, bottom - top);
    Gdiplus::SolidBrush pageBrush(COL_BG), textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), accentBrush(COL_ACCENT);
    g.FillRectangle(&pageBrush, kioskReads_);
    // (the page fades out towards the list rather than being cut through a line of it)
    const Gdiplus::RectF fade(0, top - scaleF(36), (float)cw, scaleF(36));
    Gdiplus::LinearGradientBrush fadeBrush(Gdiplus::RectF(fade.X, fade.Y - 1, fade.Width, fade.Height + 2), tint(COL_BG, 0),
                                           COL_BG, Gdiplus::LinearGradientModeVertical);
    g.FillRectangle(&fadeBrush, fade);

    Gdiplus::Font nameFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::StringFormat cut, right;
    cut.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    cut.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    right.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    right.SetAlignment(Gdiplus::StringAlignmentFar);
    float y = top + pad;
    for (const FabricatorFoot::Read& read : last) {
        const Gdiplus::RectF row(M, y, (float)cw - 2 * M, rowH);
        g.DrawString(toW(CRAFT_BLUEPRINTS[read.blueprint].name).c_str(), -1, &nameFont,
                     Gdiplus::RectF(row.X, row.Y, row.Width - markW, rowH), &cut, &read == &last.front() ? &textBrush : &dimBrush);
        if (read.fresh) g.DrawString(tr(L"New"), -1, &markFont, row, &right, &accentBrush);
        y += rowH;
    }
    return top;
}

void MinerGUI::drawFooter(Gdiplus::Graphics& g, int cw, int ch) {
    // A phone's picture has no foot: all it holds works at the PC - the
    // backup, an update, the Datarunner's pictures, a plugin's page, the
    // tip jar. (The places the PC's clicks find stay as they are.)
    if (phonePainting_) return;
    Gdiplus::Font footerFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font strongFont(&markFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::SolidBrush textBrush(COL_TEXT);

    const float M = (float)scale(MARGIN);
    const float y = (float)ch - scaleF(24);
    float top = y - scaleF(8);
    kioskReads_ = Gdiplus::RectF();

    // What the left of the foot will say is settled first, because the
    // tip jar on the right gives way to it rather than being run into.
    std::wstring leftText = tr(L"Backup / restore data");
    Gdiplus::SolidBrush* leftBrush = &dimBrush;
    bool leftClickable = true;
    bool pluginNoteNow = false;
    const bool updateWaiting = updateWorthShowing();
    // The Datarunner's picture the line is about: that of the list being
    // read at a terminal, else one of the visit waiting where only one is -
    // with the rows of all its pictures, and the length of its list where
    // it is one BUY list
    struct DrPicture {
        int id = 0, rows = 0, length = 0;
    } beingRead, onlyOne;
    const int waiting = datarunnerWaiting();
    for (size_t i = 0; i < datarunner_.shots.size(); i++) {
        const Datarunner::Shot& shot = *datarunner_.shots[i];
        if (datarunner_.readingShot > 0 && shot.id == datarunner_.readingShot) {
            // its newest picture: the one a click opens, the rows of all of them
            beingRead.id = shot.id;
            beingRead.rows = (std::max)((int)shot.rows.size(), datarunner_.readingRows);
            beingRead.length = i < datarunner_.lengths.size() ? datarunner_.lengths[i] : 0;
        }
    }
    if (waiting == 1) {
        for (const std::vector<size_t>& visit : datarunnerVisits()) {
            const Datarunner::Shot* first = nullptr;
            bool oneList = true;
            int rows = 0;
            for (size_t i : visit) {
                const Datarunner::Shot& shot = *datarunner_.shots[i];
                if (shot.state == Datarunner::Shot::State::Sent || shot.state == Datarunner::Shot::State::Sending) continue;
                if (!first) {
                    first = &shot;
                    onlyOne.id = shot.id;
                    onlyOne.length = i < datarunner_.lengths.size() ? datarunner_.lengths[i] : 0;
                }
                oneList = oneList && shot.shop == first->shop && shot.side == first->side;
                rows += (int)shot.rows.size();
            }
            if (!first) continue;
            onlyOne.rows = rows;
            if (!oneList) onlyOne.length = 0;
        }
    }
    // A terminal being read comes first, before an update even: it is up
    // only while the player stands at it
    const bool reading = datarunner_.reading && (beingRead.rows > 0 || !backupOpen_);
    // ...none of it read, though, while as many pictures wait as are kept
    const bool paused = reading && datarunner_.full;
    // ...after an update, the Datarunner's pictures waiting to be checked
    const int screenshots = reading || updateWaiting ? 0 : waiting;
    datarunnerHitShot_ = reading && !paused ? beingRead.id : onlyOne.id;
    if (paused) {
        leftBrush = &accentBrush;
        leftText = datarunnerFootWords(true, waiting, beingRead.rows, beingRead.length, true);
    } else if (reading) {
        // its picture so far is a button; before a row, a line
        leftText = datarunnerFootWords(true, waiting, beingRead.rows, beingRead.length);
        if (beingRead.rows > 0) leftBrush = &accentBrush;
        else leftClickable = false;
    } else if (!fabricatorFoot_.words.empty() && !backupOpen_) {
        // the fabrication kiosk being read, and a few seconds after: up, like
        // a terminal, only while the player stands at it - a line, nothing
        // to press, and over it what was read last (a rock in view keeps the
        // page's end to itself)
        leftText = fabricatorFoot_.words;
        leftClickable = false;
        if (!fabricatorFoot_.last.empty() && !rockInView_) top = drawKioskReads(g, cw, top);
    } else if (screenshots > 0) {
        leftBrush = &accentBrush;
        leftText = datarunnerFootWords(false, screenshots, onlyOne.rows, onlyOne.length);
    } else if (updateWaiting) {
        leftBrush = &accentBrush;
        if (updateState_ == 3) {
            leftText = tr(L"Bedrock ") + toW(updateVersion_) + tr(L" available  ·  Click to download");
        } else if (updateState_ == 4) {
            leftText = tr(L"Downloading ") + toW(updateVersion_) + L"  ·  " +
                       std::to_wstring(updatePercent_) + L" %";
            leftBrush = &dimBrush;
            leftClickable = false;
        } else if (updateState_ == 5) {
            leftText = tr(L"Bedrock ") + toW(updateVersion_) +
                       tr(L" ready  ·  Click to install and restart");
        } else {
            leftText = tr(L"Update: ") + shownW(updateNote_);
            leftBrush = &faintBrush;
            leftClickable = false;
        }
    } else if (!datarunner_.note.empty() && !backupOpen_) {
        // a picture just read that showed no terminal: for a minute, so the
        // key press is not met with nothing at all
        leftText = shownW(datarunner_.note);
        leftClickable = false;
    } else if (pluginNoteShowing() && !backupOpen_) {
        // a plugin's word, for a minute: a click opens the plugin
        leftText = shownW(pluginNote_);
        pluginNoteNow = true;
    } else if (backupOpen_) {
        leftBrush = &textBrush;
    }
    hairline(g, M, top, (float)cw - M);
    Gdiplus::RectF leftW;
    g.MeasureString(leftText.c_str(), -1, &strongFont, Gdiplus::PointF(0, 0), &leftW);
    const float leftRight = M + leftW.Width + scaleF(18);

    // The tip jar, along the right of the foot. It is the one line in the
    // window that asks for anything, so it says what it is and stays out
    // of the way of whatever the left side is saying: when the left side
    // is an update sentence, the lead-in goes and the link stays, and if
    // even that will not fit, the update has the foot to itself.
    {
        const wchar_t* ask = tr(L"Support development:");
        const wchar_t* link = L"ko-fi.com/ravaxx";
        Gdiplus::RectF linkW, askW;
        g.MeasureString(link, -1, &footerFont, Gdiplus::PointF(0, 0), &linkW);
        g.MeasureString(ask, -1, &footerFont, Gdiplus::PointF(0, 0), &askW);
        const float linkX = (float)cw - M - linkW.Width;
        footerKofiHit_ = Gdiplus::RectF(0, 0, 0, 0);
        if (linkX - scaleF(12) >= leftRight) {
            if (linkX - askW.Width - scaleF(6) > leftRight + scaleF(12)) {
                g.DrawString(ask, -1, &footerFont,
                             Gdiplus::PointF(linkX - askW.Width - scaleF(6), y), &faintBrush);
            }
            footerKofiHit_ = Gdiplus::RectF(linkX - scaleF(4), y - scaleF(2),
                                            linkW.Width + scaleF(8), linkW.Height + scaleF(4));
            // underlined, because a line that opens a browser should look like
            // one - and brighter under the pointer, as a link is
            const bool linkHot = isHot(hoverMain_, footerKofiHit_);
            Gdiplus::SolidBrush linkBrush(linkHot ? COL_ACCENT_HI : COL_ACCENT);
            g.DrawString(link, -1, &footerFont, Gdiplus::PointF(linkX, y), &linkBrush);
            Gdiplus::Pen rule(linkHot ? COL_ACCENT_HI : tint(COL_ACCENT, 150), 1.0f);
            g.DrawLine(&rule, linkX, y + linkW.Height - scaleF(2),
                       linkX + linkW.Width - scaleF(2), y + linkW.Height - scaleF(2));
        }
    }

    // The left of the foot holds one thing at a time: the way to a backup,
    // except while an update is waiting, which needs the whole width for its
    // sentence. The backup button comes back once the update is done with.
    // Both at once push the update line into the tip jar, where it reads as
    // part of it.
    backupHit_ = Gdiplus::RectF(0, 0, 0, 0);
    updateHit_ = Gdiplus::RectF(0, 0, 0, 0);
    datarunnerHit_ = Gdiplus::RectF(0, 0, 0, 0);
    pluginNoteHit_ = Gdiplus::RectF(0, 0, 0, 0);
    {
        Gdiplus::RectF box(M, y - scaleF(3), leftW.Width + scaleF(18), scaleF(20));
        if (leftClickable) {
            // An update waiting is the one thing on the window asking to be
            // pressed, so it is the amber button - as are pictures waiting
            // for the player, and the one of a terminal being read; the
            // backup is an ordinary one, and the chosen kind while its card
            // is up
            const bool pictures = reading || screenshots > 0;
            const ButtonKind kind = updateWaiting || pictures      ? ButtonKind::Primary
                                    : backupOpen_ || pluginNoteNow ? ButtonKind::Selected
                                                                   : ButtonKind::Secondary;
            drawButton(g, box, leftText.c_str(), strongFont, kind, isHot(hoverMain_, box), scaleF(R_CONTROL));
            (pictures        ? datarunnerHit_
             : updateWaiting ? updateHit_
             : pluginNoteNow ? pluginNoteHit_
                             : backupHit_) = box;
        } else {
            // Nothing to press: a line, not a button
            g.DrawString(leftText.c_str(), -1, &strongFont, Gdiplus::PointF(M, y), leftBrush);
        }
    }

}

// An owner-drawn button: drawn into a picture first and put on the button
// in one go, as the windows themselves are painted (onPaint). Drawn straight
// onto its DC, the overlay's Rows came out with its face and without its
// word in pictures of it, 20 October 2026.
void MinerGUI::drawOwnerButton(const DRAWITEMSTRUCT* dis) {
    const int pw = dis->rcItem.right - dis->rcItem.left, ph = dis->rcItem.bottom - dis->rcItem.top;
    if (pw <= 0 || ph <= 0) return;
    HDC mem = CreateCompatibleDC(dis->hDC);
    HBITMAP picture = CreateCompatibleBitmap(dis->hDC, pw, ph);
    HGDIOBJ old = SelectObject(mem, picture);
    {
        Gdiplus::Graphics g(mem);
        prepareGraphics(g);
        paintOwnerButton(g, dis);
    }
    BitBlt(dis->hDC, dis->rcItem.left, dis->rcItem.top, pw, ph, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(picture);
    DeleteDC(mem);
}

void MinerGUI::paintOwnerButton(Gdiplus::Graphics& g, const DRAWITEMSTRUCT* dis, const wchar_t* words,
                                 float zoomAs) {
    // the overlay's buttons grow and shrink with it (overlayZoom_)
    const float zoom = zoomAs > 0.0f ? zoomAs : (overlayMode_ ? overlayZoom_ : 1.0f);
    if (zoom != 1.0f) g.ScaleTransform(zoom, zoom);

    const int id = (int)dis->CtlID;
    const bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    const float w = (float)(dis->rcItem.right - dis->rcItem.left) / zoom;
    const float h = (float)(dis->rcItem.bottom - dis->rcItem.top) / zoom;

    Gdiplus::SolidBrush underlay(COL_BG);
    g.FillRectangle(&underlay, 0.0f, 0.0f, w, h);

    // The same button every card draws (drawButton): a rounded surface and
    // a hairline, words in the semibold face. LIVE says it is on in green.
    // Its words at any length: a translation may be longer than the English
    std::wstring buttonWords;
    if (words) {
        buttonWords = words;
    } else {
        buttonWords.resize((size_t)(std::max)(0, GetWindowTextLengthW(dis->hwndItem)) + 1);
        buttonWords.resize((size_t)(std::max)(0, GetWindowTextW(dis->hwndItem, buttonWords.data(), (int)buttonWords.size())));
    }
    // the overlay's switch says the way it is, whatever its text was last set to
    if (id == ID_BTN_ORE_ROWS) buttonWords = overlayOreRows_ ? tr(L"Rows") : tr(L"Line");
    // ...and the gear's name is for a screen reader: the gear says it here,
    // and the jigsaw piece the plugins'
    if (id == ID_BTN_SETTINGS || id == ID_BTN_PLUGINS) buttonWords.clear();
    const wchar_t* label = buttonWords.c_str();
    Gdiplus::Font font(&markFamily(), fontPixelsAtZoom(scaleF(Type::BODY), zoom), Gdiplus::FontStyleRegular,
                       Gdiplus::UnitPixel);
    const Gdiplus::RectF face(0.5f, 0.5f, w - 1.0f, h - 1.0f);
    const float radius = scaleF(R_CONTROL);
    if (id == ID_BTN_LIVEMODE && liveModeActive_) {
        fillRoundRect(g, face, radius, tint(COL_GREEN, pressed ? 48 : 34));
        strokeRoundRect(g, face, radius, tint(COL_GREEN, 170));
        Gdiplus::StringFormat centred;
        centred.SetAlignment(Gdiplus::StringAlignmentCenter);
        centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::SolidBrush ink(COL_GREEN);
        g.DrawString(label, -1, &font, face, &centred, &ink);
        return;
    }
    const bool on = (id == ID_BTN_AUTO_REGION && regionAuto_);
    drawButton(g, face, label, font, on ? ButtonKind::Selected : ButtonKind::Secondary, pressed, radius);
    // The settings' button: a gear on it rather than a word, in the ink a
    // word would have - amber while the settings are open
    if (id == ID_BTN_SETTINGS) {
        const Gdiplus::Color ink = settingsVisible_ ? COL_ACCENT : (pressed ? COL_TEXT : tint(COL_TEXT, 215));
        drawGear(g, w / 2.0f, h / 2.0f, scaleF(7.0f), ink);
        return;
    }
    if (id == ID_BTN_PLUGINS) {
        const Gdiplus::Color ink = pluginsVisible_ || pluginPage_ ? COL_ACCENT : (pressed ? COL_TEXT : tint(COL_TEXT, 215));
        drawPuzzle(g, w / 2.0f, h / 2.0f, scaleF(10.0f), ink);
        return;
    }
    // The work orders that are done, waiting at their refinery: a green
    // badge with their number at the button's right end
    if (id == ID_BTN_REFINERY) {
        const int done = refineryDoneCount();
        if (done > 0) {
            Gdiplus::Font badgeFont(&numeralFamily(), fontPixelsAtZoom(scaleF(Type::MICRO), zoom),
                                    Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            const std::wstring n = std::to_wstring(done);
            Gdiplus::RectF m;
            g.MeasureString(n.c_str(), -1, &badgeFont, Gdiplus::PointF(0, 0), &m);
            const float bh = scaleF(16), bw = (std::max)(bh, m.Width + scaleF(4));
            const Gdiplus::RectF badge(w - scaleF(9) - bw, std::round((h - bh) / 2), bw, bh);
            fillRoundRect(g, badge, bh / 2, COL_GREEN);
            // The numeral centred by its own outline: centred as a line of text,
            // the room the line keeps under it for descenders lifts it - a "2"
            // stands two pixels high in its circle.
            Gdiplus::GraphicsPath numeral;
            numeral.AddString(n.c_str(), -1, &numeralFamily(), Gdiplus::FontStyleBold, scaleF(Type::MICRO),
                              Gdiplus::PointF(0, 0),
                              nullptr);
            Gdiplus::RectF outline;
            numeral.GetBounds(&outline);
            Gdiplus::Matrix into;
            into.Translate(badge.X + (badge.Width - outline.Width) / 2 - outline.X,
                           badge.Y + (badge.Height - outline.Height) / 2 - outline.Y);
            numeral.Transform(&into);
            Gdiplus::SolidBrush ink(inkOn(COL_GREEN));
            g.FillPath(&ink, &numeral);
        }
    }
}

}  // namespace SCMiner
