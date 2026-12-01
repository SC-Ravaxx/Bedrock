// The Community page of the main window: Bedrock's Discord, the crews
// looking for others to play with (Crews.h) and, under its own tab, the
// Feedback page (FeedbackPage.cpp).
#include "GuiInternal.h"

namespace SCMiner {

// ---- the Community page -----------------------------------------------------
// At its head Bedrock's Discord, whose Join opens the invitation in the
// browser; under it two tabs. Crews lists the players looking for others,
// as Bedrock's service has them (setCrewCalls: the list asked when the page
// opens and every minute while the tab shows, never otherwise); Feedback is
// the Feedback page, drawn under the tabs.

namespace {

// Where Join goes: Bedrock's own address, which passes it on to the
// server's invitation - so the invitation can change without a new Bedrock
const wchar_t* const DISCORD_URL = L"https://the-forsaken.org/bedrock/discord";
const Gdiplus::Color DISCORD_BLUE(255, 88, 101, 242);   // Discord's own, under its mark

// Discord's mark (simple-icons, CC0) in its square of 24: the face's
// outline, the two eyes ellipses cut out of it
constexpr float DISCORD_FACE[] = {
    20.32f, 4.37f, 17.92f, 3.45f, 15.42f, 2.85f, 15.36f, 2.88f, 15.19f, 3.19f, 14.75f, 4.14f, 13.36f, 3.99f, 11.99f,
    3.93f, 10.62f, 3.99f, 9.26f, 4.14f, 8.80f, 3.19f, 8.64f, 2.89f, 8.57f, 2.85f, 6.07f, 3.45f, 3.67f, 4.37f, 2.67f,
    5.98f, 1.86f, 7.55f, 1.21f, 9.11f, 0.63f, 10.98f, 0.29f, 12.53f, 0.06f, 14.38f, 0.00f, 16.22f, 0.11f, 18.09f,
    1.35f, 18.95f, 2.87f, 19.82f, 4.36f, 20.51f, 6.15f, 21.15f, 6.21f, 21.12f, 6.77f, 20.29f, 7.44f, 19.09f, 7.40f,
    19.02f, 6.44f, 18.61f, 5.51f, 18.12f, 5.50f, 18.00f, 5.92f, 17.69f, 7.53f, 18.31f, 9.12f, 18.74f, 10.40f, 18.95f,
    12.01f, 19.04f, 13.62f, 18.95f, 14.89f, 18.74f, 16.47f, 18.31f, 18.08f, 17.69f, 18.48f, 18.00f, 18.48f, 18.12f,
    17.55f, 18.61f, 16.58f, 19.02f, 16.55f, 19.08f, 17.22f, 20.29f, 17.78f, 21.11f, 17.84f, 21.15f, 19.34f, 20.63f,
    20.53f, 20.11f, 22.03f, 19.32f, 23.25f, 18.55f, 23.89f, 18.08f, 23.97f, 17.01f, 24.00f, 15.98f, 23.96f, 14.63f,
    23.83f, 13.32f, 23.62f, 12.03f, 23.15f, 10.17f, 22.85f, 9.26f, 22.38f, 8.07f, 21.38f, 6.06f
};
constexpr float DISCORD_EYE_W = 4.314f, DISCORD_EYE_H = 4.838f, DISCORD_EYE_Y = 10.493f;
constexpr float DISCORD_EYES_X[] = {5.863f, 13.838f};

// The mark `size` pixels square from (x, y), in `ink` - the eyes left
// open, so whatever is under it shows through them
void discordMark(Gdiplus::Graphics& g, float x, float y, float size, const Gdiplus::Color& ink) {
    const float k = size / 24.0f;
    Gdiplus::GraphicsPath mark;   // (alternate filling: the eyes are holes)
    const size_t points = std::size(DISCORD_FACE) / 2;
    for (size_t i = 0; i + 1 < points; i++) {
        mark.AddLine(x + DISCORD_FACE[2 * i] * k, y + DISCORD_FACE[2 * i + 1] * k, x + DISCORD_FACE[2 * i + 2] * k,
                     y + DISCORD_FACE[2 * i + 3] * k);
    }
    mark.CloseFigure();
    for (float eyeX : DISCORD_EYES_X) {
        mark.AddEllipse(x + eyeX * k, y + DISCORD_EYE_Y * k, DISCORD_EYE_W * k, DISCORD_EYE_H * k);
    }
    Gdiplus::SolidBrush brush(ink);
    g.FillPath(&brush, &mark);
}

constexpr float CREW_GAP = 10.0f;   // between two crews' cards

}  // namespace

void MinerGUI::setCrewHandle(const std::string& handle) {
    if (handle == crewHandle_) return;
    crewHandle_ = handle;
}

void MinerGUI::crewsAnswered(const Crews::List& list, Crews::Outcome outcome) {
    crewsOutcome_ = outcome;
    if (outcome == Crews::Outcome::Done && list.read) {
        crews_.clear();
        // a crew reported this session stays off the list
        for (const Crews::Crew& crew : list.crews) {
            if (!crewsReported_.count(crew.id)) crews_.push_back(crew);
        }
        crewsRead_ = true;
        crewsClock_ = list.generated;
        crewsAt_ = std::chrono::steady_clock::now();
    }
    if (hwnd_ && communityPage_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::crewAnswered(const Crews::Answer& answer) {
    using O = Crews::Outcome;
    if (answer.what == "report") {
        // taken off the list at once - gone or not, it is not shown again
        if (answer.outcome == O::Done || answer.outcome == O::Gone) {
            crewsReported_.insert(answer.id);
            crews_.erase(std::remove_if(crews_.begin(), crews_.end(),
                                        [&](const Crews::Crew& c) { return c.id == answer.id; }),
                         crews_.end());
        }
    } else if (answer.what == "post") {
        if (answer.outcome == O::Done) {
            // listed - in place of one listed before, which the service
            // ended: the form goes, the text with it, the name stays
            ownCrew_ = answer.crew;
            ownCrewEnded_ = false;
            ownCrewFailed_.clear();
            crewDiscord_ = answer.crew.discord;
            crewText_.set(U"");
            crewPostState_ = CrewPostState::Idle;
            closeCrewForm();
            crewScroll_ = 0.0f;
        } else if (crewPostState_ == CrewPostState::Posting) {
            crewPostState_ = CrewPostState::Refused;
            crewRefusal_ = answer;
        }
    } else if (!ownCrew_.id.empty() && answer.id == ownCrew_.id) {
        // the player's own: alive, extended, removed
        if (answer.outcome == O::Done) {
            ownCrewFailed_.clear();
            if (answer.what == "remove") ownCrew_ = Crews::Crew{};
            else if (answer.ends > 0) ownCrew_.ends = answer.ends;
        } else if (answer.outcome == O::Gone || answer.outcome == O::NotYours) {
            // gone on the service's side - or, removed, as good as removed
            ownCrewEnded_ = answer.what != "remove";
            ownCrewFailed_.clear();
            ownCrew_ = Crews::Crew{};
        } else if (answer.what != "alive") {
            ownCrewFailed_ = answer.what;
            ownCrewOutcome_ = answer.outcome;
        }
    }
    if (hwnd_ && communityPage_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::setCrewAlong(const Crews::Crew& along) {
    if (along.ship == crewAlong_.ship && along.place == crewAlong_.place && along.tz == crewAlong_.tz &&
        along.channel == crewAlong_.channel) {
        return;
    }
    crewAlong_ = along;
    if (hwnd_ && crewFormUp()) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::askCrews() {
    crewsAskedAt_ = std::chrono::steady_clock::now();
    if (crewCalls_.list) crewCalls_.list();
}

void MinerGUI::showCommunityPage() {
    closeOtherSheets(communityPage_);   // the scan page's lists and cards go
    endPluginTyping(false);
    pluginPage_ = false;
    gearPage_ = false;   // (one page at a time)
    leaveWalletPage();
    if (!communityPage_) {
        // the list as the page opens, from its top
        communityPage_ = true;
        crewScroll_ = 0.0f;
        askCrews();
    }
    // on the tab it was left on - the post form too, where it was up
    if (communityTab_ == 1) {
        showFeedbackPage();
    } else if (hwnd_ && !headless_) {
        SetTimer(hwnd_, TIMER_CREWS, Crews::LIST_SECONDS * 1000, nullptr);
        if (crewForm_) crewTouched(hwnd_, false);
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::leaveCommunityPage() {
    leaveFeedbackPage();
    if (!communityPage_) return;
    communityPage_ = false;
    const bool dragging = crewDragging_;
    crewDragging_ = false;
    if (!hwnd_) return;
    KillTimer(hwnd_, TIMER_CREWS);
    KillTimer(hwnd_, TIMER_CREW_CARET);
    if (dragging && GetCapture() == hwnd_) ReleaseCapture();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::pickCommunityTab(int tab) {
    if (tab == communityTab_ || tab < 0 || tab > 1) return;
    communityTab_ = tab;
    if (tab == 1) {
        if (hwnd_) {
            KillTimer(hwnd_, TIMER_CREWS);
            KillTimer(hwnd_, TIMER_CREW_CARET);
        }
        if (crewDragging_ && hwnd_ && GetCapture() == hwnd_) ReleaseCapture();
        crewDragging_ = false;
        showFeedbackPage();
    } else {
        leaveFeedbackPage();
        // the list again where the last ask is a minute old, and every minute on
        if (std::chrono::steady_clock::now() - crewsAskedAt_ >= std::chrono::seconds(Crews::LIST_SECONDS)) askCrews();
        if (hwnd_ && !headless_) SetTimer(hwnd_, TIMER_CREWS, Crews::LIST_SECONDS * 1000, nullptr);
        if (crewForm_ && hwnd_) crewTouched(hwnd_, false);
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::crewsTick() {
    if (!communityPage_ || communityTab_ != 0) {
        if (hwnd_) KillTimer(hwnd_, TIMER_CREWS);
        return;
    }
    askCrews();
}

void MinerGUI::communityForShot(int tab, const std::vector<Crews::Crew>& crews, long long now) {
    crewForm_ = false;
    Crews::List list;
    list.read = true;
    list.generated = now;
    list.crews = crews;
    crewsReported_.clear();
    crewsAnswered(list, Crews::Outcome::Done);
    crewScroll_ = 0.0f;
    pickCommunityTab(tab);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool MinerGUI::pressCommunity(HWND hwnd, float px, float py, bool shift) {
    // the post form, where it is up, before anything beside it
    if (crewFormUp() && pressCrewForm(hwnd, px, py, shift)) return true;
    if (joinRect_.Contains(px, py)) {
        if (!headless_) ShellExecuteW(hwnd, L"open", DISCORD_URL, nullptr, nullptr, SW_SHOWNORMAL);
        return true;
    }
    for (size_t k = 0; k < communityTabRects_.size(); k++) {
        if (communityTabRects_[k].Contains(px, py)) {
            pickCommunityTab((int)k);
            return true;
        }
    }
    if (postCrewRect_.Width > 0 && postCrewRect_.Contains(px, py)) {
        openCrewForm();
        return true;
    }
    return false;
}

void MinerGUI::wheelCommunity(HWND hwnd, int notches) {
    crewScroll_ = (std::max)(0.0f, crewScroll_ - (float)notches * scaleF(56));
    InvalidateRect(hwnd, nullptr, FALSE);
}

void MinerGUI::drawCommunityPage(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);

    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = M + scaleF(6);
    const float radius = scaleF(R_CONTROL);
    const float top = (float)scale(LY_CONTEXT);

    // ---- Bedrock's Discord: its mark, what it has, Join
    const Gdiplus::RectF card(cardX, top, cardW, scaleF(60));
    mainscanCard(g, card, px);
    const Gdiplus::RectF square(cardX + scaleF(14), top + scaleF(14), scaleF(32), scaleF(32));
    fillRoundRect(g, square, radius, DISCORD_BLUE);
    discordMark(g, square.X + scaleF(7), square.Y + scaleF(7), scaleF(18), Gdiplus::Color(255, 255, 255, 255));
    const float wordsX = square.X + scaleF(44);
    drawOnBaseline(g, L"Bedrock Discord", nameFont, textBrush, wordsX, top + scaleF(26));
    drawOnBaseline(g, L"#crew-finder  \u00B7  #help  \u00B7  #ideas", smallFont, dimBrush, wordsX, top + scaleF(43));
    joinRect_ = Gdiplus::RectF(card.GetRight() - scaleF(14 + 72), top + scaleF(15), scaleF(72), scaleF(30));
    drawButton(g, joinRect_, L"Join", buttonFont, ButtonKind::Secondary, isHot(hoverMain_, joinRect_), radius);

    // ---- the tabs, the crews with their count; Post your crew beside them
    const float tabsY = top + scaleF(72);
    std::vector<Segment> segs(2);
    segs[0].text = crews_.empty() ? std::wstring(L"Crews") : L"Crews " + std::to_wstring(crews_.size());
    segs[1].text = L"Feedback";
    segs[(size_t)communityTab_].on = true;
    communityTabRects_ =
        drawSegmented(g, left - scaleF(2), tabsY, scaleF(28), segs, buttonFont, figureFont, scaleF(10), px, hoverMain_);
    postCrewRect_ = Gdiplus::RectF();
    if (communityTab_ == 0 && !crewForm_) {
        const float w = std::round(lineWidth(g, L"Post your crew", buttonFont)) + scaleF(28);
        postCrewRect_ = Gdiplus::RectF(card.GetRight() - w, tabsY, w, scaleF(28));
        drawButton(g, postCrewRect_, L"Post your crew", buttonFont, ButtonKind::Primary, isHot(hoverMain_, postCrewRect_),
                   radius);
    }

    // ---- under them the tab's own: the feedback, or the crews - or the
    // post form in their place
    if (communityTab_ == 1) drawFeedbackPage(g, cw, ch);
    else if (crewForm_) drawCrewForm(g, cw, ch);
    else drawCrews(g, cw, ch);
}

void MinerGUI::drawCrews(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat rightLine;
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = M + scaleF(6), right = (float)cw - M - scaleF(6);
    // the ink inside a card: a little in from where its controls start
    const float inkL = left + scaleF(2), inkR = right - scaleF(3), room = inkR - inkL;
    const float radius = scaleF(R_CONTROL);
    const float listTop = (float)scale(LY_COMMUNITY), listBottom = (float)ch - scaleF(12);
    const float smallStep = scaleF(15), textStep = std::round(scaleF(16));
    const auto say = [&](const std::wstring& words, const Gdiplus::Font& font, const Gdiplus::Brush& brush, float x,
                         float base) {
        g.DrawString(words.c_str(), -1, &font, Gdiplus::PointF(x - lineLead(font), std::round(base - fontAscent(font))),
                     &oneLine, &brush);
    };
    // ...ending at `x` (GDI+ keeps as much clear after a line as before it)
    const auto sayRight = [&](const std::wstring& words, const Gdiplus::Font& font, const Gdiplus::Brush& brush, float x,
                              float base) {
        const float lead = lineLead(font);
        g.DrawString(words.c_str(), -1, &font,
                     Gdiplus::RectF(inkL - lead, std::round(base - fontAscent(font)), x - inkL + 2 * lead,
                                    std::ceil(font.GetSize() * 1.4f)),
                     &rightLine, &brush);
    };
    // a text fitLines broke, a line at a time
    const auto rowsOf = [](const Fitted& fit) {
        std::vector<std::wstring> rows;
        size_t from = 0;
        for (size_t at = fit.text.find(L'\n'); at != std::wstring::npos; at = fit.text.find(L'\n', from)) {
            rows.push_back(fit.text.substr(from, at - from));
            from = at + 1;
        }
        rows.push_back(fit.text.substr(from));
        return rows;
    };

    // ---- nothing to list: a card saying so, and why where it is not known
    if (crews_.empty()) {
        std::wstring head;
        std::vector<std::wstring> lines;
        if (crewsRead_) {
            head = L"No crews right now";
            lines = {L"Post yours, it also goes to #crew-finder on Discord.",
                     L"Pick the Crew ping role there to hear when someone posts."};
        } else if (crewsOutcome_ == Crews::Outcome::Done) {
            head = L"Loading crews";
        } else {
            head = L"Can't load crews";
            lines = {L"Bedrock tries again in a minute."};
        }
        std::vector<std::wstring> rows;
        for (const std::wstring& line : lines) {
            for (const std::wstring& row : rowsOf(fitLines(g, line, smallFont, room))) rows.push_back(row);
        }
        const float h = rows.empty() ? scaleF(40) : scaleF(43 + 20) + smallStep * (float)(rows.size() - 1);
        mainscanCard(g, Gdiplus::RectF(cardX, listTop, cardW, h), px);
        say(head, nameFont, textBrush, inkL, listTop + scaleF(25));
        for (size_t k = 0; k < rows.size(); k++) say(rows[k], smallFont, dimBrush, inkL, listTop + scaleF(43) + smallStep * (float)k);
        crewScroll_ = 0.0f;
        return;
    }

    // ---- the crews, newest first: each its card, as tall as its lines
    struct Laid {
        std::vector<std::wstring> meta, text;
        float height = 0;
    };
    std::vector<Laid> laid;
    float all = 0;
    for (const Crews::Crew& crew : crews_) {
        Laid l;
        l.meta = rowsOf(fitLines(g, toW(Crews::metaLine(crew)), smallFont, room));
        // (the text is one line of words: broken between them alone)
        l.text = rowsOf(fitLines(g, toW(crew.text), textFont, room, L"\n"));
        const float lastBase = scaleF(66) + smallStep * (float)(l.meta.size() - 1) + textStep * (float)(l.text.size() - 1);
        l.height = lastBase + scaleF(12 + 26 + 14);
        all += l.height + (laid.empty() ? 0.0f : scaleF(CREW_GAP));
        laid.push_back(std::move(l));
    }
    const float scrollMost = (std::max)(0.0f, all - (listBottom - listTop));
    crewScroll_ = std::clamp(crewScroll_, 0.0f, scrollMost);

    // their ages by the service's clock, counted on since it answered
    const long long now =
        crewsClock_ + (long long)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - crewsAt_).count();
    const Gdiplus::RectF view(0.0f, std::round(listTop), (float)cw, std::round(listBottom) - std::round(listTop));
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(view);
    float y = listTop - crewScroll_;
    for (size_t i = 0; i < crews_.size(); i++) {
        const Crews::Crew& crew = crews_[i];
        const Laid& l = laid[i];
        const float cardTop = y;
        y += l.height + scaleF(CREW_GAP);
        if (cardTop + l.height < view.Y || cardTop > view.GetBottom()) continue;
        mainscanCard(g, Gdiplus::RectF(cardX, cardTop, cardW, l.height), px);
        // the handle, and how long ago at the right
        const std::wstring ago = toW(Crews::agoWords(now - crew.posted));
        const float agoW = lineWidth(g, ago, smallFont);
        sayRight(ago, smallFont, faintBrush, inkR, cardTop + scaleF(25));
        {
            const float lead = lineLead(nameFont);
            Gdiplus::StringFormat cut;
            cut.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            cut.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            g.DrawString(toW(crew.handle).c_str(), -1, &nameFont,
                         Gdiplus::RectF(inkL - lead, std::round(cardTop + scaleF(25) - fontAscent(nameFont)),
                                        (std::max)(scaleF(40), room - agoW - scaleF(12)) + 2 * lead,
                                        std::ceil(nameFont.GetSize() * 1.4f)),
                         &cut, &textBrush);
        }
        // ship, place, time zone; the text
        float base = cardTop + scaleF(43);
        for (const std::wstring& row : l.meta) {
            say(row, smallFont, dimBrush, inkL, base);
            base += smallStep;
        }
        base += scaleF(66 - 43) - smallStep;
        for (const std::wstring& row : l.text) {
            say(row, textFont, textBrush, inkL, base);
            base += textStep;
        }
        // the Discord name - with Discord's mark -, Copy handle, Report
        const float buttonsY = base - textStep + scaleF(12), buttonH = scaleF(26);
        const std::wstring discord = toW(crew.discord);
        const float nameW = lineWidth(g, discord, buttonFont);
        const Gdiplus::RectF nameButton(left, buttonsY, std::round(nameW) + scaleF(28 + 18), buttonH);
        const bool nameHot = isHot(hoverMain_, nameButton) && view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
        drawButton(g, nameButton, L"", buttonFont, ButtonKind::Secondary, nameHot, radius);
        {
            const Gdiplus::Color ink = nameHot ? COL_TEXT : tint(COL_TEXT, 215);
            const float markS = scaleF(12);
            const float markX = nameButton.X + (nameButton.Width - (markS + scaleF(6) + nameW)) / 2.0f;
            discordMark(g, markX, nameButton.Y + (buttonH - markS) / 2.0f, markS, COL_TEXT_DIM);
            const float capMiddle = inkMiddle(L"H", markFamily(), Gdiplus::FontStyleRegular, scaleF(Type::BODY));
            Gdiplus::SolidBrush inkBrush(ink);
            g.DrawString(discord.c_str(), -1, &buttonFont,
                         Gdiplus::PointF(markX + markS + scaleF(6) - lineLead(buttonFont),
                                         std::round(nameButton.Y + buttonH / 2.0f - capMiddle)),
                         &oneLine, &inkBrush);
        }
        const float copyW = std::round(lineWidth(g, L"Copy handle", buttonFont)) + scaleF(28);
        const Gdiplus::RectF copyButton(nameButton.GetRight() + scaleF(8), buttonsY, copyW, buttonH);
        drawButton(g, copyButton, L"Copy handle", buttonFont, ButtonKind::Secondary,
                   isHot(hoverMain_, copyButton) && view.Contains((float)hoverMain_.x, (float)hoverMain_.y), radius);
        sayRight(L"Report", smallFont, faintBrush, inkR, buttonsY + scaleF(17));
    }
    g.Restore(unclipped);
    // more above: the cards come in under the tabs out of the page's own
    // colour, as they go out at its foot - no card cut off by a hard edge
    if (crewScroll_ > 0.5f) {
        const float fadeH = (std::min)(scaleF(24), view.Height);
        const Gdiplus::RectF fade(0.0f, view.Y, (float)cw, fadeH);
        Gdiplus::LinearGradientBrush shade(Gdiplus::RectF(fade.X, fade.Y - 2, fade.Width, fadeH + 3), COL_BG,
                                           tint(COL_BG, 0), Gdiplus::LinearGradientModeVertical);
        g.FillRectangle(&shade, fade);
    }
    if (crewScroll_ < scrollMost - 0.5f) {
        const float fadeH = (std::min)(scaleF(40), view.Height);
        const Gdiplus::RectF fade(0.0f, view.GetBottom() - fadeH, (float)cw, fadeH);
        Gdiplus::LinearGradientBrush shade(Gdiplus::RectF(fade.X, fade.Y - 1, fade.Width, fadeH + 3), tint(COL_BG, 0),
                                           COL_BG, Gdiplus::LinearGradientModeVertical);
        g.FillRectangle(&shade, fade);
    }
}

}  // namespace SCMiner
