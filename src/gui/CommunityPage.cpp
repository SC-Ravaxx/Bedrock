// The Community page of the main window: Bedrock's Discord, the crews
// looking for others to play with (Crews.h) and, under its own tab, the
// Feedback page (FeedbackPage.cpp). The Discord link's state, its rep on
// the crews and their newest reasons too (DiscordLink.h); its form is
// LinkForm.cpp's.
#include "GuiInternal.h"
#include "Cockpit.h"
#include "Lang.h"

namespace SCMiner {

namespace K = cockpit;

// ---- the Community page -----------------------------------------------------
// At its head Bedrock's Discord, whose Join opens the invitation in the
// browser; under it two tabs. Crews lists the players looking for others,
// as Bedrock's service has them (setCrewCalls: the list asked when the page
// opens and every minute while the tab shows, never otherwise); Feedback is
// the Feedback page, drawn under the tabs.

namespace {

constexpr float CREW_GAP = 10.0f;   // between two crews' cards
constexpr float TITLE_ROW = 20.0f;  // a named crew's title over its handle's row

// The Discord panel, px at 100 % (the approved sheet, community_cockpit)
constexpr float DISCORD_H = 62.0f;       // the panel's height: the tabs stay where they were
constexpr float HEAD_MID = 16.5f;        // the middle of the head's buttons under the panel's top
constexpr float HEAD_INSET = 10.0f;      // the right button's right edge inside the panel
constexpr float JOIN_W = 64.0f;          // Join at least
constexpr float CHIPS_BASE = 52.0f;      // the channels' baseline under the panel's top
constexpr float BUTTON_GAP = 8.0f;       // between two buttons, between two chips
// ...and a crew's panel (MinerGUI::crewPlaces has its heights)
constexpr float FACT_GAP = 16.0f;        // from a fact to the next
constexpr float HEAD_ICON_ROOM = 22.0f;  // the kit's head: from its icon to its title
constexpr float HEAD_WORD_GAP = 12.0f;   // ...and before what stands at its right
constexpr float REP_PILL_TOP = 7.0f;     // the rep's pill in the head's band
constexpr float REP_PILL_H = 18.0f;
constexpr float CHECK_ROOM = 14.0f;      // a linked account's check after its name in the button

// The kit's "yours" mark on a whole panel (the player's own crew): the green
// tint inside its cut shape and the bar at its left, below the cut
void drawYoursMark(Gdiplus::Graphics& g, float px, const Gdiplus::RectF& r) {
    Gdiplus::GraphicsPath shape;
    K::addPanelShape(shape, px, r.X, r.Y, r.Width, r.Height);
    Gdiplus::SolidBrush face(K::yoursFace());
    g.FillPath(&face, &shape);
    const float cut = std::round(K::PANEL_CUT * px);
    Gdiplus::SolidBrush bar(COL_GREEN);
    g.FillRectangle(&bar, Gdiplus::RectF(std::round(r.X) + 1.0f, std::round(r.Y) + cut,
                                         (std::max)(1.0f, std::round(2 * px)), std::round(r.Height) - cut - 1.0f));
}

// A fact about a crew: its ship, place, time zone and a channel but LIVE
struct Fact {
    K::Sign icon;
    std::wstring words;
    float w = 0;   // as drawn, its icon with it
};

std::vector<Fact> crewFacts(const Crews::Crew& crew) {
    std::vector<Fact> facts;
    if (!crew.ship.empty()) facts.push_back({K::Icon::Ship, toW(crew.ship)});
    if (!crew.place.empty()) facts.push_back({K::Icon::Pin, toW(crew.place)});
    const std::string zone = Crews::zoneWords(crew.tz);
    if (!zone.empty()) facts.push_back({K::Icon::Clock, toW(zone)});
    if (!crew.channel.empty() && crew.channel != "LIVE") facts.push_back({K::Icon::None, toW(crew.channel)});
    return facts;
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
        // a sign of life)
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
        // the player's own: alive, removed
        if (answer.outcome == O::Done) {
            ownCrewFailed_.clear();
            if (answer.what == "remove") Crews::went(ownCrew_, crewsOff_);
            else if (answer.ends > 0) ownCrew_.ends = answer.ends;
        } else if (answer.outcome == O::Gone || answer.outcome == O::NotYours) {
            // gone on the service's side - or, removed, as good as removed
            ownCrewEnded_ = answer.what != "remove";
            ownCrewFailed_.clear();
            Crews::went(ownCrew_, crewsOff_);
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
    leaveShopsPage();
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

const wchar_t* MinerGUI::discordUrl() {
    return L"https://the-forsaken.org/bedrock/discord";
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
        if (!headless_) ShellExecuteW(hwnd, L"open", discordUrl(), nullptr, nullptr, SW_SHOWNORMAL);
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
    // player's Remove; a rep unfolds its reasons - where the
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
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = M + scaleF(6);
    const float radius = scaleF(R_CONTROL);
    const float top = (float)scale(LY_CONTEXT);

    drawDiscordPanel(g, cw);

    // ---- the tabs, the crews with their count; Post your crew beside them
    const float tabsY = top + scaleF(72);
    // (no Feedback tab where the build has no refinery service's address)
    std::vector<Segment> segs(fbAvailable_ ? 2 : 1);
    // (the player's own among them, as the service lists it)
    const size_t listed = Crews::others(crews_, crewsOff_, ownCrew_.id).size() + (ownCrew_.id.empty() ? 0 : 1);
    segs[0].text = listed == 0 ? std::wstring(tr(L"Crews")) : tr(L"Crews ") + std::to_wstring(listed);
    if (fbAvailable_) segs[1].text = tr(L"Feedback");
    segs[(size_t)communityTab_].on = true;
    communityTabRects_ =
        drawSegmented(g, left - scaleF(2), tabsY, scaleF(28), segs, buttonFont, figureFont, scaleF(10), px, hoverMain_);
    postCrewRect_ = Gdiplus::RectF();
    if (communityTab_ == 0 && !crewForm_ && !linkForm_ && ownCrew_.id.empty()) {
        const float w = std::round(lineWidth(g, tr(L"Post your crew"), buttonFont)) + scaleF(28);
        postCrewRect_ = Gdiplus::RectF(cardX + cardW - w, tabsY, w, scaleF(28));
        drawButton(g, postCrewRect_, tr(L"Post your crew"), buttonFont, ButtonKind::Primary, isHot(hoverMain_, postCrewRect_),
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

MinerGUI::CrewPlaces MinerGUI::crewPlaces(bool named, bool own, int factRows, int textRows, int statusRows) {
    CrewPlaces at;
    at.name = 51.0f;
    at.facts = at.name + (named ? TITLE_ROW : 0.0f);
    at.text = at.facts + 23.0f + 15.0f * (float)((std::max)(1, factRows) - 1);
    const float textEnd = at.text + 16.0f * (float)((std::max)(1, textRows) - 1);
    if (own) {
        at.status = textEnd + 21.0f;
        at.buttons = at.status + 15.0f * (float)((std::max)(1, statusRows) - 1) + 25.0f;
        at.height = at.buttons + 12.0f + 9.0f;
    } else {
        at.buttons = textEnd + 23.0f;
        at.height = at.buttons + 12.0f + 9.0f;
    }
    return at;
}

std::vector<int> MinerGUI::wrappedRows(const std::vector<float>& widths, float gap, float room) {
    std::vector<int> rows;
    int row = 0;
    float used = 0;
    for (const float w : widths) {
        if (used > 0 && used + gap + w > room) {
            row++;
            used = 0;
        }
        used += (used > 0 ? gap : 0.0f) + w;
        rows.push_back(row);
    }
    return rows;
}

void MinerGUI::drawCrews(Gdiplus::Graphics& g, int cw, int ch) {
    const float px = scaleF(1.0f);
    Gdiplus::Font textFont = K::font(K::Style::Body, px), smallFont = K::font(K::Style::Small, px);

    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    // inside a panel; the ink of the lines over the list and in a card
    const float inkL = cardX + scaleF(K::PANEL_PAD), inkR = cardX + cardW - scaleF(K::PANEL_PAD), room = inkR - inkL;
    const float listBottom = (float)ch - scaleF(12);
    const float smallStep = scaleF(15), textStep = scaleF(16);
    crewHits_.clear();

    // the service's clock now - the player's crew is not ended by it, only by
    // Remove, at the close, or when the service says it is gone
    const long long now = crewsNow();
    const bool own = !ownCrew_.id.empty();
    const std::vector<Crews::Crew> shown = Crews::others(crews_, crewsOff_, ownCrew_.id);

    // ---- quiet lines over the list: the player's crew ended; the list not
    // updated this time - the one before stays
    std::vector<std::wstring> notes;
    if (ownCrewEnded_) notes.push_back(tr(L"Your crew ended"));
    if (crewsRead_ && crewsOutcome_ != Crews::Outcome::Done) {
        for (const std::wstring& row :
             fittedRows(fitLines(g, tr(L"Can't update crews  \u00B7  Bedrock tries again in a minute."), smallFont, room))) {
            notes.push_back(row);
        }
    }
    float listTop = (float)scale(LY_COMMUNITY);
    for (size_t k = 0; k < notes.size(); k++) {
        K::text(g, px, inkL, listTop + scaleF(11) + smallStep * (float)k, notes[k], K::Style::Small, COL_TEXT_DIM);
    }
    if (!notes.empty()) listTop += scaleF(22) + smallStep * (float)(notes.size() - 1);

    // ---- nothing to list: a panel saying so, and why where it is not known
    if (shown.empty() && !own) {
        std::wstring head;
        std::vector<std::wstring> lines;
        if (crewsRead_) {
            head = tr(L"No crews right now");
            lines = {tr(L"Post yours, it also goes to #crew-finder on Discord."),
                     tr(L"Pick the Crew ping role there to hear when someone posts.")};
        } else if (crewsOutcome_ == Crews::Outcome::Done) {
            head = tr(L"Loading crews");
        } else {
            head = tr(L"Can't load crews");
            lines = {tr(L"Bedrock tries again in a minute.")};
        }
        std::vector<std::wstring> rows;
        for (const std::wstring& line : lines) {
            for (const std::wstring& row : fittedRows(fitLines(g, line, smallFont, room))) rows.push_back(row);
        }
        const float h = rows.empty() ? scaleF(40) : scaleF(43 + 20) + smallStep * (float)(rows.size() - 1);
        K::panel(g, px, cardX, listTop, cardW, h);
        K::text(g, px, inkL, listTop + scaleF(25), head, K::Style::Strong);
        for (size_t k = 0; k < rows.size(); k++) {
            K::text(g, px, inkL, listTop + scaleF(43) + smallStep * (float)k, rows[k], K::Style::Small, COL_TEXT_DIM);
        }
        crewScroll_ = 0.0f;
        return;
    }

    // ---- the panels: the player's own on top, the others newest first,
    // each as tall as its lines (crewPlaces)
    struct Laid {
        const Crews::Crew* crew = nullptr;
        bool own = false;
        std::vector<Fact> facts;
        std::vector<int> factRow;
        std::vector<std::wstring> text, status, hint;
        CrewPlaces at;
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
    const float valueColumn = (std::max)(K::textWidth(g, px, toW(DiscordLink::valueWords(1)), K::Style::Value),
                                         K::textWidth(g, px, toW(DiscordLink::valueWords(-1)), K::Style::Value)) +
                              scaleF(10);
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
                l.reasons.push_back(
                    fittedRows(fitLines(g, toW(l.link->recent[k].reason), smallFont, room - valueColumn, L"\n")));
                h += (k > 0 ? smallStep + scaleF(7) : 0.0f) + smallStep * (float)l.reasons.back().size();
            }
            l.panel = h;
        }
    };
    std::vector<Laid> laid;
    float all = 0;
    const auto lay = [&](const Crews::Crew& crew, bool mine) {
        Laid l;
        l.crew = &crew;
        l.own = mine;
        l.facts = crewFacts(crew);
        std::vector<float> widths;
        for (Fact& fact : l.facts) {
            fact.words = K::cut(g, px, fact.words, K::Style::Small, room - scaleF(20));
            fact.w = fact.icon ? K::iconValueWidth(g, px, fact.words) : K::textWidth(g, px, fact.words, K::Style::Small);
            widths.push_back(fact.w);
        }
        l.factRow = wrappedRows(widths, scaleF(FACT_GAP), room);
        // (the text is one line of words: broken between them alone)
        l.text = fittedRows(fitLines(g, toW(crew.text), textFont, room, L"\n"));
        if (mine) {
            // where it is shown - or what did not go
            std::wstring status;
            if (ownCrewFailed_ == "remove") {
                status = ownCrewOutcome_ == Crews::Outcome::NoConnection ? tr(L"Not removed - no connection. Try again.")
                                                                         : tr(L"Not removed - try again.");
            } else {
                status = tr(L"In Bedrock and #crew-finder");
            }
            l.status = fittedRows(fitLines(g, status, smallFont, room));
            // no voice channel for it while its handle is not linked
            if (ownWantsLink()) l.hint = fittedRows(fitLines(g, tr(L"Link your account to get a voice channel"), smallFont, room));
        }
        l.at = crewPlaces(!crew.name.empty(), mine, l.factRow.empty() ? 0 : l.factRow.back() + 1, (int)l.text.size(),
                          (int)(l.status.size() + l.hint.size()));
        l.height = scaleF(l.at.height);
        unfold(l);
        l.height += l.panel;
        all += l.height + (laid.empty() ? 0.0f : scaleF(CREW_GAP));
        laid.push_back(std::move(l));
    };
    if (own) lay(ownCrew_, true);
    for (const Crews::Crew& crew : shown) lay(crew, false);
    const float scrollMost = (std::max)(0.0f, all - (listBottom - listTop));
    crewScroll_ = std::clamp(crewScroll_, 0.0f, scrollMost);

    const Gdiplus::RectF view(0.0f, std::round(listTop), (float)cw, std::round(listBottom) - std::round(listTop));
    // the pointer for the list's controls: none where the view does not show
    const POINT pointer = view.Contains((float)hoverMain_.x, (float)hoverMain_.y) ? hoverMain_ : POINT{-1, -1};
    // a crew's button, kept for its click where it shows (the view spans
    // the page: only its top and bottom cut a button)
    const auto hit = [&](int kind, const std::string& id, const Gdiplus::RectF& r) {
        const float top = (std::max)(r.Y, view.Y), bottom = (std::min)(r.GetBottom(), view.GetBottom());
        if (bottom > top) crewHits_.push_back(CrewHit{kind, id, Gdiplus::RectF(r.X, top, r.Width, bottom - top)});
    };
    // a crew's rep unfolded: its newest reasons under a rule at its panel's
    // foot - or why there are none
    const auto drawReasons = [&](const Laid& l, float ruleY) {
        if (l.panel <= 0) return;
        K::rowRule(g, px, cardX, ruleY, cardW);
        const float wordsX = inkL + valueColumn;
        float base = ruleY + scaleF(20);
        if (l.repFailed) {
            K::text(g, px, inkL, base, tr(L"No connection. Try again."), K::Style::Small, COL_TEXT_DIM);
            return;
        }
        for (size_t k = 0; l.link && k < l.link->recent.size() && k < l.reasons.size(); k++) {
            const DiscordLink::Reason& reason = l.link->recent[k];
            if (k > 0) base += smallStep + scaleF(7);
            K::text(g, px, inkL, base, toW(DiscordLink::valueWords(reason.value)), K::Style::Value,
                    reason.value < 0 ? COL_RED : COL_GREEN);
            K::text(g, px, wordsX, base, toW(reason.giver) + L"  \u00B7  " + toW(DiscordLink::ageWords(now - reason.at)),
                    K::Style::Small, COL_TEXT_DIM);
            for (const std::wstring& row : l.reasons[k]) {
                base += smallStep;
                K::text(g, px, wordsX, base, row, K::Style::Small);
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
        K::panel(g, px, cardX, cardTop, cardW, l.height);
        if (l.own) drawYoursMark(g, px, Gdiplus::RectF(cardX, cardTop, cardW, l.height));

        // ---- the head: the handle, a linked one's rep after it, how long ago
        const bool rep = crew.linked && DiscordLink::repShown(crew.rep);
        const std::wstring plus = rep ? toW(DiscordLink::plusWords(crew.rep)) : L"";
        const std::wstring minus = rep ? toW(DiscordLink::minusWords(crew.rep)) : L"";
        const float plusW = K::textWidth(g, px, plus, K::Style::Count), minusW = K::textWidth(g, px, minus, K::Style::Count);
        const float between = plus.empty() || minus.empty() ? 0.0f : scaleF(6);
        const float pillW = rep ? std::round(plusW + between + minusW + scaleF(16)) : 0.0f;
        const std::wstring ago = l.own ? std::wstring() : shownW(Crews::agoWords(now - crew.posted));
        const float handleRoom = room - scaleF(HEAD_ICON_ROOM) - (rep ? pillW + scaleF(HEAD_WORD_GAP) : 0.0f) -
                                 (ago.empty() ? 0.0f : K::textWidth(g, px, ago, K::Style::Count) + scaleF(HEAD_WORD_GAP));
        const K::Head head = K::panelHead(g, px, cardX, cardTop, cardW, K::Icon::Person,
                                          K::cut(g, px, toW(crew.handle), K::Style::Strong, handleRoom),
                                          {.right = ago, .rightStyle = K::Style::Count, .rightColour = COL_TEXT_DIM,
                                           .keepCase = true});
        if (rep) {
            const Gdiplus::RectF pill(std::round(head.room.X - scaleF(4)), cardTop + scaleF(REP_PILL_TOP), pillW,
                                      scaleF(REP_PILL_H));
            const bool hot = pill.Contains((float)pointer.x, (float)pointer.y);
            fillRoundRect(g, pill, pill.Height / 2.0f, hot ? COL_HOVER : COL_CARD_HI);
            if (repOpen_ == crew.id) strokeRoundRect(g, pill, pill.Height / 2.0f, tint(COL_ACCENT, 220));
            const float base = std::round(pill.Y + scaleF(13));
            float figureX = pill.X + scaleF(8);
            if (!plus.empty()) figureX = K::text(g, px, figureX, base, plus, K::Style::Count, COL_GREEN) + between;
            if (!minus.empty()) K::text(g, px, figureX, base, minus, K::Style::Count, COL_RED);
            hit(6, crew.id, pill);
        }

        // ---- a named crew's name, its facts, its text
        if (!crew.name.empty()) {
            K::text(g, px, inkL, cardTop + scaleF(l.at.name), K::cut(g, px, toW(crew.name), K::Style::Strong, room),
                    K::Style::Strong);
        }
        float factX = inkL;
        for (size_t k = 0; k < l.facts.size(); k++) {
            const Fact& fact = l.facts[k];
            if (k > 0 && l.factRow[k] != l.factRow[k - 1]) factX = inkL;
            const float base = cardTop + scaleF(l.at.facts) + smallStep * (float)l.factRow[k];
            if (fact.icon) K::iconValue(g, px, factX, base, fact.icon, fact.words);
            else K::text(g, px, factX, base, fact.words, K::Style::Small, COL_TEXT_DIM);
            factX += fact.w + scaleF(FACT_GAP);
        }
        for (size_t k = 0; k < l.text.size(); k++) {
            K::text(g, px, inkL, cardTop + scaleF(l.at.text) + textStep * (float)k, l.text[k], K::Style::Body);
        }

        const float mid = cardTop + scaleF(l.at.buttons);
        const float reasonsRule = cardTop + scaleF(l.at.height);
        if (l.own) {
            // where it is shown; Remove
            float base = cardTop + scaleF(l.at.status);
            const Gdiplus::Color statusInk = ownCrewFailed_.empty() ? COL_TEXT_DIM : COL_YELLOW;
            for (const std::wstring& row : l.status) {
                K::text(g, px, inkL, base, row, K::Style::Small, statusInk);
                base += smallStep;
            }
            // (no voice channel for it while its handle is not linked)
            for (const std::wstring& row : l.hint) {
                K::text(g, px, inkL, base, row, K::Style::Small, COL_TEXT_DIM);
                base += smallStep;
            }
            const float removeW = K::buttonWidth(g, px, tr(L"Remove"));
            const Gdiplus::RectF remove(inkL, std::round(mid - scaleF(K::CONTROL_H) / 2), removeW, scaleF(K::CONTROL_H));
            drawButton(g, remove, tr(L"Remove"), K::font(K::Style::Button, px), ButtonKind::Danger,
                       remove.Contains((float)pointer.x, (float)pointer.y), scaleF(R_CONTROL));
            hit(5, crew.id, remove);
            // its voice channel's Join voice - or Link account, which gets it one
            const wchar_t* const third = !crew.voice.empty() ? tr(L"Join voice") : !l.hint.empty() ? tr(L"Link account") : nullptr;
            if (third) {
                const Gdiplus::RectF button =
                    K::button(g, px, remove.GetRight() + scaleF(BUTTON_GAP) + K::buttonWidth(g, px, third), mid, third,
                              {.hover = pointer});
                hit(crew.voice.empty() ? 8 : 7, crew.id, button);
            }
            drawReasons(l, reasonsRule);
            continue;
        }
        // Report, its words, a little brighter under the pointer
        const float reportW = K::textWidth(g, px, tr(L"Report"), K::Style::Small);
        const Gdiplus::RectF report(inkR - reportW - scaleF(4), mid - scaleF(K::CONTROL_H) / 2, reportW + scaleF(8),
                                    scaleF(K::CONTROL_H));
        K::text(g, px, inkR, mid + scaleF(4), tr(L"Report"), K::Style::Small,
                report.Contains((float)pointer.x, (float)pointer.y) ? COL_TEXT_DIM : COL_TEXT_FAINT, K::Align::Right);
        // the Discord name - with Discord's mark, a linked account's with a
        // check -, cut short where the row would run into Report
        const K::Button mark{.icon = K::Icon::Discord};
        const float copyW = K::buttonWidth(g, px, tr(L"Copy handle"));
        const float voiceW = crew.voice.empty() ? 0.0f : K::buttonWidth(g, px, tr(L"Join voice"));
        const float checkRoom = crew.linked ? scaleF(CHECK_ROOM) : 0.0f;
        const float bare = K::buttonWidth(g, px, L"", mark);
        const float nameRoom = report.X - scaleF(BUTTON_GAP) - inkL - (copyW + scaleF(BUTTON_GAP)) -
                               (voiceW > 0 ? voiceW + scaleF(BUTTON_GAP) : 0.0f) - bare - checkRoom;
        const std::wstring name = K::cut(g, px, toW(crew.discord), K::Style::Button, (std::max)(scaleF(24), nameRoom));
        const float nameW = std::round(K::buttonWidth(g, px, name, mark) + checkRoom);
        const bool copied = crewCopied_ == 1 && crewCopiedId_ == crew.id;
        const Gdiplus::RectF nameButton =
            K::button(g, px, inkL + nameW, mid, copied ? tr(L"Copied") : name,
                      {.w = nameW, .icon = copied ? K::Sign() : K::Sign(K::Icon::Discord), .hover = pointer});
        if (crew.linked && !copied) {
            K::icon(g, px, K::Icon::Check,
                    nameButton.X + bare - scaleF(9) + K::textWidth(g, px, name, K::Style::Button), mid - scaleF(5),
                    COL_GREEN, 10.0f);
        }
        const Gdiplus::RectF copyButton = K::button(
            g, px, nameButton.GetRight() + scaleF(BUTTON_GAP) + copyW, mid,
            crewCopied_ == 2 && crewCopiedId_ == crew.id ? tr(L"Copied") : tr(L"Copy handle"), {.w = copyW, .hover = pointer});
        if (voiceW > 0) {
            hit(7, crew.id, K::button(g, px, copyButton.GetRight() + scaleF(BUTTON_GAP) + voiceW, mid, tr(L"Join voice"),
                                      {.hover = pointer}));
        }
        hit(1, crew.id, nameButton);
        hit(2, crew.id, copyButton);
        hit(3, crew.id, report);
        drawReasons(l, reasonsRule);
    }
    g.Restore(unclipped);
    // more above: the panels come in under the tabs out of the page's own
    // colour, as they go out at its foot - none cut off by a hard edge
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
// Link account on the Discord panel opens the link form (LinkForm.cpp); the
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

// The Discord panel at the page's head: Join and the link's place in its
// head, the server's channels as chips under it
void MinerGUI::drawDiscordPanel(Gdiplus::Graphics& g, int cw) {
    const float px = scaleF(1.0f);
    const float x = (float)scale(MARGIN) - scaleF(6), w = (float)cw - 2 * (float)scale(MARGIN) + scaleF(12);
    const float top = (float)scale(LY_CONTEXT);
    K::panel(g, px, x, top, w, scaleF(DISCORD_H));
    const K::Head head = K::panelHead(g, px, x, top, w, K::Icon::Discord, tr(L"Bedrock Discord"));
    const float joinW = (std::max)(scaleF(JOIN_W), K::buttonWidth(g, px, tr(L"Join")));
    joinRect_ = K::button(g, px, x + w - scaleF(HEAD_INSET), top + scaleF(HEAD_MID), tr(L"Join"),
                          {.w = joinW, .hover = hoverMain_});
    drawLinkPlace(g, head.room);
    float at = x + scaleF(K::PANEL_PAD);
    for (const std::wstring& name : channelNames(tr(L"#crew-finder  \u00B7  #help  \u00B7  #ideas"))) {
        at = K::chip(g, px, at, top + scaleF(CHIPS_BASE), name).GetRight() + scaleF(BUTTON_GAP);
    }
}

std::vector<std::wstring> MinerGUI::channelNames(const std::wstring& line) {
    std::vector<std::wstring> names;
    size_t from = 0;
    while (from <= line.size()) {
        const size_t dot = (std::min)(line.find(L'\u00B7', from), line.size());
        const size_t first = line.find_first_not_of(L' ', from);
        if (first < dot) names.push_back(line.substr(first, line.find_last_not_of(L' ', dot - 1) + 1 - first));
        from = dot + 1;
    }
    return names;
}

// Left of Join: Link account - or, the player's handle linked, a green light,
// LINKED and the account's name, cut where it would run into the head's title
void MinerGUI::drawLinkPlace(Gdiplus::Graphics& g, const Gdiplus::RectF& room) {
    const float px = scaleF(1.0f);
    const float mid = joinRect_.Y + joinRect_.Height / 2.0f;
    linkAccountRect_ = Gdiplus::RectF();
    if (!ownLinked()) {
        linkAccountRect_ = K::button(g, px, joinRect_.X - scaleF(BUTTON_GAP), mid, tr(L"Link account"), {.hover = hoverMain_});
        return;
    }
    const float right = joinRect_.X - scaleF(12), base = std::round(mid + scaleF(4));
    const float nameRoom = right - room.X - K::stateLightWidth(g, px, tr(L"LINKED")) - scaleF(BUTTON_GAP);
    const std::wstring name = K::cut(g, px, toW(ownLink_.discord), K::Style::Small, nameRoom);
    const float nameX = name.empty() ? right + scaleF(BUTTON_GAP)
                                     : K::text(g, px, right, base, name, K::Style::Small, COL_TEXT_DIM, K::Align::Right);
    K::stateLight(g, px, nameX - scaleF(BUTTON_GAP), base, tr(L"LINKED"), COL_GREEN);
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
