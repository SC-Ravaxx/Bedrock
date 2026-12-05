// The Community page of the main window: Bedrock's Discord, the crews
// looking for others to play with (Crews.h) and, under its own tab, the
// Feedback page (FeedbackPage.cpp). The Discord link's state, its rep on
// the crews and their newest reasons too (DiscordLink.h); its form is
// LinkForm.cpp's.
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
constexpr UINT COPIED_MS = 2000;    // how long a copied name says "Copied"
constexpr float TITLE_ROW = 20.0f;  // a named crew's title over its handle's row

// A check mark `size` pixels square from (x, y), in `ink`: a linked
// Discord account's
void checkMark(Gdiplus::Graphics& g, float x, float y, float size, const Gdiplus::Color& ink) {
    Gdiplus::Pen pen(ink, (std::max)(1.5f, size / 6.0f));
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    const Gdiplus::PointF stroke[] = {Gdiplus::PointF(x + size * 0.12f, y + size * 0.55f),
                                      Gdiplus::PointF(x + size * 0.40f, y + size * 0.82f),
                                      Gdiplus::PointF(x + size * 0.90f, y + size * 0.20f)};
    g.DrawLines(&pen, stroke, 3);
}

}  // namespace

void MinerGUI::setCrewHandle(const std::string& handle) {
    if (handle == crewHandle_) return;
    crewHandle_ = handle;
    if (communityPage_) askOwnLink();   // (the game came up with the page open)
}

void MinerGUI::crewsAnswered(const Crews::List& list, Crews::Outcome outcome) {
    crewsOutcome_ = outcome;
    if (outcome == Crews::Outcome::Done && list.read) {
        // as it came: what is shown of it is Crews::others'
        crews_ = list.crews;
        // the player's own crew as the service lists it now (its end after
        // an extend)
        for (const Crews::Crew& crew : list.crews) {
            if (!ownCrew_.id.empty() && crew.id == ownCrew_.id) ownCrew_ = crew;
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
        // (off the list since the click, whatever came of it)
    } else if (answer.what == "post") {
        if (answer.outcome == O::Done) {
            // listed - in place of one listed before, which the service
            // ended: the form goes, the text with it, the name stays
            ownCrew_ = answer.crew;
            ownCrewEnded_ = false;
            ownCrewFailed_.clear();
            crewDiscord_ = answer.crew.discord;
            crewText_.set(U"");
            crewTitle_.set(U"");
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
            if (answer.what == "remove") Crews::went(ownCrew_, crewsOff_);
            else if (answer.ends > 0) ownCrew_.ends = answer.ends;
        } else if (answer.outcome == O::Gone || answer.outcome == O::NotYours) {
            // gone on the service's side - or, removed, as good as removed
            ownCrewEnded_ = answer.what != "remove";
            ownCrewFailed_.clear();
            Crews::went(ownCrew_, crewsOff_);
        } else if (answer.what == "extend" && answer.outcome == O::AtMost) {
            // at its 12 hours already: Extend goes off (Crews::extendable)
            ownCrew_.posted = ownCrew_.ends - Crews::MOST_HOURS * 3600LL;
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

long long MinerGUI::crewsNow() const {
    if (!crewsRead_) return (long long)std::time(nullptr);
    return crewsClock_ +
           (long long)std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - crewsAt_).count();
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
        askOwnLink();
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
    if (tab == communityTab_ || tab < 0 || tab > (fbAvailable_ ? 1 : 0)) return;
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
    linkForm_ = false;
    repOpen_.clear();
    Crews::List list;
    list.read = true;
    list.generated = now;
    list.crews = crews;
    crewsOff_.clear();
    crewsAnswered(list, Crews::Outcome::Done);
    crewScroll_ = 0.0f;
    pickCommunityTab(tab);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::crewsRefreshFailedForShot() {
    crewsOutcome_ = Crews::Outcome::NoConnection;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::crewCopiedForShot(const std::string& id, int what) {
    crewCopiedId_ = id;
    crewCopied_ = what;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::copyCrew(const std::string& id, int what) {
    for (const Crews::Crew& crew : crews_) {
        if (crew.id != id) continue;
        const std::string& words = what == 1 ? crew.discord : crew.handle;
        if (words.empty() || !putOnClipboard(hwnd_, toW(words))) return;
        crewCopiedId_ = id;
        crewCopied_ = what;
        if (hwnd_) {
            if (!headless_) SetTimer(hwnd_, TIMER_CREW_COPIED, COPIED_MS, nullptr);
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return;
    }
}

void MinerGUI::ownCrewForShot(const Crews::Crew& crew) {
    ownCrew_ = crew;
    ownCrewEnded_ = false;
    ownCrewFailed_.clear();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool MinerGUI::pressCommunity(HWND hwnd, float px, float py, bool shift) {
    // the post form, where it is up, before anything beside it
    if (crewFormUp() && pressCrewForm(hwnd, px, py, shift)) return true;
    if (joinRect_.Contains(px, py)) {
        if (!headless_) ShellExecuteW(hwnd, L"open", DISCORD_URL, nullptr, nullptr, SW_SHOWNORMAL);
        return true;
    }
    if (linkAccountRect_.Width > 0 && linkAccountRect_.Contains(px, py)) {
        openLinkForm();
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
    // the crews' own buttons - a Discord name and Copy handle copy, Report
    // takes the crew off the list at once and for the session; the
    // player's Extend and Remove; a rep unfolds its reasons - where the
    // list shows
    if (communityTab_ != 0 || crewForm_ || linkForm_) return false;
    for (const CrewHit& hit : crewHits_) {
        if (!hit.rect.Contains(px, py)) continue;
        const CrewHit picked = hit;   // (the page is drawn anew under it)
        if (picked.kind == 1 || picked.kind == 2) copyCrew(picked.id, picked.kind);
        if (picked.kind == 3) {
            crewsOff_.insert(picked.id);
            if (crewCalls_.report) crewCalls_.report(picked.id);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        if (picked.kind == 4 && Crews::extendable(ownCrew_) && crewCalls_.own) crewCalls_.own("extend");
        if (picked.kind == 5 && crewCalls_.own) crewCalls_.own("remove");
        if (picked.kind == 7) joinVoice(picked.id);
        if (picked.kind == 8) openLinkForm();
        if (picked.kind == 6) {
            if (!ownCrew_.id.empty() && picked.id == ownCrew_.id) {
                toggleRep(ownCrew_);
            } else {
                for (const Crews::Crew& crew : crews_) {
                    if (crew.id != picked.id) continue;
                    toggleRep(crew);
                    break;
                }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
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
    const std::wstring channels = L"#crew-finder  \u00B7  #help  \u00B7  #ideas";
    drawOnBaseline(g, channels, smallFont, dimBrush, wordsX, top + scaleF(43));
    joinRect_ = Gdiplus::RectF(card.GetRight() - scaleF(14 + 72), top + scaleF(15), scaleF(72), scaleF(30));
    drawButton(g, joinRect_, L"Join", buttonFont, ButtonKind::Secondary, isHot(hoverMain_, joinRect_), radius);
    drawLinkPlace(g, wordsX + lineWidth(g, channels, smallFont) + scaleF(16));

    // ---- the tabs, the crews with their count; Post your crew beside them
    const float tabsY = top + scaleF(72);
    // (no Feedback tab where the build has no refinery service's address)
    std::vector<Segment> segs(fbAvailable_ ? 2 : 1);
    // (the player's own among them, as the service lists it)
    const size_t listed = Crews::others(crews_, crewsOff_, ownCrew_.id).size() + (ownCrew_.id.empty() ? 0 : 1);
    segs[0].text = listed == 0 ? std::wstring(L"Crews") : L"Crews " + std::to_wstring(listed);
    if (fbAvailable_) segs[1].text = L"Feedback";
    segs[(size_t)communityTab_].on = true;
    communityTabRects_ =
        drawSegmented(g, left - scaleF(2), tabsY, scaleF(28), segs, buttonFont, figureFont, scaleF(10), px, hoverMain_);
    postCrewRect_ = Gdiplus::RectF();
    if (communityTab_ == 0 && !crewForm_ && !linkForm_ && ownCrew_.id.empty()) {
        const float w = std::round(lineWidth(g, L"Post your crew", buttonFont)) + scaleF(28);
        postCrewRect_ = Gdiplus::RectF(card.GetRight() - w, tabsY, w, scaleF(28));
        drawButton(g, postCrewRect_, L"Post your crew", buttonFont, ButtonKind::Primary, isHot(hoverMain_, postCrewRect_),
                   radius);
    }

    // ---- under them the tab's own: the feedback, or the crews - or the
    // post form in their place (the crews' buttons only where they show)
    crewHits_.clear();
    if (communityTab_ == 1) drawFeedbackPage(g, cw, ch);
    else if (linkForm_) drawLinkForm(g, cw, ch);
    else if (crewForm_) drawCrewForm(g, cw, ch);
    else drawCrews(g, cw, ch);
}

void MinerGUI::drawCrews(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font pillFont(&markFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font repFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = M + scaleF(6), right = (float)cw - M - scaleF(6);
    // the ink inside a card: a little in from where its controls start
    const float inkL = left + scaleF(2), inkR = right - scaleF(3), room = inkR - inkL;
    const float radius = scaleF(R_CONTROL);
    const float listBottom = (float)ch - scaleF(12);
    const float smallStep = scaleF(15), textStep = std::round(scaleF(16));
    crewHits_.clear();

    // the service's clock now; the player's crew gone once its time is up
    const long long now = crewsNow();
    if (!ownCrew_.id.empty() && ownCrew_.ends > 0 && now >= ownCrew_.ends) {
        Crews::went(ownCrew_, crewsOff_);
        ownCrewEnded_ = true;
        ownCrewFailed_.clear();
    }
    const bool own = !ownCrew_.id.empty();
    const std::vector<Crews::Crew> shown = Crews::others(crews_, crewsOff_, ownCrew_.id);

    // ---- quiet lines over the list: the player's crew ended; the list not
    // updated this time - the one before stays
    std::vector<std::wstring> notes;
    if (ownCrewEnded_) notes.push_back(L"Your crew ended");
    if (crewsRead_ && crewsOutcome_ != Crews::Outcome::Done) {
        for (const std::wstring& row :
             fittedRows(fitLines(g, L"Can't update crews  \u00B7  Bedrock tries again in a minute.", smallFont, room))) {
            notes.push_back(row);
        }
    }
    float listTop = (float)scale(LY_COMMUNITY);
    for (size_t k = 0; k < notes.size(); k++) {
        drawOnBaseline(g, notes[k], smallFont, dimBrush, inkL, listTop + scaleF(11) + smallStep * (float)k);
    }
    if (!notes.empty()) listTop += scaleF(22) + smallStep * (float)(notes.size() - 1);

    // ---- nothing to list: a card saying so, and why where it is not known
    if (shown.empty() && !own) {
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
            for (const std::wstring& row : fittedRows(fitLines(g, line, smallFont, room))) rows.push_back(row);
        }
        const float h = rows.empty() ? scaleF(40) : scaleF(43 + 20) + smallStep * (float)(rows.size() - 1);
        mainscanCard(g, Gdiplus::RectF(cardX, listTop, cardW, h), px);
        drawOnBaseline(g, head, nameFont, textBrush, inkL, listTop + scaleF(25));
        for (size_t k = 0; k < rows.size(); k++) {
            drawOnBaseline(g, rows[k], smallFont, dimBrush, inkL, listTop + scaleF(43) + smallStep * (float)k);
        }
        crewScroll_ = 0.0f;
        return;
    }

    // ---- the cards: the player's own on top, the others newest first,
    // each as tall as its lines
    struct Laid {
        const Crews::Crew* crew = nullptr;
        bool own = false;
        std::vector<std::wstring> meta, text, status, hint;
        float height = 0;
        // its rep unfolded under it: the handle's link as asked and each
        // reason's lines - or no answer came; how tall that is (0: folded)
        const DiscordLink::State* link = nullptr;
        std::vector<std::vector<std::wstring>> reasons;
        bool repFailed = false;
        float panel = 0;
    };
    // the unfolded reasons: a vote's value in a column of its own, the
    // giver, the age and the reason's lines beside it
    const float valueColumn = (std::max)(lineWidth(g, toW(DiscordLink::valueWords(1)), repFont),
                                         lineWidth(g, toW(DiscordLink::valueWords(-1)), repFont)) -
                              2 * lineLead(repFont) + scaleF(10);
    const float reasonRoom = (right - left) - scaleF(12 + 12) - valueColumn;
    const auto unfold = [&](Laid& l) {
        if (repOpen_.empty() || repOpen_ != l.crew->id) return;
        const std::string key = DiscordLink::handleKey(l.crew->handle);
        const auto known = repStates_.find(key);
        if (repFailed_.count(key)) {
            l.repFailed = true;
            l.panel = scaleF(20 + 12);
        } else if (known != repStates_.end() && known->second.linked && !known->second.recent.empty()) {
            l.link = &known->second;
            float h = scaleF(20 + 12);
            for (size_t k = 0; k < l.link->recent.size(); k++) {
                l.reasons.push_back(fittedRows(fitLines(g, toW(l.link->recent[k].reason), smallFont, reasonRoom, L"\n")));
                h += (k > 0 ? smallStep + scaleF(7) : 0.0f) + smallStep * (float)l.reasons.back().size();
            }
            l.panel = h;
        }
        if (l.panel > 0) l.height += l.panel + scaleF(10);
    };
    // a named crew's title row, over its handle's
    const auto titleRow = [&](const Crews::Crew& crew) { return crew.name.empty() ? 0.0f : scaleF(TITLE_ROW); };
    std::vector<Laid> laid;
    float all = 0;
    const auto lay = [&](const Crews::Crew& crew, bool mine) {
        Laid l;
        l.crew = &crew;
        l.own = mine;
        l.meta = fittedRows(fitLines(g, toW(Crews::metaLine(crew)), smallFont, room));
        // (the text is one line of words: broken between them alone)
        l.text = fittedRows(fitLines(g, toW(crew.text), textFont, room, L"\n"));
        const float lastBase = titleRow(crew) + scaleF(66) + smallStep * (float)(l.meta.size() - 1) +
                               textStep * (float)(l.text.size() - 1);
        if (mine) {
            // where it is shown and how long still - or what did not go
            std::wstring status;
            if (ownCrewFailed_ == "extend") {
                status = ownCrewOutcome_ == Crews::Outcome::NoConnection ? L"Not extended - no connection. Try again."
                                                                         : L"Not extended - try again.";
            } else if (ownCrewFailed_ == "remove") {
                status = ownCrewOutcome_ == Crews::Outcome::NoConnection ? L"Not removed - no connection. Try again."
                                                                         : L"Not removed - try again.";
            } else {
                status = L"In Bedrock and #crew-finder  \u00B7  " + toW(Crews::endsWords(crew.ends - now));
            }
            l.status = fittedRows(fitLines(g, status, smallFont, room));
            // no voice channel for it while its handle is not linked
            if (ownWantsLink()) l.hint = fittedRows(fitLines(g, L"Link your account to get a voice channel", smallFont, room));
            l.height = lastBase + scaleF(21) + smallStep * (float)(l.status.size() + l.hint.size() - 1) +
                       scaleF(13 + 30 + 14);
        } else {
            l.height = lastBase + scaleF(12 + 26 + 14);
        }
        unfold(l);
        all += l.height + (laid.empty() ? 0.0f : scaleF(CREW_GAP));
        laid.push_back(std::move(l));
    };
    if (own) lay(ownCrew_, true);
    for (const Crews::Crew& crew : shown) lay(crew, false);
    const float scrollMost = (std::max)(0.0f, all - (listBottom - listTop));
    crewScroll_ = std::clamp(crewScroll_, 0.0f, scrollMost);

    const Gdiplus::RectF view(0.0f, std::round(listTop), (float)cw, std::round(listBottom) - std::round(listTop));
    const auto hot = [&](const Gdiplus::RectF& r) {
        return isHot(hoverMain_, r) && view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
    };
    // a crew's button, kept for its click where it shows (the view spans
    // the page: only its top and bottom cut a button)
    const auto hit = [&](int kind, const std::string& id, const Gdiplus::RectF& r) {
        const float top = (std::max)(r.Y, view.Y), bottom = (std::min)(r.GetBottom(), view.GetBottom());
        if (bottom > top) crewHits_.push_back(CrewHit{kind, id, Gdiplus::RectF(r.X, top, r.Width, bottom - top)});
    };
    // a crew's rep unfolded: its newest reasons in a panel of their own
    // under its buttons, a tone under the card - or why there are none
    const auto drawReasons = [&](const Laid& l, float panelTop) {
        if (l.panel <= 0) return;
        const Gdiplus::RectF panel(left, panelTop, right - left, l.panel);
        fillRoundRect(g, panel, radius, COL_BG);
        const float valueX = panel.X + scaleF(12), wordsX = valueX + valueColumn;
        float base = panelTop + scaleF(20);
        if (l.repFailed) {
            drawOnBaseline(g, L"No connection. Try again.", smallFont, dimBrush, valueX, base);
            return;
        }
        for (size_t k = 0; l.link && k < l.link->recent.size() && k < l.reasons.size(); k++) {
            const DiscordLink::Reason& reason = l.link->recent[k];
            if (k > 0) base += smallStep + scaleF(7);
            Gdiplus::SolidBrush valueBrush(reason.value < 0 ? COL_RED : COL_GREEN);
            drawOnBaseline(g, toW(DiscordLink::valueWords(reason.value)), repFont, valueBrush, valueX, base);
            drawOnBaseline(g, toW(reason.giver) + L"  \u00B7  " + toW(DiscordLink::ageWords(now - reason.at)), smallFont,
                           dimBrush, wordsX, base);
            for (const std::wstring& row : l.reasons[k]) {
                base += smallStep;
                drawOnBaseline(g, row, smallFont, textBrush, wordsX, base);
            }
        }
    };
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(view);
    float y = listTop - crewScroll_;
    for (const Laid& l : laid) {
        const Crews::Crew& crew = *l.crew;
        const float cardTop = y;
        y += l.height + scaleF(CREW_GAP);
        if (cardTop + l.height < view.Y || cardTop > view.GetBottom()) continue;
        const Gdiplus::RectF card(cardX, cardTop, cardW, l.height);
        mainscanCard(g, card, px);
        float headRoom = room;
        if (l.own) {
            // the player's own: a breath of amber and its bar, LISTED where
            // the others say how long ago
            fillRoundRect(g, card, scaleF(R_CARD), tint(COL_ACCENT, 9));
            edgeBar(g, card, scaleF(R_CARD), scaleF(3), COL_ACCENT);
            const std::wstring listedWord = L"LISTED";
            const float pillW = std::round(lineWidth(g, listedWord, pillFont) - pillFont.GetSize() / 3.0f) + scaleF(18);
            const Gdiplus::RectF pill(inkR + px - pillW, cardTop + scaleF(12), pillW, scaleF(18));
            fillRoundRect(g, pill, pill.Height / 2.0f, tint(COL_GREEN, 28));
            Gdiplus::SolidBrush pillBrush(COL_GREEN);
            const float lead = lineLead(pillFont);
            g.DrawString(listedWord.c_str(), -1, &pillFont,
                         Gdiplus::RectF(pill.X - lead, std::round(cardTop + scaleF(25) - fontAscent(pillFont)),
                                        pill.Width + 2 * lead, std::ceil(pillFont.GetSize() * 1.4f)),
                         &centred, &pillBrush);
            headRoom = room - pillW - scaleF(12);
        } else {
            // how long ago, at the right
            const std::wstring ago = toW(Crews::agoWords(now - crew.posted));
            drawOnBaselineRight(g, ago, smallFont, faintBrush, inkL, inkR, cardTop + scaleF(25));
            headRoom = room - lineWidth(g, ago, smallFont) - scaleF(12);
        }
        // a named crew: its name the card's title in that row, cut short
        // where it meets what stands at the right - its handle's row under
        // it, the row's whole width the handle's
        const float rowTop = cardTop + titleRow(crew);
        if (!crew.name.empty()) {
            const float lead = lineLead(nameFont);
            Gdiplus::StringFormat cut;
            cut.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            cut.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            g.DrawString(toW(crew.name).c_str(), -1, &nameFont,
                         Gdiplus::RectF(inkL - lead, std::round(cardTop + scaleF(25) - fontAscent(nameFont)),
                                        (std::max)(scaleF(40), headRoom) + 2 * lead, std::ceil(nameFont.GetSize() * 1.4f)),
                         &cut, &textBrush);
            headRoom = room;
        }
        // a linked handle's rep, where it has any: after the handle, which
        // gives it room; a click unfolds the newest reasons under the card
        if (crew.linked && DiscordLink::repShown(crew.rep)) {
            const std::wstring plus = toW(DiscordLink::plusWords(crew.rep)), minus = toW(DiscordLink::minusWords(crew.rep));
            const float lead = lineLead(repFont);
            const float plusW = plus.empty() ? 0.0f : lineWidth(g, plus, repFont) - 2 * lead;
            const float minusW = minus.empty() ? 0.0f : lineWidth(g, minus, repFont) - 2 * lead;
            const float between = plus.empty() || minus.empty() ? 0.0f : scaleF(6);
            const float pillW = std::round(plusW + between + minusW + scaleF(16));
            headRoom -= pillW + scaleF(8);
            const float handleW = lineWidth(g, toW(crew.handle), nameFont) - 2 * lineLead(nameFont);
            const Gdiplus::RectF pill(std::round(inkL + (std::min)(handleW, (std::max)(scaleF(40), headRoom)) + scaleF(8)),
                                      rowTop + scaleF(12), pillW, scaleF(18));
            fillRoundRect(g, pill, pill.Height / 2.0f, hot(pill) ? COL_HOVER : COL_CARD_HI);
            if (repOpen_ == crew.id) strokeRoundRect(g, pill, pill.Height / 2.0f, tint(COL_ACCENT, 220));
            const float figureTop = std::round(rowTop + scaleF(25) - fontAscent(repFont));
            float figureX = pill.X + scaleF(8);
            if (!plus.empty()) {
                Gdiplus::SolidBrush plusBrush(COL_GREEN);
                g.DrawString(plus.c_str(), -1, &repFont, Gdiplus::PointF(figureX - lead, figureTop), &oneLine, &plusBrush);
                figureX += plusW + between;
            }
            if (!minus.empty()) {
                Gdiplus::SolidBrush minusBrush(COL_RED);
                g.DrawString(minus.c_str(), -1, &repFont, Gdiplus::PointF(figureX - lead, figureTop), &oneLine, &minusBrush);
            }
            hit(6, crew.id, pill);
        }
        // the handle, cut short where it meets what stands at the right
        {
            const float lead = lineLead(nameFont);
            Gdiplus::StringFormat cut;
            cut.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            cut.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            g.DrawString(toW(crew.handle).c_str(), -1, &nameFont,
                         Gdiplus::RectF(inkL - lead, std::round(rowTop + scaleF(25) - fontAscent(nameFont)),
                                        (std::max)(scaleF(40), headRoom) + 2 * lead, std::ceil(nameFont.GetSize() * 1.4f)),
                         &cut, &textBrush);
        }
        // ship, place, time zone; the text
        float base = rowTop + scaleF(43);
        for (const std::wstring& row : l.meta) {
            drawOnBaseline(g, row, smallFont, dimBrush, inkL, base);
            base += smallStep;
        }
        base += scaleF(66 - 43) - smallStep;
        for (const std::wstring& row : l.text) {
            drawOnBaseline(g, row, textFont, textBrush, inkL, base);
            base += textStep;
        }
        base -= textStep;   // (the text's last line)
        if (l.own) {
            // where it is shown and how long still; Extend - off at its 12
            // hours -, Remove
            base += scaleF(21);
            const bool failed = !ownCrewFailed_.empty();
            Gdiplus::SolidBrush statusBrush(failed ? COL_YELLOW : COL_TEXT_DIM);
            for (const std::wstring& row : l.status) {
                drawOnBaseline(g, row, smallFont, statusBrush, inkL, base);
                base += smallStep;
            }
            // (no voice channel for it while its handle is not linked)
            for (const std::wstring& row : l.hint) {
                drawOnBaseline(g, row, smallFont, dimBrush, inkL, base);
                base += smallStep;
            }
            base -= smallStep;
            const float buttonsY = base + scaleF(13), buttonH = scaleF(30);
            const Gdiplus::RectF extend(left, buttonsY, scaleF(100), buttonH);
            const Gdiplus::RectF remove(left + scaleF(108), buttonsY, scaleF(100), buttonH);
            // its voice channel's Join voice - or Link account, which gets it
            // one - as wide as Extend and Remove at least
            const wchar_t* const third = !crew.voice.empty() ? L"Join voice" : !l.hint.empty() ? L"Link account" : nullptr;
            if (third) {
                const float thirdW = (std::max)(scaleF(100), std::round(lineWidth(g, third, buttonFont)) + scaleF(28));
                const Gdiplus::RectF button(remove.GetRight() + scaleF(8), buttonsY, thirdW, buttonH);
                drawButton(g, button, third, buttonFont, ButtonKind::Secondary, hot(button), radius);
                hit(crew.voice.empty() ? 8 : 7, crew.id, button);
            }
            if (Crews::extendable(crew)) {
                drawButton(g, extend, L"Extend", buttonFont, ButtonKind::Secondary, hot(extend), radius);
            } else {
                strokeRoundRect(g, extend, radius, COL_BORDER);
                g.DrawString(L"Extend", -1, &buttonFont, extend, &centred, &faintBrush);
            }
            drawButton(g, remove, L"Remove", buttonFont, ButtonKind::Danger, hot(remove), radius);
            hit(4, crew.id, extend);
            hit(5, crew.id, remove);
            drawReasons(l, buttonsY + buttonH + scaleF(10));
            continue;
        }
        // the Discord name - with Discord's mark -, Copy handle, Join voice
        // where the crew has a voice channel, Report
        const float buttonsY = base + scaleF(12), buttonH = scaleF(26);
        const std::wstring discord = toW(crew.discord);
        const float reportW = lineWidth(g, L"Report", smallFont) - 2 * lineLead(smallFont);
        const Gdiplus::RectF report(inkR - reportW - scaleF(6), buttonsY, reportW + scaleF(9), buttonH);
        const float copyW = std::round(lineWidth(g, L"Copy handle", buttonFont)) + scaleF(28);
        const float voiceW = crew.voice.empty() ? 0.0f : std::round(lineWidth(g, L"Join voice", buttonFont)) + scaleF(28);
        // (a linked account's name with a check after it)
        const float checkS = crew.linked ? scaleF(10) : 0.0f, checkGap = crew.linked ? scaleF(4) : 0.0f;
        // the name cut short where the row would run into Report
        const float nameRoom = report.X - scaleF(8) - left - (copyW + scaleF(8)) - (voiceW > 0 ? voiceW + scaleF(8) : 0.0f) -
                               (checkGap + checkS + scaleF(28 + 18));
        const float fullW = lineWidth(g, discord, buttonFont);
        const bool nameCut = fullW > nameRoom;
        const float nameW = nameCut ? (std::max)(scaleF(24), std::floor(nameRoom)) : fullW;
        const Gdiplus::RectF nameButton(left, buttonsY, std::round(nameW + checkGap + checkS) + scaleF(28 + 18), buttonH);
        const bool nameHot = hot(nameButton);
        drawButton(g, nameButton, crewCopied_ == 1 && crewCopiedId_ == crew.id ? L"Copied" : L"", buttonFont,
                   ButtonKind::Secondary, nameHot, radius);
        if (crewCopied_ != 1 || crewCopiedId_ != crew.id) {
            const Gdiplus::Color ink = nameHot ? COL_TEXT : tint(COL_TEXT, 215);
            const float markS = scaleF(12);
            const float markX = nameButton.X + (nameButton.Width - (markS + scaleF(6) + nameW + checkGap + checkS)) / 2.0f;
            discordMark(g, markX, nameButton.Y + (buttonH - markS) / 2.0f, markS, COL_TEXT_DIM);
            const float capMiddle = inkMiddle(L"H", markFamily(), Gdiplus::FontStyleRegular, scaleF(Type::BODY));
            Gdiplus::SolidBrush inkBrush(ink);
            if (!nameCut) {
                g.DrawString(discord.c_str(), -1, &buttonFont,
                             Gdiplus::PointF(markX + markS + scaleF(6) - lineLead(buttonFont),
                                             std::round(nameButton.Y + buttonH / 2.0f - capMiddle)),
                             &oneLine, &inkBrush);
            } else {
                Gdiplus::StringFormat shortened;
                shortened.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                shortened.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
                g.DrawString(discord.c_str(), -1, &buttonFont,
                             Gdiplus::RectF(markX + markS + scaleF(6) - lineLead(buttonFont),
                                            std::round(nameButton.Y + buttonH / 2.0f - capMiddle), nameW,
                                            std::ceil(buttonFont.GetSize() * 1.4f)),
                             &shortened, &inkBrush);
            }
            if (crew.linked) {
                checkMark(g, markX + markS + scaleF(6) + nameW - 2 * lineLead(buttonFont) + checkGap,
                          nameButton.Y + (buttonH - checkS) / 2.0f, checkS, COL_GREEN);
            }
        }
        const Gdiplus::RectF copyButton(nameButton.GetRight() + scaleF(8), buttonsY, copyW, buttonH);
        drawButton(g, copyButton, crewCopied_ == 2 && crewCopiedId_ == crew.id ? L"Copied" : L"Copy handle", buttonFont,
                   ButtonKind::Secondary, hot(copyButton), radius);
        if (voiceW > 0) {
            const Gdiplus::RectF voiceButton(copyButton.GetRight() + scaleF(8), buttonsY, voiceW, buttonH);
            drawButton(g, voiceButton, L"Join voice", buttonFont, ButtonKind::Secondary, hot(voiceButton), radius);
            hit(7, crew.id, voiceButton);
        }
        // Report: its words, a little brighter under the pointer
        Gdiplus::SolidBrush reportBrush(hot(report) ? COL_TEXT_DIM : COL_TEXT_FAINT);
        drawOnBaselineRight(g, L"Report", smallFont, reportBrush, inkL, inkR, buttonsY + scaleF(17));
        hit(1, crew.id, nameButton);
        hit(2, crew.id, copyButton);
        hit(3, crew.id, report);
        drawReasons(l, buttonsY + buttonH + scaleF(10));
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

// ---- the Discord link (DiscordLink.h) ---------------------------------------
// Link account on the Discord card opens the link form (LinkForm.cpp); the
// player's handle linked, LINKED and the account's name stand in its place
// and the post form goes with that name. A linked crew's rep, clicked,
// unfolds its handle's newest reasons under it - asked anew at each click.

void MinerGUI::setCommunity(bool available) {
    if (communityAvailable_ == available) return;
    communityAvailable_ = available;
    if (!available && communityPage_) toScanPage();
    railRepaint();   // the rail has its entry, or has it no more
}

bool MinerGUI::ownLinked() const {
    return ownLink_.read && ownLink_.linked && Crews::handleFits(crewHandle_) &&
           DiscordLink::sameHandle(ownLink_.handle, crewHandle_);
}

bool MinerGUI::ownWantsLink() const {
    return !ownCrew_.id.empty() && !ownCrew_.name.empty() && ownCrew_.voice.empty() && !ownCrew_.linked && !ownLinked();
}

void MinerGUI::joinVoice(const std::string& id) {
    // the crew's voice link as the list gave it: Discord's invite alone
    // (Crews::voiceFits), opened in the browser as Join opens the server's
    const Crews::Crew* crew = !ownCrew_.id.empty() && ownCrew_.id == id ? &ownCrew_ : nullptr;
    for (const Crews::Crew& listed : crews_) {
        if (!crew && listed.id == id) crew = &listed;
    }
    if (!crew || !Crews::voiceFits(crew->voice)) return;
    if (!headless_) ShellExecuteW(hwnd_, L"open", toW(crew->voice).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

std::string MinerGUI::crewDiscordSent() const {
    return ownLinked() ? ownLink_.discord : Chars::toUtf8(crewName_.text());
}

void MinerGUI::askOwnLink() {
    if (linkCalls_.ask && Crews::handleFits(crewHandle_)) linkCalls_.ask(crewHandle_);
}

void MinerGUI::toggleRep(const Crews::Crew& crew) {
    if (repOpen_ == crew.id) {
        repOpen_.clear();
        return;
    }
    repOpen_ = crew.id;
    // asked anew: the reasons as they are now (those asked before show meanwhile)
    repFailed_.erase(DiscordLink::handleKey(crew.handle));
    if (linkCalls_.ask) linkCalls_.ask(crew.handle);
}

void MinerGUI::linkAnswered(const DiscordLink::Sent& sent) {
    if (sent.outcome == DiscordLink::Outcome::Linked) {
        // linked: the form goes, the code with it, and the card says so at
        // once - the handle's link as asked after it follows
        ownLink_ = DiscordLink::State{};
        ownLink_.read = true;
        ownLink_.linked = true;
        ownLink_.handle = sent.link.handle;
        ownLink_.discord = sent.link.discord;
        ownLink_.rep = sent.link.rep;
        linkCode_.set(U"");
        linkState_ = LinkSendState::Idle;
        closeLinkForm();
    } else if (linkState_ == LinkSendState::Linking) {
        linkState_ = LinkSendState::Refused;
        linkRefusal_ = sent;
    }
    if (hwnd_ && communityPage_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::linkStateAnswered(const std::string& handle, const DiscordLink::State& state) {
    const std::string key = DiscordLink::handleKey(handle);
    if (state.read) {
        repStates_[key] = state;
        repFailed_.erase(key);
        if (DiscordLink::sameHandle(handle, crewHandle_)) ownLink_ = state;
    } else {
        repFailed_.insert(key);
    }
    if (hwnd_ && communityPage_) InvalidateRect(hwnd_, nullptr, FALSE);
}

// Beside Join: Link account - or, the player's handle linked, a check,
// LINKED and the account's name, from `least` on at most (the name cut
// short where it would run into the card's words)
void MinerGUI::drawLinkPlace(Gdiplus::Graphics& g, float least) {
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font stateFont(&markFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    linkAccountRect_ = Gdiplus::RectF();
    if (!ownLinked()) {
        const float w = std::round(lineWidth(g, L"Link account", buttonFont)) + scaleF(28);
        linkAccountRect_ = Gdiplus::RectF(joinRect_.X - scaleF(8) - w, joinRect_.Y, w, joinRect_.Height);
        drawButton(g, linkAccountRect_, L"Link account", buttonFont, ButtonKind::Secondary,
                   isHot(hoverMain_, linkAccountRect_), scaleF(R_CONTROL));
        return;
    }
    const std::wstring word = L"LINKED", rest = L"  \u00B7  " + toW(ownLink_.discord);
    const float lead = lineLead(stateFont);
    const float capMiddle = inkMiddle(L"H", markFamily(), Gdiplus::FontStyleRegular, scaleF(Type::SMALL));
    const float textTop = std::round(joinRect_.Y + joinRect_.Height / 2.0f - capMiddle);
    const float right = joinRect_.X - scaleF(14);
    const float checkS = scaleF(11), checkGap = scaleF(5);
    const float wordW = lineWidth(g, word, stateFont) - 2 * lead;
    float restW = lineWidth(g, rest, stateFont) - 2 * lead;
    const float restRoom = right - (least + checkS + checkGap + wordW);
    const bool cut = restW > restRoom;
    if (cut) restW = (std::max)(0.0f, restRoom);
    const float restX = right - restW, wordX = restX - wordW;
    checkMark(g, wordX - checkGap - checkS, joinRect_.Y + (joinRect_.Height - checkS) / 2.0f, checkS, COL_GREEN);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush wordBrush(COL_GREEN);
    Gdiplus::SolidBrush nameBrush(COL_TEXT_DIM);
    g.DrawString(word.c_str(), -1, &stateFont, Gdiplus::PointF(wordX - lead, textTop), &oneLine, &wordBrush);
    if (!cut) {
        g.DrawString(rest.c_str(), -1, &stateFont, Gdiplus::PointF(restX - lead, textTop), &oneLine, &nameBrush);
    } else if (restW > 0) {
        Gdiplus::StringFormat shortened;
        shortened.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        shortened.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        g.DrawString(rest.c_str(), -1, &stateFont,
                     Gdiplus::RectF(restX - lead, textTop, restW + 2 * lead, std::ceil(stateFont.GetSize() * 1.4f)),
                     &shortened, &nameBrush);
    }
}

void MinerGUI::ownLinkForShot(const DiscordLink::State& state) {
    ownLink_ = state;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::repOpenForShot(const std::string& crewId, const DiscordLink::State& state) {
    repOpen_ = crewId;
    repStates_.clear();
    repFailed_.clear();
    for (const Crews::Crew& crew : crews_) {
        if (crew.id != crewId) continue;
        if (state.read) repStates_[DiscordLink::handleKey(crew.handle)] = state;
        else repFailed_.insert(DiscordLink::handleKey(crew.handle));
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

}  // namespace SCMiner
