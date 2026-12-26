// The update news window and 3.0's tour in it: the pages, the live rock
// view demo, the pictures and the window's messages - and Bedrock explained,
// a tour of its own in the same frame.
#include "Cockpit.h"
#include "TypedLine.h"
#include "Lang.h"

#include <array>

namespace SCMiner {
namespace K = cockpit;

// The window's panels, px at 100 % (sheets whatsnew_news_cockpit, tour_explained_cockpit)
namespace {

constexpr float PICTURE_PAD = 14.0f;     // a picture panel's edge to what stands in it, as the pane before it
constexpr float CAPTION_BAND = 32.0f;    // ...its caption under a rule at its foot

// The tour's and Bedrock explained's page, px at 100 %
constexpr float COLUMN_X = 16.0f, COLUMN_W = 454.0f;   // the words' panels
constexpr float TEXT_X = 32.0f, TEXT_W = 420.0f;       // ...their text: the width its lines broke at before
constexpr float PANELS_TOP = 74.0f;                    // the first panel, under the page's title
constexpr float PANELS_APART = 12.0f;
constexpr float PANEL_END = 10.0f;                     // under a panel's last thing
constexpr float PICTURE_X = 486.0f, PICTURE_W = 536.0f;   // the picture's panel, and the widest a picture is in it
constexpr float FOOT_MID = 47.0f;                      // Back and Next, above the window's foot
constexpr float STATE_ROW = 20.0f;                     // a channel's row

// The band of a text page's panel, its sentence as written (the kit's panel_head is one line of capitals): the
// icon, the sentence in as many rows as it needs, the rule. Gives back the band's height
float drawProseHead(Gdiplus::Graphics& g, float s, float x, float y, float w, const K::Sign& sign,
                    const std::wstring& words, const Gdiplus::Font& font, bool paint) {
    const float wordsX = x + (K::PANEL_PAD + 22) * s;
    const std::vector<std::wstring> rows = fittedRows(fitLines(g, words, font, x + w - K::PANEL_PAD * s - wordsX));
    const float band = (K::HEAD_H + 22 * (float)(rows.size() - 1)) * s;
    if (!paint) return band;
    if (sign.which == K::Icon::Discord) {
        K::discordMark(g, x + (K::PANEL_PAD - 1) * s, y + 8 * s, 16 * s);
    } else {
        K::icon(g, s, sign, x + K::PANEL_PAD * s, y + 9 * s, COL_ACCENT);
    }
    Gdiplus::SolidBrush ink(COL_TEXT);
    for (size_t i = 0; i < rows.size(); i++) {
        drawOnBaseline(g, rows[i], font, ink, wordsX, y + (22 + 22 * (float)i) * s);
    }
    K::rowRule(g, s, x, y + band, w);
    return band;
}

// A button with nothing to do yet, on a panel or the page: its word alone, faint
void drawOffWord(Gdiplus::Graphics& g, float s, float middle, float mid, const std::wstring& word) {
    K::text(g, s, middle, mid + 4 * s, word, K::Style::Button, COL_TEXT_FAINT, K::Align::Centre);
}

// A picture's panel, its caption under a rule at its foot where it has one; gives back where the picture's room ends
float drawPicturePanel(Gdiplus::Graphics& g, float s, const Gdiplus::RectF& panel, const std::wstring& caption) {
    K::panel(g, s, panel.X, panel.Y, panel.Width, panel.Height);
    if (caption.empty()) return panel.GetBottom() - PICTURE_PAD * s;
    const float rule = panel.GetBottom() - CAPTION_BAND * s;
    K::rowRule(g, s, panel.X, rule, panel.Width);
    K::text(g, s, panel.X + K::PANEL_PAD * s, rule + 20 * s, caption, K::Style::Small, COL_TEXT_FAINT);
    return rule - 12 * s;
}

}  // namespace

// ---------------------------------------------------------------------------
// The update news: a window of its own, once, after the update. The rock
// view changes what the window is FOR, and a card that scrolls would bury
// it. The words on the left; on the right the rock view itself, drawn live
// with an example rather than a picture of it, so it shows what this build
// draws.
// ---------------------------------------------------------------------------
bool MinerGUI::createNews() {
    if (news_) return true;
    // no taller than the screen the main window is on (ToolWindows.cpp)
    const SIZE size = toolWindowSize(TOOL_STYLE, NEWS_WIDTH, NEWS_HEIGHT, 0, workAreaOf(hwnd_));
    news_ = CreateWindowExW(0, L"BedrockNews", tr(L"Bedrock 2.5"), TOOL_STYLE, CW_USEDEFAULT, CW_USEDEFAULT,
                            size.cx, size.cy, hwnd_, nullptr, hInstance_, nullptr);
    if (!news_) {
        std::cerr << "[GUI] news window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(news_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    addToolPage(news_, NEWS_WIDTH, NEWS_HEIGHT);
    return true;
}

void MinerGUI::showNews() { openNews(false); }

void MinerGUI::showThanks() { openNews(true); }

void MinerGUI::openNews(bool thanks, bool tour, bool explained) {
    if (!news_ && !createNews()) return;
    newsVisible_ = true;
    newsThanks_ = thanks;
    newsTour_ = tour || explained;
    newsExplained_ = explained;
    newsPage_ = 0;   // the newest first
    tourPage_ = 0;
    SetWindowTextW(news_, explained ? tr(L"Bedrock explained")
                          : tour    ? tr(L"Bedrock 3.1")
                          : thanks  ? L"Bedrock " BEDROCK_VERSION_W
                                    : tr(L"Bedrock 2.5"));
    if (headless_) {
        SetWindowPos(news_, HWND_BOTTOM, -32000, -30000, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    } else {
        // in the middle of the screen the main window is on, no taller than it
        MONITORINFO mi = {sizeof(mi)};
        if (GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi)) {
            const SIZE size = fittedToolSize(news_, mi.rcWork);
            const int w = size.cx, h = size.cy;
            const int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
            const int y = mi.rcWork.top + (std::max)(0, (int)((mi.rcWork.bottom - mi.rcWork.top) - h) / 2);
            SetWindowPos(news_, nullptr, x, y, w, h, SWP_NOZORDER);
        }
    }
    ShowWindow(news_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
    if (!headless_) SetForegroundWindow(news_);
    InvalidateRect(news_, nullptr, TRUE);
}

void MinerGUI::showNewsForShot() { showNews(); }

void MinerGUI::showThanksForShot() { showThanks(); }

void MinerGUI::newsPageForShot(int page) {
    newsPage_ = page;
    if (news_) InvalidateRect(news_, nullptr, TRUE);
}

// The 2.5 page's picture - a screenshot of a contract in the mobiGlas,
// carried in the exe as NEWS_2_5 - decoded once
Gdiplus::Bitmap* MinerGUI::newsPicture() { return carriedPicture("NEWS_2_5", newsShot_); }

// A picture the exe carries, decoded once. OpenCV decodes the JPEG or PNG
// and its rows are copied into a bitmap: the same on Windows and under the
// Linux build's GDI+ shim, which has no COM stream to hand GDI+ a picture in
// memory (<objbase.h> is not available there). A PNG's clear parts stay
// clear (the phone's corners), premultiplied as the bitmap wants them.
Gdiplus::Bitmap* MinerGUI::carriedPicture(const char* name, std::unique_ptr<Gdiplus::Bitmap>& kept) {
    if (kept) return kept.get();
    const unsigned char* data = nullptr;
    size_t size = 0;
    if (!embeddedResource(name, &data, &size) || !data || size == 0) return nullptr;
    const cv::Mat read = cv::imdecode(cv::Mat(1, (int)size, CV_8UC1, const_cast<unsigned char*>(data)),
                                      cv::IMREAD_UNCHANGED);
    if (read.empty() || read.depth() != CV_8U) return nullptr;
    cv::Mat bgra;
    if (read.channels() == 4) {
        bgra = read.clone();
        for (int y = 0; y < bgra.rows; y++) {
            cv::Vec4b* row = bgra.ptr<cv::Vec4b>(y);
            for (int x = 0; x < bgra.cols; x++) {
                for (int c = 0; c < 3; c++) row[x][c] = (uchar)((row[x][c] * row[x][3] + 127) / 255);
            }
        }
    } else if (read.channels() == 3) {
        cv::cvtColor(read, bgra, cv::COLOR_BGR2BGRA);   // opaque, so plain and premultiplied are one
    } else if (read.channels() == 1) {
        cv::cvtColor(read, bgra, cv::COLOR_GRAY2BGRA);
    } else {
        return nullptr;
    }
    auto picture = std::make_unique<Gdiplus::Bitmap>(bgra.cols, bgra.rows, PixelFormat32bppPARGB);
    Gdiplus::Rect all(0, 0, bgra.cols, bgra.rows);
    Gdiplus::BitmapData bits;
    if (picture->LockBits(&all, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB, &bits) != Gdiplus::Ok) {
        return nullptr;
    }
    for (int y = 0; y < bgra.rows; y++) {
        std::memcpy(static_cast<BYTE*>(bits.Scan0) + (ptrdiff_t)y * bits.Stride, bgra.ptr(y),
                    (size_t)bgra.cols * 4);
    }
    picture->UnlockBits(&bits);
    kept = std::move(picture);
    return kept.get();
}

// UEX's "Powered by UEX" lettering, carried in the exe as UEX_POWERED -
// white on clear, the badge's black plate taken out - and made the height it
// is drawn at with OpenCV's area filter: drawn eight times too big, GDI+ and
// the Linux build's painter would both blur or alias it. Its alpha is kept,
// premultiplied as the bitmap wants it, and faded on the way in: it credits
// the prices, it is not the window's title.
Gdiplus::Bitmap* MinerGUI::uexBadge(int height) {
    if (uexBadge_ && uexBadgeHeight_ == height) return uexBadge_.get();
    constexpr float FADE = 0.6f;
    const unsigned char* data = nullptr;
    size_t size = 0;
    if (height < 4 || !embeddedResource("UEX_POWERED", &data, &size) || !data || size == 0) return nullptr;
    cv::Mat badge = cv::imdecode(cv::Mat(1, (int)size, CV_8UC1, const_cast<unsigned char*>(data)),
                                 cv::IMREAD_UNCHANGED);
    if (badge.empty() || badge.type() != CV_8UC4) return nullptr;
    // premultiplied before the filter, so nothing of the clear ground's
    // colour is dragged into the letters' edges
    for (int y = 0; y < badge.rows; y++) {
        cv::Vec4b* row = badge.ptr<cv::Vec4b>(y);
        for (int x = 0; x < badge.cols; x++) {
            for (int c = 0; c < 3; c++) row[x][c] = (uchar)((row[x][c] * row[x][3] + 127) / 255);
        }
    }
    const int width = (int)std::lround((double)height * badge.cols / badge.rows);
    cv::Mat sized;
    cv::resize(badge, sized, cv::Size(width, height), 0, 0, cv::INTER_AREA);
    auto picture = std::make_unique<Gdiplus::Bitmap>(width, height, PixelFormat32bppPARGB);
    Gdiplus::Rect all(0, 0, width, height);
    Gdiplus::BitmapData bits;
    if (picture->LockBits(&all, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB, &bits) != Gdiplus::Ok) {
        return nullptr;
    }
    for (int y = 0; y < height; y++) {
        const uchar* from = sized.ptr<uchar>(y);
        BYTE* to = static_cast<BYTE*>(bits.Scan0) + (ptrdiff_t)y * bits.Stride;
        // premultiplied: the fade is every channel alike
        for (int i = 0; i < width * 4; i++) to[i] = (BYTE)std::lround(from[i] * FADE);
    }
    picture->UnlockBits(&bits);
    uexBadge_ = std::move(picture);
    uexBadgeHeight_ = height;
    return uexBadge_.get();
}

void MinerGUI::hideNewsForShot() {
    if (!news_) return;
    newsVisible_ = false;
    newsThanks_ = false;   // put away for the picture, without the card after it
    ShowWindow(news_, SW_HIDE);
}

// The news window put away, however it was closed - and after 2.6.7's
// thank-you the "what's new" card: the thank-you is not the release notes,
// and what changed is still to be said
void MinerGUI::closeNews() {
    newsVisible_ = false;
    if (news_) ShowWindow(news_, SW_HIDE);
    if (newsThanks_) {
        newsThanks_ = false;
        showWhatsNew();
    }
}

void MinerGUI::paintNewsTo(HDC hdc) {
    if (news_) paintNews(hdc);
}

// The rock view with an example in it: a MOLE fitted the way one gets
// fitted, twelve metres from a tin rock whose figures are real - they are
// the ones off the scan panel in tests/scanpanel. 3.0's example is the ship
// that picture was taken from, a Prospector with its Helix I and the two
// modules it had on, and the rock ROCK_DEMO_DISTANCE off: past the 15 m the
// Helix I reaches with all its power, short of the 45 m where it reaches
// nothing. The window's own state is put aside while it draws and put back
// after; nothing is saved.
void MinerGUI::drawRockDemo(Gdiplus::Graphics& g, float x, float y, int width, int example, float bottom) {
    struct Kept {
        RockStats rock;
        MiningLoadout loadout;
        std::vector<MiningLoadout> heads;
        std::vector<char> firing;
        const MiningGadget* gadget;
        const MiningShip* ship;
        int headShown;
    } kept{rock_, loadout_, heads_, firing_, fittedGadget_, ship_, headShown_};

    MiningLoadout fit;
    fit.laser = laserById("thcn_helix_s1");
    fit.modules = {moduleById("passive_focus_mk3"), moduleById("passive_rieger_mk3")};
    if (example == 1) {
        ship_ = shipById("prospector");
        heads_ = {fit};
    } else {
        MiningLoadout wide;
        wide.laser = laserById("shin_hofstede_s2");
        MiningLoadout hard;
        hard.laser = laserById("thcn_helix_s2");
        hard.modules = {moduleById("active_surge")};
        ship_ = shipById("mole");
        heads_ = {fit, wide, hard};
    }
    firing_.assign(heads_.size(), 1);
    headShown_ = 0;
    loadout_ = fit;
    fittedGadget_ = nullptr;
    RockStats rock;
    rock.ore = "TIN (ORE)";
    rock.mass = 22593;
    rock.resistance = 0;
    rock.instability = 3.52f;
    rock.scu = 30.21f;
    rock.distance = example == 1 ? ROCK_DEMO_DISTANCE : 12.0f;
    rock_ = rock;
    // ...and without the parts of whatever rock the window has in view
    const RockContents keptContents = rockContents_;
    rockContents_ = RockContents();

    const Gdiplus::GraphicsState state = g.Save();
    // down to `bottom` where one is given (the tour's pane ends above its
    // buttons), else as far as the view runs
    g.SetClip(Gdiplus::RectF(x, y, (float)width, bottom > y ? bottom - y : 4000.0f));
    // the view draws itself where it sits in the main window; moved so the
    // card's top lands at y
    const float top = (float)scale(LY_SIGCARD) + belowContext();
    g.TranslateTransform(x, y - top);
    drawRockCard(g, width);
    const int below = drawRockOutput(g, width, scale(LY_RESULTS) + belowContext());
    drawRockAdvice(g, width, below);
    g.Restore(state);

    rock_ = kept.rock;
    rockContents_ = keptContents;
    loadout_ = kept.loadout;
    heads_ = kept.heads;
    firing_ = kept.firing;
    fittedGadget_ = kept.gadget;
    ship_ = kept.ship;
    headShown_ = kept.headShown;
    // the rows drawn here are not switches; the main window's own hit rects
    // come back with its next paint
    rockHeadHits_.clear();
    rockGadgetHits_.clear();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::paintNews(HDC hdc) {
    if (newsTour_) {
        paintTour(hdc);
        return;
    }
    const PageView paged = pageView(news_);
    const int cw = paged.width, ch = paged.pageH;
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        // Smoothed like the main window: the rock view drawn on the right
        // is the main window's own, rounded corners and all
        prepareGraphics(g);
        Gdiplus::SolidBrush bg(COL_BG);
        g.FillRectangle(&bg, 0, 0, cw, ch);

        Gdiplus::Font titleFont(&markFamily(), fontPixels(scaleF(30)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font subFont(&textFamily(), fontPixels(scaleF(13)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font leadFont(&textFamily(), fontPixels(scaleF(13)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font bodyFont(&textFamily(), fontPixels(scaleF(12)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font smallFont(&textFamily(), fontPixels(scaleF(10)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font buttonFont(&markFamily(), fontPixels(scaleF(12)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush textBrush(COL_TEXT);
        Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
        Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
        Gdiplus::SolidBrush accentBrush(COL_ACCENT);
        Gdiplus::StringFormat leftMid;
        leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

        // the words, on the left
        const float M = scaleF(30);
        const float textW = scaleF(newsThanks_ ? 490 : newsPage_ == 0 ? 400 : 420);
        float y = scaleF(24);
        const auto para = [&](const std::wstring& text, const Gdiplus::Font& font, Gdiplus::Brush& brush,
                              float after) {
            const Gdiplus::RectF box(M, y, textW, 3000.0f);
            Gdiplus::RectF measured;
            g.MeasureString(text.c_str(), -1, &font, box, &measured);
            g.DrawString(text.c_str(), -1, &font, box, nullptr, &brush);
            y += measured.Height + scaleF(after);
        };

        // The way out and the way between the pages, in the same place on
        // both - worked out first, because what stands on the right runs
        // down to them. A tab for each release, the newest first, the one on
        // show selected; the arrow keys turn the page as well.
        const float px = scaleF(1.0f);
        const float bh = scaleF(34);   // the thank-you's button, and its caption's line
        if (newsThanks_) {
            // 2.6.7's thank-you is one page, and the way on is to what's new
            newsButton_ = Gdiplus::RectF(M, (float)ch - scaleF(30) - bh, scaleF(150), bh);
            drawButton(g, newsButton_, tr(L"See what\u2019s new"), buttonFont, ButtonKind::Primary, false,
                       scaleF(R_CONTROL));
            newsTabs_[0] = newsTabs_[1] = Gdiplus::RectF();
        } else {
            // (No hover is followed in this window, so the buttons never light.)
            const float mid = (float)ch - scaleF(42);
            newsButton_ = K::primaryButton(g, px, scaleF(134), mid, tr(L"OK"), {.w = scaleF(110)});
            const K::SegmentPlaces tabs =
                K::segmented(g, px, scaleF(146), mid, {L"2.5", L"2.0"}, {.on = {newsPage_}});
            for (int i = 0; i < 2; i++) newsTabs_[i] = tabs.segments[(size_t)i];
            K::text(g, px, tabs.box.GetRight() + scaleF(14), mid + scaleF(4), tr(L"Esc to close"), K::Style::Small,
                    COL_TEXT_FAINT);
        }

        // Paragraphs of a panel: their text at x 36, measured first, because the panel lies under them
        struct Para {
            const wchar_t* text;
            const Gdiplus::Font* font;
            Gdiplus::Brush* brush;
            float after;
        };
        const auto heightOf = [&](const Para& one) {
            Gdiplus::RectF measured;
            g.MeasureString(one.text, -1, one.font, Gdiplus::RectF(0, 0, textW, 3000.0f), &measured);
            return measured.Height;
        };
        const auto paras = [&](const std::vector<Para>& list, float top) {
            for (const Para& one : list) {
                const Gdiplus::RectF box(scaleF(36) - lineLead(*one.font), top, textW, 3000.0f);
                g.DrawString(one.text, -1, one.font, box, nullptr, one.brush);
                top += heightOf(one) + scaleF(one.after);
            }
        };
        const auto heightOfAll = [&](const std::vector<Para>& list) {
            float all = 0;
            for (const Para& one : list) all += heightOf(one) + (&one == &list.back() ? 0.0f : scaleF(one.after));
            return all;
        };

        if (newsThanks_) {
            // 2.6.7: thank you, to everyone using Bedrock - a letter rather
            // than a list. On the right what it is about: the installs that
            // checked for an update in a week, mid-September (49 and 47) and
            // in the week before this release (104), by the site's own count.
            // A letter, to be read at leisure: a size up from the other pages
            Gdiplus::Font letterTitle(&markFamily(), fontPixels(scaleF(36)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::Font letterLead(&textFamily(), fontPixels(scaleF(16)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::Font letterFont(&textFamily(), fontPixels(scaleF(14)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            g.DrawString(tr(L"Thank you!"), -1, &letterTitle, Gdiplus::PointF(M - scaleF(2), y), &textBrush);
            y += scaleF(54);
            para(fill(tr(L"Bedrock {0}  \u00B7  A message before the release notes"), {BEDROCK_VERSION_W}), subFont, faintBrush,
                 22);
            para(tr(L"More and more of you are using Bedrock."), letterLead, textBrush, 12);
            para(tr(L"In mid-September, about 50 of you used it in a week. Last week it was more than 100. That "
                 L"means a lot to me \u2013 thank you for giving Bedrock a place next to your game."),
                 letterFont, dimBrush, 18);
            para(tr(L"Thank you for every bug report, screenshot and idea you\u2019ve sent. A lot of what gets "
                 L"better in an update starts with one of them. This time it was andydsm\u2019s screenshots "
                 L"from the MOLE\u2019s turrets: small rocks there now show their SCU too."),
                 letterFont, dimBrush, 18);
            para(tr(L"And to everyone who shares refinery workloads: thank you as well. Every reading you share "
                 L"helps another player find a refinery that isn\u2019t busy."),
                 letterFont, dimBrush, 18);
            para(tr(L"Bedrock is free, and it stays free. If something reads wrong, please keep telling me "
                 L"\u2013 Ctrl+Alt+S in the game saves a snapshot of what Bedrock saw, and that\u2019s what "
                 L"makes it fixable."),
                 letterFont, dimBrush, 18);
            para(tr(L"Good luck with the rocks, and see you out there!"), letterFont, dimBrush, 14);
            para(tr(L"\u2013 Ravaxx"), letterLead, textBrush, 0);

            // Then and now, on a pane of glass like the other pages' pictures:
            // the figures standing on one line, the words under each, and
            // what the figures say along the bottom, level with the button
            const float top = scaleF(32);
            const float roomLeft = M + textW + scaleF(36);
            const Gdiplus::RectF pane(roomLeft, top, (float)cw - scaleF(30) - roomLeft,
                                      newsButton_.GetBottom() - top);
            refplanGlassPane(g, pane, scaleF(R_CARD), scaleF(14), COL_BG);
            Gdiplus::Font thenFont(&markFamily(), fontPixels(scaleF(56)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::Font nowFont(&markFamily(), fontPixels(scaleF(104)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::Font arrowFont(&textFamily(), fontPixels(scaleF(34)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::Font oneFont(&markFamily(), fontPixels(scaleF(20)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            // drawn at y, a line of a face stands on y + its ascent
            const auto ascent = [](const Gdiplus::Font& font, const Gdiplus::FontFamily& family) {
                return font.GetSize() * (float)family.GetCellAscent(Gdiplus::FontStyleRegular) /
                       (float)family.GetEmHeight(Gdiplus::FontStyleRegular);
            };
            Gdiplus::RectF thenW, arrowW, nowW;
            g.MeasureString(L"50", -1, &thenFont, Gdiplus::PointF(0, 0), &thenW);
            g.MeasureString(L"\u2192", -1, &arrowFont, Gdiplus::PointF(0, 0), &arrowW);
            g.MeasureString(L"100+", -1, &nowFont, Gdiplus::PointF(0, 0), &nowW);
            const float apart = scaleF(14);
            const float thenX = pane.X + (pane.Width - (thenW.Width + arrowW.Width + nowW.Width + 2 * apart)) / 2.0f;
            const float arrowX = thenX + thenW.Width + apart;
            const float nowX = arrowX + arrowW.Width + apart;
            // the figures, their words and the line under them, in the middle
            // of the pane above its caption - numerals are about seven tenths
            // of their face's size tall
            const float numeralH = scaleF(104) * 0.72f;
            const float groupH = numeralH + scaleF(16 + 20 + 44 + 28);
            const float baseline = pane.Y + (newsButton_.Y - pane.Y - groupH) / 2.0f + numeralH;
            g.DrawString(L"50", -1, &thenFont, Gdiplus::PointF(thenX, baseline - ascent(thenFont, markFamily())),
                         &dimBrush);
            const float thenMiddle = baseline - scaleF(56) * 0.36f;
            g.DrawString(L"\u2192", -1, &arrowFont, Gdiplus::PointF(arrowX, thenMiddle - arrowW.Height / 2.0f),
                         &faintBrush);
            g.DrawString(L"100+", -1, &nowFont, Gdiplus::PointF(nowX, baseline - ascent(nowFont, markFamily())),
                         &accentBrush);
            Gdiplus::StringFormat centredTop;
            centredTop.SetAlignment(Gdiplus::StringAlignmentCenter);
            const float wordsY = baseline + scaleF(16);
            const auto under = [&](const wchar_t* words, float centre, Gdiplus::Brush& brush) {
                g.DrawString(words, -1, &subFont, Gdiplus::RectF(centre - scaleF(110), wordsY, scaleF(220), scaleF(20)),
                             &centredTop, &brush);
            };
            under(tr(L"One week, mid-September"), thenX + thenW.Width / 2.0f, faintBrush);
            under(tr(L"Last week"), nowX + nowW.Width / 2.0f, dimBrush);
            g.DrawString(tr(L"Thank you for being one of them."), -1, &oneFont,
                         Gdiplus::RectF(pane.X, wordsY + scaleF(20 + 44), pane.Width, scaleF(28)), &centredTop,
                         &textBrush);
            g.DrawString(tr(L"Installations checking for updates per week"), -1, &smallFont,
                         Gdiplus::RectF(pane.X + scaleF(16), newsButton_.Y, pane.Width - scaleF(32), bh), &leftMid,
                         &faintBrush);
        } else if (newsPage_ == 0) {
            // 2.5: Bedrock in the game's own contract texts. A language pack
            // of one's own stays in use, with Bedrock's texts in it.
            {
                const Gdiplus::PointF at(M - scaleF(2), y);
                g.DrawString(L"Bedrock", -1, &titleFont, at, &textBrush);
                Gdiplus::RectF name;
                g.MeasureString(L"Bedrock", -1, &titleFont, at, &name);
                g.DrawString(L"2.5", -1, &titleFont, Gdiplus::PointF(at.X + name.Width, y), &accentBrush);
            }
            const std::vector<Para> text = {
                {tr(L"Tick \u201CShow them in the game\u2019s contracts\u201D at the top of the Blueprints "
                    L"window. From the next game start, contracts that pay out blueprints "
                    L"show [BP] in their title, and the description lists every blueprint "
                    L"they can award. Blueprints you do not own yet are shown in blue."),
                 &bodyFont, &dimBrush, 16},
                {tr(L"How it works: Star Citizen reads its texts from a language file at startup. Bedrock "
                    L"writes that file - the game\u2019s own English text from your game files, with "
                    L"only these lists added - and updates it whenever you receive a new blueprint."),
                 &bodyFont, &dimBrush, 16},
                {tr(L"Other language packs stay in use, translations too. In an English pack, contracts with "
                    L"Bedrock\u2019s marks show Bedrock\u2019s text; a translation keeps its own, with the marks added. "
                    L"The original is saved beside it as global.ini.before-bedrock and comes back when you untick the "
                    L"box."),
                 &bodyFont, &dimBrush, 16},
                {tr(L"Bedrock also has a new look: every window has been redesigned with cards and frosted glass."),
                 &bodyFont, &dimBrush, 16},
            };
            const float wordsTop = scaleF(78);
            K::panel(g, px, scaleF(24), wordsTop, scaleF(432),
                     scaleF(K::HEAD_H + 13) + heightOfAll(text) + scaleF(14));
            const K::Head head = K::panelHead(g, px, scaleF(24), wordsTop, scaleF(432), K::Icon::Document,
                                              tr(L"Your blueprints in the game\u2019s contracts."), {.keepCase = true});
            paras(text, head.content + scaleF(12));

            // What it looks like where it is read: a picture of a contract in the
            // mobiGlas, in a panel that says what it shows in its head, as large
            // as the room beside the words allows.
            if (Gdiplus::Bitmap* shot = newsPicture()) {
                const Gdiplus::RectF panel(scaleF(466), scaleF(32), (float)cw - scaleF(30 + 466),
                                           (float)ch - scaleF(30 + 32));
                K::panel(g, px, panel.X, panel.Y, panel.Width, panel.Height);
                const float top = K::panelHead(g, px, panel.X, panel.Y, panel.Width, K::Icon::Image,
                                               tr(L"In game: blueprints in blue are not owned yet."),
                                               {.keepCase = true})
                                      .content +
                                  scaleF(12);
                const float maxW = panel.Width - scaleF(2 * PICTURE_PAD);
                const float maxH = panel.GetBottom() - scaleF(13) - top;
                const float k = (std::min)(maxW / (float)shot->GetWidth(), maxH / (float)shot->GetHeight());
                const float w = (float)shot->GetWidth() * k, h = (float)shot->GetHeight() * k;
                g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                g.DrawImage(shot, Gdiplus::RectF(panel.X + (panel.Width - w) / 2.0f, top, w, h));
            }
        } else {
            // 2.0. The name in the ink of every title, the number that is the news
            // in amber. The measured width carries the padding of both ends, which
            // leaves about a space between the two.
            {
                const Gdiplus::PointF at(M - scaleF(2), y);
                g.DrawString(L"Bedrock", -1, &titleFont, at, &textBrush);
                Gdiplus::RectF name;
                g.MeasureString(L"Bedrock", -1, &titleFont, at, &name);
                g.DrawString(L"2.0", -1, &titleFont, Gdiplus::PointF(at.X + name.Width, y), &accentBrush);
            }
            const std::vector<Para> text = {
                {tr(L"A major update, so a larger window for the release notes."),
                 &subFont, &dimBrush, 18},
                {tr(L"Scanning is faster and more stable. The search for signature markers does "
                    L"the same work in a fifth of the time, so a scan takes about half as long "
                    L"as before. Readings are now verified: a signature must be read identically "
                    L"several times before it counts, and a rock's figures are read by two independent "
                    L"readers and only shown once they are stable over several scans."),
                 &bodyFont, &dimBrush, 16},
                {tr(L"The main addition: scan a rock, and Bedrock tells you whether it can be broken."),
                 &leadFont, &textBrush, 6},
                {tr(L"Solo or with a crew, with which laser head, at what laser power, whether a gadget "
                    L"is required or recommended, and what would break it if nothing on board can. The "
                    L"window switches to the rock automatically while the scan panel is open, and back "
                    L"to the signatures when it closes. The compact overlay shows the same result."),
                 &bodyFont, &dimBrush, 16},
                {tr(L"Set up your ship under EDIT SHIP first: its laser heads, their modules and the crafted "
                    L"bonus shown on the item. The result is only as accurate as the loadout data."),
                 &bodyFont, &dimBrush, 16},
                {tr(L"The calculation is calibrated against real rocks and comes close to the game. It "
                    L"is not perfect yet: treat the laser power as a starting point, not a guarantee."),
                 &bodyFont, &dimBrush, 16},
                {tr(L"Known issue: rock detection can take a moment, sometimes longer. "
                    L"A fix without cost to scanning speed is in progress."),
                 &bodyFont, &dimBrush, 16},
            };
            const float wordsTop = scaleF(74);
            K::panel(g, px, scaleF(24), wordsTop, scaleF(444), heightOfAll(text) + scaleF(24));
            paras(text, wordsTop + scaleF(12));

            // the rock view, on the right, with an example in it - in a panel
            // of its own: a look into the main window rather than more of
            // this one, saying what it shows along its foot
            const int demoW = scale(WINDOW_WIDTH);
            const float demoX = (float)cw - (float)demoW - scaleF(30);
            drawPicturePanel(g, px,
                             Gdiplus::RectF(demoX - scaleF(4), scaleF(32), (float)demoW + scaleF(8),
                                            (float)ch - scaleF(30 + 32)),
                             tr(L"Example: MOLE, 12 m from a 22,593 kg tin deposit"));
            drawRockDemo(g, demoX, scaleF(46), demoW);
        }
    }
    showPage(hdc, memDC, paged);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

LRESULT CALLBACK MinerGUI::NewsProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->toolMessage(hwnd, uMsg, wParam, lParam, &MinerGUI::handleNewsMessage);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

LRESULT MinerGUI::handleNewsMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintNews(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        case WM_MOUSEWHEEL:
            scrollPage(hwnd, GET_WHEEL_DELTA_WPARAM(wParam));   // the page, where the window is shorter
            return 0;
        case WM_MOUSEMOVE:
            // the tour's buttons and dots light under the pointer: drawn
            // anew only when it comes onto one or leaves it
            if (newsTour_) {
                const POINT at = {(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)};
                TRACKMOUSEEVENT leave = {sizeof(leave), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&leave);
                const bool changed = tourHitAt(at) != tourHitAt(hoverNews_);
                hoverNews_ = at;
                if (changed) InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_MOUSELEAVE:
            if (newsTour_) {
                const bool changed = tourHitAt(hoverNews_) >= 0;
                hoverNews_ = {-1, -1};
                if (changed) InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_LBUTTONDOWN: {
            const float px = (float)(short)LOWORD(lParam), py = (float)(short)HIWORD(lParam);
            if (newsTour_) {
                const int at = tourHitAt({(LONG)px, (LONG)py});
                if (at >= 0) pressTour(tourHits_[(size_t)at]);
                return 0;
            }
            if (newsButton_.Contains(px, py)) {
                closeNews();
                return 0;
            }
            for (int i = 0; i < 2; i++) {
                if (newsTabs_[i].Contains(px, py) && newsPage_ != i) {
                    newsPage_ = i;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        case WM_KEYDOWN:
            // the tour: the arrows turn its pages, Enter is Next - and Done
            // on the last page
            if (newsTour_) {
                if (wParam == VK_ESCAPE) {
                    closeNews();
                } else if (wParam == VK_LEFT || wParam == VK_PRIOR) {
                    turnTour(tourPage_ - 1);
                } else if (wParam == VK_RIGHT || wParam == VK_NEXT) {
                    turnTour(tourPage_ + 1);
                } else if (wParam == VK_RETURN) {
                    if (tourPage_ >= tourPages() - 1) closeNews();
                    else turnTour(tourPage_ + 1);
                } else {
                    break;
                }
                return 0;
            }
            if (wParam == VK_ESCAPE || (newsThanks_ && wParam == VK_RETURN)) {
                closeNews();
                return 0;
            }
            if (!newsThanks_ && (wParam == VK_LEFT || wParam == VK_RIGHT)) {
                const int to = (wParam == VK_LEFT) ? 0 : 1;
                if (to != newsPage_) {
                    newsPage_ = to;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            break;
        case WM_CLOSE:
            closeNews();
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

// ---------------------------------------------------------------------------
// 3.1's tour, in the news window: twelve pages, each the words on the left and
// on the right what they are about - a picture of Bedrock's own, or the rock
// view itself, drawn live - on a pane of glass that stays put from page to
// page, saying what it shows along the bottom, level with the buttons. Back
// and Next turn the pages, as do the dots beside them and the arrow keys.
// The first two pages offer a switch of the Settings' each - Game Telemetry,
// Bedrock started with the RSI Launcher - and say how it stands; the last
// page leads to the "what's new" card.
// ---------------------------------------------------------------------------
void MinerGUI::showTour() { openNews(false, true); }

// ---------------------------------------------------------------------------
// "Bedrock explained", in the tour's frame: how the overlay works - over the
// game, its icons, its size and place, the ore under the signal marker - and
// the game's language file. Once per install at a start (Application::
// startShows), and from Settings > General.
// ---------------------------------------------------------------------------
namespace {

// A page: its title (none on the first, which carries the tour's name), a lead
// line only where it is the instruction itself (page 2) - no line says the
// title or the line before it again (his word 22 Dec 2026) -, up to five
// paragraphs - on the page on the language file the offer of Bedrock's among
// them (his word 22 Dec 2026) -, a faint line under them and the caption of its picture
// (MinerGUI::EXPLAINED_PICTURES). As the code has it on 22 Dec 2026: the
// strip's click from the game (OverlayStrip::pointerTakesStrip,
// bringUpOverGame), the windows key (Windows only), Settings > Overlay and
// window.txt, the marker label (MarkerLabel.h; Bexalite 3600 in
// MiningData.h), the contract marks (GameTextMarks.h: 909 of 980 titles with
// the difficulty, 807 with the reputation, 258 with a route), when the file is
// written again (keepGameTextsFresh, a blueprint received) and GameTexts.h.
struct ExplainedPage {
    const wchar_t* title;
    const wchar_t* lead;
    std::array<const wchar_t*, 5> paragraphs;
    const wchar_t* foot;
    const wchar_t* caption;
    int languageFileBefore = -1;   // the paragraph the offer of Bedrock's language file stands before; -1 none
};

#ifdef _WIN32
// the windows key is a Windows one (OverlayStrip::holdsWindowsKey)
constexpr const wchar_t* DELETE_WAY = TR_NOOP(
    L"Or press Delete: Bedrock\u2019s open windows come in front of the game, and Delete again goes back to it.");
constexpr const wchar_t* MARKER_WHERE = nullptr;
#else
constexpr const wchar_t* DELETE_WAY = nullptr;
// a game read through X11, or through the portal with its monitor or its full-screen window shared (MarkerLabelX11.h)
constexpr const wchar_t* MARKER_WHERE =
    TR_NOOP(L"On Linux it needs the game under X11 or XWayland, or its screen shared, or its window in full screen.");
#endif

const ExplainedPage EXPLAINED[MinerGUI::EXPLAINED_PAGES] = {
    {nullptr,
     nullptr,
     {TR_NOOP(L"O, or the Overlay button, turns the main window into the overlay \u2013 small, and over the game. Full "
              L"on the overlay turns it back."),
      TR_NOOP(L"It shows the signature\u2019s matches. While the game\u2019s scan panel is open it shows the rock: its "
              L"figures, the ores in it with their quality and SCU, whether your laser breaks it \u2013 in the MOLE "
              L"with which head \u2013 and whether it needs a gadget."),
      nullptr, nullptr, nullptr},
     TR_NOOP(L"The last line shows your ship and its loadout."),
     TR_NOOP(L"Example rock")},
    {TR_NOOP(L"Windows over the game"),
     TR_NOOP(L"Hold F, as in the game, and click an icon beside the overlay."),
     {TR_NOOP(L"The icons open the Refinery, Ore Finder, Blueprints, Missions, Wallet and Notes; a second click closes "
              L"them. The game keeps the keyboard. In the mobiGlas the pointer works the same."),
      TR_NOOP(L"Every other click goes through the overlay to the game."), DELETE_WAY, nullptr, nullptr},
     TR_NOOP(L"Or untick Settings \u203A Overlay \u203A Clicks go through to the game: the overlay\u2019s buttons then "
             L"work without Alt-Tab."),
     nullptr},
    {TR_NOOP(L"Size and place"),
     nullptr,
     {TR_NOOP(L"Settings \u203A Overlay sets its opacity, its text size and its size \u2013 the icons beside it grow "
              L"with it. On the overlay, drag its lower right corner, or change the text size with Ctrl + and Ctrl -."),
      TR_NOOP(L"To move it, bring Bedrock in front and drag it anywhere: over the game it stays put. The six dots "
              L"under the icons move them on their own; a double click on them puts them back beside the overlay."),
      nullptr, nullptr, nullptr},
     TR_NOOP(L"Both keep their place after a restart."),
     nullptr},
    {TR_NOOP(L"Ore under the signal marker"),
     nullptr,
     {TR_NOOP(L"While you scan, Bedrock writes the ore a signature stands for under the marker \u2013 Bexalite \u00D73 "
              L"under 10,800 \u2013 and moves it with the marker as you look around, for an exact match only. A target "
              L"ore blinks red for 10 seconds."),
      TR_NOOP(L"On or off under Settings \u203A Overlay \u203A Ore under the signal marker."), nullptr, nullptr,
      nullptr},
     MARKER_WHERE,
     nullptr},
    {TR_NOOP(L"The game\u2019s language file"),
     nullptr,
     {TR_NOOP(L"Your contract list shows which contracts pay out blueprints \u2013 [BP] in the title, the ones you "
              L"don\u2019t own yet in blue \u2013 and most say how hard they are and what they bring, many also where "
              L"they go."),
      TR_NOOP(L"Components carry class, size and grade \u2013 Mil/1/D Tundra \u2013 and missiles their tracking signal "
              L"and size, [IR10]."),
      TR_NOOP(L"Bedrock keeps the file up to date with your blueprints and after each patch."),
      TR_NOOP(L"Other language packs stay in use, translations too. In an English pack, contracts with "
              L"Bedrock\u2019s marks show Bedrock\u2019s text; a translation keeps its own, with the marks added. The "
              L"original is saved beside it as global.ini.before-bedrock and comes back when you untick both boxes."),
      TR_NOOP(L"The rock scanner works with any pack in Latin letters. Refinery and trade terminals, the Fabricator and "
              L"your ship\u2019s laser and modules are read in English only.")},
     nullptr,
     nullptr,
     2},
};

}  // namespace

void MinerGUI::showTourForShot() { showTour(); }

void MinerGUI::showExplained() {
    // opened, however: not offered again at a start (Application::startShows)
    explainedPending_ = false;
    openNews(false, false, true);
    if (onExplainedShown_) onExplainedShown_();
}

void MinerGUI::showExplainedForShot() { showExplained(); }

MinerGUI::StartCard MinerGUI::nextStartCard(bool windowBusy, bool explainedWaiting, bool uexWaiting) {
    if (windowBusy) return StartCard::None;
    if (explainedWaiting) return StartCard::Explained;
    if (uexWaiting) return StartCard::UexOffer;
    return StartCard::None;
}

void MinerGUI::tickStartCards() {
    if (!explainedPending_ && !uexOfferPending_) return;
    switch (nextStartCard(startCardWaits(), explainedPending_, uexOfferPending_)) {
        case StartCard::Explained:
            showExplained();
            break;
        case StartCard::UexOffer:
            uexOfferPending_ = false;
            showUexWelcome(1);
            break;
        case StartCard::None:
            break;
    }
}

void MinerGUI::tourPageForShot(int page) { turnTour(page); }

int MinerGUI::tourPages() const { return newsExplained_ ? EXPLAINED_PAGES : TOUR_PAGES; }

void MinerGUI::turnTour(int page) {
    page = std::clamp(page, 0, tourPages() - 1);
    if (page == tourPage_) return;
    tourPage_ = page;
    if (news_) InvalidateRect(news_, nullptr, FALSE);
}

const wchar_t* MinerGUI::tourLinkUrl(int kind) {
    return kind == 7 ? discordUrl() : nullptr;
}

void MinerGUI::tourLanguageFileClicked(int kind, bool& contractsOn, bool& namesOn, const GameTextsCallback& contracts,
                                       const GameTextsCallback& names) {
    if (kind == TOUR_CONTRACTS_BOX || (kind == TOUR_LANGUAGE_OFFER && !contractsOn))
        gameTextBoxClicked(GameTextBox::Contracts, contractsOn, namesOn, contracts, names);
    if (kind == TOUR_NAMES_BOX || (kind == TOUR_LANGUAGE_OFFER && !namesOn))
        gameTextBoxClicked(GameTextBox::Names, contractsOn, namesOn, contracts, names);
}

int MinerGUI::tourHitsForShot(int kind) const {
    int n = 0;
    for (const TourHit& hit : tourHits_) n += hit.kind == kind ? 1 : 0;
    return n;
}

int MinerGUI::tourHitAt(POINT at) const {
    if (at.x < 0) return -1;
    for (size_t i = 0; i < tourHits_.size(); i++) {
        if (tourHits_[i].rect.Contains((float)at.x, (float)at.y)) return (int)i;
    }
    return -1;
}

void MinerGUI::pressTour(const TourHit& hit) {
    // a link out of Bedrock: in the browser
    if (const wchar_t* url = tourLinkUrl(hit.kind)) {
        if (!headless_) ShellExecuteW(news_, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    switch (hit.kind) {
        case 1:   // Back
        case 3:   // a page's dot
            turnTour(hit.page);
            break;
        case 2:   // Next, or Done on the last page
            if (tourPage_ >= tourPages() - 1) closeNews();
            else turnTour(tourPage_ + 1);
            break;
        case 4:   // every change, on the main window's card
            closeNews();
            showWhatsNew();
            break;
        case 5:   // Game Telemetry on, as the Settings' box turns it on
            if (onGameTelemetry_) onGameTelemetry_(true);
            if (news_) InvalidateRect(news_, nullptr, FALSE);
            break;
        case 6:   // Bedrock opened with the RSI Launcher (the app says how it went)
            if (onLauncherStart_) onLauncherStart_(true);
            if (news_) InvalidateRect(news_, nullptr, FALSE);
            break;
        case TOUR_LANGUAGE_OFFER:   // Bedrock's language file, as Settings > Star Citizen's boxes write it
        case TOUR_CONTRACTS_BOX:
        case TOUR_NAMES_BOX:
            tourLanguageFileClicked(hit.kind, gameTextsOn_, gameNamesOn_, onGameTexts_, onGameNames_);
            if (news_) InvalidateRect(news_, nullptr, FALSE);
            if (settings_) InvalidateRect(settings_, nullptr, FALSE);
            if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
            break;
        default:
            break;
    }
}

void MinerGUI::paintTour(HDC hdc) {
    const PageView paged = pageView(news_);
    const int cw = paged.width, ch = paged.pageH;
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        // smoothed like the main window
        prepareGraphics(g);
        Gdiplus::SolidBrush bg(COL_BG);
        g.FillRectangle(&bg, 0, 0, cw, ch);
        drawTour(g, cw, ch);
    }
    showPage(hdc, memDC, paged);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

void MinerGUI::drawTour(Gdiplus::Graphics& g, int cw, int ch) {
    tourHits_.clear();
    // The titles as on the other pages of this window; the words a size up
    // from them, as in the thank-you letter: a few lines a page, read at
    // leisure
    Gdiplus::Font titleFont(&markFamily(), fontPixels(scaleF(30)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font leadFont(&textFamily(), fontPixels(scaleF(16)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font bodyFont(&textFamily(), fontPixels(scaleF(14)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font itemFont(&markFamily(), fontPixels(scaleF(16)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::StringFormat leftMid;
    leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    const POINT hover = hoverNews_;
    const int page = tourPage_;
    const int pages = tourPages();
    const bool last = page == pages - 1;

    // What the first two pages offer, known before the way between the pages
    // is drawn: while a page offers its switch, the switch is the page's one
    // amber button and Next steps back (3.1's tour alone)
    bool telemetryAny = false, telemetryAllOn = true;
    for (const GameTelemetry::Channel& c : telemetryChannels_) {
        if (!c.hasOption) continue;
        telemetryAny = true;
        telemetryAllOn = telemetryAllOn && c.on;
    }
    const bool telemetryOffered =
        !newsExplained_ && page == 0 && telemetryAny && !telemetryAllOn && telemetryWanted_ != 1;
    const bool launcherOffered = !newsExplained_ && page == 1 && launcherStartAvailable_ && !launcherStartOn_;
    // ...and Bedrock explained's page on the language file Bedrock's own,
    // while neither of the two boxes is ticked
    const bool languageFileOffered = newsExplained_ && EXPLAINED[(size_t)page].languageFileBefore >= 0 &&
                                     !gameTextsOn_ && !gameNamesOn_;
    const bool offering = telemetryOffered || launcherOffered || languageFileOffered;

    // The way between the pages, in the same place on all of them - worked
    // out first, because what stands on the right runs down to it. Back is
    // there on the first page too, quiet, so Next never moves under the
    // pointer; Next is Done on the last page.
    const float px = scaleF(1.0f);
    const float M = scaleF(30);   // the title's
    const float textX = scaleF(TEXT_X), textW = scaleF(TEXT_W);
    const float mid = (float)ch - scaleF(FOOT_MID);
    const float bw = scaleF(110);
    Gdiplus::RectF back(scaleF(COLUMN_X), mid - scaleF(K::CONTROL_H / 2), bw, scaleF(K::CONTROL_H));
    if (page > 0) {
        back = K::button(g, px, back.GetRight(), mid, tr(L"Back"), {.w = bw, .hover = hover});
        tourHits_.push_back({back, 1, page - 1});
    } else {
        drawOffWord(g, px, back.X + bw / 2, mid, tr(L"Back"));
    }
    const float nextEnd = back.GetRight() + scaleF(10) + bw;
    const std::wstring onward = last ? tr(L"Done") : tr(L"Next");
    const Gdiplus::RectF next = offering ? K::button(g, px, nextEnd, mid, onward, {.w = bw, .hover = hover})
                                         : K::primaryButton(g, px, nextEnd, mid, onward, {.w = bw, .hover = hover});
    tourHits_.push_back({next, 2, page + 1});
    // a dot for each page, the one shown in amber; a dot is a way to its page
    // - closer together past nine pages, so "Esc to close" still fits
    float dx = next.GetRight() + scaleF(18);
    const float dotW = scaleF(pages > 9 ? 10 : 13), dotD = scaleF(7), bh = scaleF(34);
    for (int i = 0; i < pages; i++) {
        const Gdiplus::RectF spot(dx, mid - bh / 2.0f, dotW, bh);
        const bool on = i == page;
        Gdiplus::SolidBrush dot(on ? COL_ACCENT : isHot(hover, spot) ? COL_TEXT_DIM : COL_TEXT_FAINT);
        g.FillEllipse(&dot, spot.X + (dotW - dotD) / 2.0f, spot.Y + (bh - dotD) / 2.0f, dotD, dotD);
        if (!on) tourHits_.push_back({spot, 3, i});
        dx += dotW;
    }
    // ...and how to leave, where it fits before the pane
    const float roomLeft = scaleF(PICTURE_X);
    if (dx + scaleF(14) + K::textWidth(g, px, tr(L"Esc to close"), K::Style::Small) <= roomLeft - scaleF(10))
        K::text(g, px, dx + scaleF(14), mid + scaleF(4), tr(L"Esc to close"), K::Style::Small, COL_TEXT_FAINT);

    // The words, on the left: the title, then panels round the paragraphs.
    // A panel lies under its words, so a page is laid out twice: once to
    // find where each panel ends, then drawn (`paint`).
    bool paint = false;
    float y = 0, end = 0;   // where the next thing starts, and the foot of the lowest one
    float panelTop = 0;
    std::vector<float> panelEnds;
    size_t panelAt = 0;
    const auto title = [&](const wchar_t* words) {
        const Gdiplus::PointF at(M - scaleF(2), scaleF(24));
        if (!paint) return;
        if (page == 0) {
            g.DrawString(L"Bedrock", -1, &titleFont, at, &textBrush);
            Gdiplus::RectF name;
            g.MeasureString(L"Bedrock", -1, &titleFont, at, &name);
            g.DrawString(newsExplained_ ? tr(L"explained") : L"3.1", -1, &titleFont,
                         Gdiplus::PointF(at.X + name.Width, at.Y), &accentBrush);
        } else {
            g.DrawString(words, -1, &titleFont, at, &textBrush);
        }
    };
    const auto openPanel = [&](const K::Sign& sign, const wchar_t* lead, float width) {
        panelTop = y;
        if (paint) K::panel(g, px, scaleF(COLUMN_X), y, width, panelEnds[panelAt] - y);
        if (lead) {
            y += drawProseHead(g, px, scaleF(COLUMN_X), y, width, sign, lead, leadFont, paint) + scaleF(8);
        } else {
            y += scaleF(12);
        }
        end = y;
    };
    const auto closePanel = [&]() {
        if (!paint) panelEnds.push_back((std::max)(end + scaleF(PANEL_END), panelTop + scaleF(K::HEAD_H)));
        y = panelEnds[panelAt++] + scaleF(PANELS_APART);
    };
    const auto para = [&](const wchar_t* text, const Gdiplus::Font& font, Gdiplus::Brush& brush, float after,
                          float width) {
        const Gdiplus::RectF box(textX - lineLead(font), y, width, 3000.0f);
        Gdiplus::RectF measured;
        g.MeasureString(text, -1, &font, box, &measured);
        if (paint) g.DrawString(text, -1, &font, box, nullptr, &brush);
        end = y + measured.Height;
        y = end + scaleF(after);
    };
    // a link in the accent, a hit of its kind
    const auto link = [&](const wchar_t* words, int kind) {
        Gdiplus::RectF w;
        g.MeasureString(words, -1, &bodyFont, Gdiplus::PointF(0, 0), &w);
        const Gdiplus::RectF at(textX - lineLead(bodyFont), y, lineWidth(g, words, bodyFont), w.Height);
        if (paint) {
            Gdiplus::SolidBrush brush(isHot(hover, at) ? COL_ACCENT_HI : COL_ACCENT);
            g.DrawString(words, -1, &bodyFont, Gdiplus::PointF(at.X, at.Y), &brush);
            tourHits_.push_back({at, kind, page});
        }
        end = y = at.GetBottom();
    };

    // What the page is about, on the right: a panel the same on every page,
    // from the title's line down to the buttons' foot, with its caption
    // along the foot
    const Gdiplus::RectF pane(roomLeft, scaleF(32), (float)cw - scaleF(COLUMN_X) - roomLeft,
                              (float)ch - scaleF(30 + 32));
    const float pad = scaleF(PICTURE_PAD);
    // a picture of Bedrock's own, as large as the panel allows above its
    // caption - the whole panel where it has none - in its middle
    const auto picture = [&](const char* name, std::unique_ptr<Gdiplus::Bitmap>& kept, const wchar_t* caption) {
        if (!paint) return;
        const float bottom = drawPicturePanel(g, px, pane, caption ? caption : L"");
        if (Gdiplus::Bitmap* shot = carriedPicture(name, kept)) {
            const float maxW = scaleF(PICTURE_W), maxH = bottom - (pane.Y + pad);
            const float k = (std::min)(maxW / (float)shot->GetWidth(), maxH / (float)shot->GetHeight());
            const float w = (float)shot->GetWidth() * k, h = (float)shot->GetHeight() * k;
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            g.DrawImage(shot, Gdiplus::RectF(pane.X + (pane.Width - w) / 2.0f, pane.Y + pad + (maxH - h) / 2.0f, w, h));
        }
    };

    // A switch the page offers, under its words: a large button of the
    // page's own that says to click it - Next steps back beside it - and how
    // it stands below it, in the Settings' own words. With nothing to turn
    // on yet it only names what it would do
    Gdiplus::Font statusFont(&textFamily(), fontPixels(scaleF(12)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const auto offer = [&](const wchar_t* words, bool can, int kind) {
        const float high = scaleF(46), right = textX + textW + scaleF(2);
        if (paint && can) {
            tourHits_.push_back({K::primaryButton(g, px, right, y + high / 2, words,
                                                  {.w = right - textX, .h = 46, .hover = hover}),
                                 kind, page});
        } else if (paint) {
            drawOffWord(g, px, (textX + right) / 2, y + high / 2, words);
        }
        end = y + high;
        y = end + scaleF(12);
    };
    // the rows of the channels' states: their lights after the widest name
    float stateColumn = scaleF(48);
    const auto state = [&](const std::wstring& name, const std::wstring& first, Gdiplus::Color firstInk,
                           const std::wstring& rest, Gdiplus::Color restInk) {
        if (name.empty()) {   // a sentence on a line of its own
            Gdiplus::SolidBrush brush(firstInk);
            para(first.c_str(), statusFont, brush, 4, textW);
            return;
        }
        const float base = y + scaleF(14);
        if (paint) {
            K::groupLabel(g, px, textX, base, name);
            const float right =
                K::stateLight(g, px, textX + stateColumn, base, first, firstInk, K::Align::Left);
            const auto [plain, after] = splitAtDot(rest);   // the rest without the dot it had after the state
            K::text(g, px, right + scaleF(16), base, plain.empty() ? after : plain, K::Style::Small, restInk);
        }
        end = y + scaleF(STATE_ROW - 3);
        y += scaleF(STATE_ROW);
    };

    Gdiplus::Font rowFont(&markFamily(), fontPixels(scaleF(13)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const auto words = [&]() {
        y = scaleF(PANELS_TOP);
        panelAt = 0;
        const float column = scaleF(COLUMN_W);
        // Bedrock explained: a page of words from EXPLAINED, and its picture
        if (newsExplained_) {
            const ExplainedPage& said = EXPLAINED[(size_t)page];
            // The page on the language file: Bedrock's file offered as a button
            // of the page's own while neither box is ticked, then the two boxes
            // of Settings > Star Citizen with what the last write said - each
            // click as theirs (tourLanguageFileClicked)
            const auto tickRow = [&](const wchar_t* label, bool on, int kind) {
                const Gdiplus::RectF row(textX, y, textW, scaleF(34));
                if (paint) {
                    fillRoundRect(g, row, scaleF(R_CONTROL), isHot(hover, row) ? COL_HOVER : COL_CARD_HI);
                    const Gdiplus::RectF box = K::checkbox(g, px, row.X + scaleF(12), row.Y + scaleF(11), on);
                    const float tx = box.GetRight() + scaleF(10);
                    const Gdiplus::RectF room(tx, row.Y, row.GetRight() - scaleF(10) - tx, row.Height);
                    g.DrawString(label, -1, &rowFont, room, &leftMid, &textBrush);
                    tourHits_.push_back({row, kind, page});
                }
                end = row.GetBottom();
                y = end + scaleF(6);
            };
            const auto languageFile = [&]() {
                if (languageFileOffered) {
                    offer(tr(L"Use Bedrock\u2019s language file"), true, TOUR_LANGUAGE_OFFER);
                } else {
                    tickRow(tr(L"Show blueprints in the game's contracts"), gameTextsOn_, TOUR_CONTRACTS_BOX);
                    tickRow(tr(L"Show class and grade in component names"), gameNamesOn_, TOUR_NAMES_BOX);
                    if (!gameTextsNote_.empty()) {
                        y += scaleF(2);
                        para(shownW(gameTextsNote_).c_str(), statusFont, faintBrush, 0, textW);
                    }
                    y += scaleF(6);
                }
                para(tr(L"Also at the top of the Blueprints window and under Settings \u203A Star Citizen."), statusFont,
                     faintBrush, 18, textW);
            };
            title(said.title ? tr(said.title) : nullptr);
            openPanel(K::Icon::Layers, said.lead ? tr(said.lead) : nullptr, column);
            for (int i = 0; i < (int)said.paragraphs.size(); i++) {
                if (i == said.languageFileBefore) languageFile();
                if (const wchar_t* one = said.paragraphs[(size_t)i]) para(tr(one), bodyFont, dimBrush, 14, textW);
            }
            if (said.foot) para(tr(said.foot), statusFont, faintBrush, 0, textW);
            closePanel();
            picture(EXPLAINED_PICTURES[page], explainedShots_[page], said.caption ? tr(said.caption) : L"");
            return;
        }

        switch (page) {
            case 0: {
                title(nullptr);
                openPanel(K::Icon::Pulse, tr(L"Turn on Game Telemetry."), column);
                para(tr(L"Star Citizen 5.0 shares live game data with apps on your PC, if you let it. Bedrock needs it for "
                     L"the Wallet: your aUEC balance, live, and what each change was. It also tells the scan at once "
                     L"which ship and seat you\u2019re in, the MOLE\u2019s turrets included."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"The game has it off by default. One click and Bedrock turns it on in the game\u2019s settings, "
                     L"after a backup of them. While Star Citizen is running, it\u2019s done the moment you close the game."),
                     bodyFont, dimBrush, 18, textW);
                if (!telemetryOffered && !(telemetryAny && telemetryAllOn) && telemetryWanted_ != 1)
                    offer(tr(L"Turn on Game Telemetry"), false, 5);
                if (telemetryOffered) offer(tr(L"Click here to turn it on"), true, 5);
                if (!telemetryKnown_ || telemetryChannels_.empty()) {
                    state(L"", !telemetryKnown_ ? tr(L"Looking at the game\u2026") : tr(L"No Star Citizen found"),
                          COL_TEXT_DIM, L"", COL_TEXT);
                }
                stateColumn = scaleF(48);
                for (const GameTelemetry::Channel& c : telemetryChannels_) {
                    const float named = K::textWidth(g, px, K::caps(toW(c.name)), K::Style::Label) + scaleF(12);
                    stateColumn = (std::max)(stateColumn, named);
                }
                for (size_t i = 0; telemetryKnown_ && i < telemetryChannels_.size(); i++) {
                    const GameTelemetry::Channel& c = telemetryChannels_[i];
                    const std::wstring name = toW(c.name);
                    const bool waits = telemetryWanted_ >= 0 && c.hasOption && c.on != (telemetryWanted_ == 1);
                    if (!c.hasOption) {
                        state(name, tr(L"Not in this game version"), COL_TEXT_DIM, L"", COL_TEXT);
                    } else if (waits) {
                        state(name,
                              !telemetryGameRunning_       ? tr(L"Writing\u2026")
                              : telemetryWanted_ == 1 ? tr(L"Turns on when Star Citizen closes")
                                                      : tr(L"Turns off when Star Citizen closes"),
                              COL_YELLOW, L"", COL_TEXT);
                    } else if (c.on && telemetryRefusedPort_ > 0 && c.name == telemetryRefusedChannel_) {
                        state(name, tr(L"On"), COL_GREEN,
                              tr(L"  \u00B7  Port ") + std::to_wstring(telemetryRefusedPort_) +
                                  tr(L" blocked, nothing comes in"),
                              COL_RED);
                    } else if (c.on) {
                        state(name, tr(L"On"), COL_GREEN,
                              c.external ? tr(L"  \u00B7  Other PCs too") : tr(L"  \u00B7  Local only"), COL_TEXT);
                    } else {
                        state(name, tr(L"Off"), COL_TEXT_DIM, L"", COL_TEXT);
                    }
                }
                if (!telemetryNote_.empty()) state(L"", shownW(telemetryNote_), COL_RED, L"", COL_TEXT);
                y += scaleF(8);
                para(tr(L"Also under Settings \u203A Star Citizen."), statusFont, faintBrush, 0, textW);
                closePanel();
                // ...and under it Bedrock's Discord, with a link to it
                openPanel(K::Icon::Discord, tr(L"Bedrock Discord"), column);
                para(tr(L"#crew-finder shows the crews posted in Bedrock. Type /link there and enter the code under "
                     L"Community \u203A Link account: your crew shows a check and your rep, and a named crew gets its "
                     L"own voice channel under Crew Voice. Ask in #help, share\u00A0ideas\u00A0in\u00A0#ideas."),
                     bodyFont, dimBrush, 8, textW);
                link(tr(L"Join the Bedrock Discord"), 7);
                closePanel();
                picture(TOUR_PICTURES[page], tourShots_[page], tr(L"The Wallet, with Game Telemetry on"));
                break;
            }
            case 1:
                title(tr(L"Start with the RSI Launcher"));
                openPanel(K::Icon::Power, tr(L"Let Bedrock start with the RSI Launcher."), column);
                para(tr(L"Star Citizen reads its texts from a language file, once, when it starts. Bedrock writes that file "
                     L"when it shows your blueprints in the game\u2019s contracts, or class and grade in component "
                     L"names."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"After every patch the file has to be written anew before the game starts, or the game shows its "
                     L"texts as they were before the patch. Started with the launcher, Bedrock is running while it "
                     L"patches and writes the file anew once the patch is through."),
                     bodyFont, dimBrush, 18, textW);
                if (!launcherStartAvailable_) {
                    state(L"", tr(L"Only on Windows"), COL_TEXT_DIM, L"", COL_TEXT);
                } else if (launcherStartOn_) {
                    state(L"", tr(L"On \u2013 Bedrock starts with the RSI Launcher"), COL_GREEN, L"", COL_TEXT);
                } else {
                    offer(tr(L"Click here to turn it on"), true, 6);
                }
                if (!launcherStartNote_.empty()) state(L"", shownW(launcherStartNote_), COL_RED, L"", COL_TEXT);
                y += scaleF(8);
                para(tr(L"Windows then starts Bedrock at sign-in, without a window, and it opens with the launcher. Off "
                     L"again under Settings \u203A General."),
                     statusFont, faintBrush, 0, textW);
                closePanel();
                picture(TOUR_PICTURES[page], tourShots_[page], tr(L"Settings \u203A Star Citizen and General"));
                break;
            case 2:
                title(tr(L"Wallet"));
                openPanel(K::Icon::Coin, tr(L"Your aUEC, live from the game."), column);
                para(tr(L"A page of its own in the sidebar: your balance and every change, with what it was \u2013 a "
                     L"contract, a purchase or a sale with how many and the price of one, a refinery order, an "
                     L"insurance claim and the ship it was for."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"By day, with what you made per hour played, a summary of where your money came from and went, "
                     L"and what your refinery orders are worth. On your phone too."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"Needs Game Telemetry."), statusFont, faintBrush, 0, textW);
                closePanel();
                picture(TOUR_PICTURES[page], tourShots_[page], L"");
                break;
            case 3: {
                title(tr(L"Star Citizen 5.0"));
                openPanel(K::Icon::Laser, tr(L"Bedrock reads 5.0\u2019s new mining HUD."), column);
                para(tr(L"Every reader is new for it: the rock panel with mass, resistance, instability and what the rock "
                     L"is made of, the signatures, the laser\u2019s range and your loadout. A text reader of Bedrock\u2019s "
                     L"own, trained on 5.0\u2019s lettering, reads the panel line by line."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"In the Prospector, the MOLE from its pilot seat and its turrets, the Golem and the Gatac Hyun. "
                     L"And it knows Nyx I\u2019s rocks, new in 5.0, with signatures of their own."),
                     bodyFont, dimBrush, 14, textW);
                closePanel();
                // the rock view itself, drawn live on the panel
                if (paint) {
                    K::panel(g, px, pane.X, pane.Y, pane.Width, pane.Height);
                    const int demoW = (std::min)(scale(WINDOW_WIDTH), (int)scaleF(PICTURE_W));
                    drawRockDemo(g, pane.X + (pane.Width - (float)demoW) / 2.0f, pane.Y + pad, demoW, 0,
                                 pane.GetBottom() - pad);
                }
                break;
            }
            case 4:
                title(tr(L"Community"));
                openPanel(K::Icon::Person, tr(L"Find a crew \u2013 in Bedrock and on the Bedrock Discord."), column);
                para(tr(L"Community at the foot of the sidebar lists the crews looking for players right now, with their "
                     L"ship, place and time zone."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"Post your crew adds yours: your in-game name from the game\u2019s log, your Discord name, a crew "
                     L"name and a line about your plans. It shows in Bedrock and in #crew-finder on the Discord until "
                     L"you remove it or close Bedrock."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"Type /link in the Discord and enter its code under Link account: your crew then shows a check and "
                     L"your rep, and a named crew gets a voice channel, Join voice."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"Join opens the Bedrock Discord. Feedback is the page\u2019s second tab."), statusFont, faintBrush, 0,
                     textW);
                closePanel();
                picture(TOUR_PICTURES[page], tourShots_[page], tr(L"Example crews"));
                break;
            case 5:
                title(tr(L"Missions"));
                openPanel(K::Icon::Layers, tr(L"Every contract in the game \u2013 now the ones without blueprints too."),
                          column);
                para(tr(L"Look up any contract you see on the board: who offers it, the rank it needs, the standing it "
                     L"brings, where it runs and its briefing."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"And its cooldowns: how long you\u2019re blocked after completing or abandoning it, and when "
                     L"it\u2019s offered again."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"An opened contract shows the ones before and after it, rank by rank. The Missions window opens "
                     L"under Blueprints in the sidebar, or with G; the Grind Planner is its second tab."),
                     bodyFont, dimBrush, 14, textW);
                closePanel();
                picture(TOUR_PICTURES[page], tourShots_[page], tr(L"A contract without blueprints, opened"));
                break;
            case 6:
                title(tr(L"Fabricator"));
                openPanel(K::Icon::Cube, tr(L"The blueprints you own, read at the fabricator."), column);
                para(tr(L"At a fabricator kiosk, turn on its Owned filter and point at each blueprint: Bedrock reads the name "
                     L"and marks it owned in your library \u2013 at stations and aboard ships."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"The foot of the main window counts the new ones as you go, and in Blueprints each says Seen at the "
                     L"fabricator with the date."),
                     bodyFont, dimBrush, 14, textW);
                closePanel();
                picture(TOUR_PICTURES[page], tourShots_[page], L"");
                break;
            case 7:
                title(tr(L"Hauling"));
                openPanel(K::Icon::Cart, tr(L"A new plugin: what to carry where."), column);
                para(tr(L"Pick your ship and the money you want to spend: Hauling shows the five routes that pay most at "
                     L"UEX\u2019s prices, through the jump points too \u2013 where to buy, where to sell, what it costs "
                     L"and what it makes. Or pick one commodity and see where it\u2019s cheapest and where it pays most."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"It knows each ship\u2019s cargo grids and the boxes that really fit: a Freelancer MAX takes "
                     L"120 SCU as 2 \u00D7 32, 8 \u00D7 4 and 12 \u00D7 2 SCU boxes."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"Install it under Plugins in the sidebar."), statusFont, faintBrush, 0, textW);
                closePanel();
                picture(TOUR_PICTURES[page], tourShots_[page], tr(L"Example prices"));
                break;
            case 8:
                title(tr(L"Your sidebar"));
                openPanel(K::Icon::Sort, tr(L"Sort the sidebar yourself."), column);
                para(tr(L"Drag the tools and plugins into the order you like \u2013 the ones you use most at the top. "
                     L"Bedrock keeps your order."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"Plugins have icons of their own, and each a Show box under Plugins, for the ones you\u2019d rather "
                     L"not see there."),
                     bodyFont, dimBrush, 14, textW);
                closePanel();
                picture(TOUR_PICTURES[page], tourShots_[page], L"");
                break;
            case 9:
                title(tr(L"Datarunner"));
                openPanel(K::Icon::Terminal, tr(L"UEX now gets the terminal as you saw it."), column);
                para(tr(L"Each picture that goes to UEX is one look at the terminal, whole \u2013 no longer pieced together "
                     L"from parts of several looks. The people at UEX who check them can put their reading glasses away."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"A row goes only where the picture shows it whole, and no picture is made while a window lies over "
                     L"the terminal."),
                     bodyFont, dimBrush, 14, textW);
                para(tr(L"It reads 5.0\u2019s terminals, at the People\u2019s Service Stations too. All pictures of a visit to "
                     L"a terminal go with one Send. Sure pictures can go to UEX without a click: tick Send without a click "
                     L"in the Ore Finder, under UEX Datarunner. It\u2019s off by default."),
                     bodyFont, dimBrush, 14, textW);
                closePanel();
                picture(TOUR_PICTURES[page], tourShots_[page], L"");
                break;
            case 10:
                title(tr(L"Languages"));
                openPanel(K::Icon::Chat, tr(L"Bedrock in German and Simplified Chinese."), column);
                para(tr(L"Choose the language in Settings \u203A General \u2013 it applies from the next start."), bodyFont,
                     dimBrush, 14, textW);
                para(tr(L"The Chinese translation is by Stiyl-Magnus \u2013 thank you!"), bodyFont, dimBrush, 14, textW);
                closePanel();
                picture(TOUR_PICTURES[page], tourShots_[page], L"");
                break;
            default: {
                // The rest of 3.1, each a name and a line, across the window -
                // nothing beside them to look at
                title(tr(L"Also in 3.1"));
                const float wide = (float)cw - 2 * M;
                openPanel(K::Icon::None, nullptr, (float)cw - scaleF(2 * COLUMN_X));
                const auto item = [&](const wchar_t* name, const wchar_t* line) {
                    para(name, itemFont, textBrush, 4, wide);
                    para(line, bodyFont, dimBrush, 18, wide);
                };
                item(tr(L"Settings"), tr(L"A page each: General, Colours, Overlay, Phone or tablet and Star Citizen."));
                item(tr(L"Phone or tablet"), tr(L"The Wallet and your plugins on your phone too."));
                item(tr(L"Game Telemetry"), tr(L"Settings \u203A Star Citizen says when the game\u2019s server didn\u2019t start, and "
                                        L"which port is blocked."));
                item(tr(L"Plugins"), tr(L"Plugins can now use UEX\u2019s prices, your wallet, your ship and its cargo grids "
                                 L"\u2013 Hauling does."));
                item(tr(L"Sound for target ores"),
                     tr(L"Settings \u203A General: Play a sound for target ores \u2013 a ping when the signature scan finds an "
                     L"ore you are looking for. Choose sound takes a WAV or MP3 of your own, 5\u00A0seconds at most."));
                item(tr(L"LIVE and PTU"), tr(L"Switch between LIVE and the PTU while Bedrock runs: within half a minute it reads "
                                      L"the game you\u2019re playing."));
                item(tr(L"Linux on Wayland"),
                     tr(L"Star Citizen on the Wayland desktop itself is read through the desktop\u2019s screen sharing. Not "
                     L"yet tried with the game: if you play on Wayland, tell us in #help on the Bedrock Discord whether it "
                     L"works \u2013 with your desktop and GPU."));
                // ...and every change, on the card
                y += scaleF(4);
                link(tr(L"See all changes"), 4);
                closePanel();
                break;
            }
        }
    };
    words();
    paint = true;
    words();
}

}  // namespace SCMiner
