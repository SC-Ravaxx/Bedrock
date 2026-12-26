// The UEX card in the Ore Finder: the welcome, the offer and the account,
// and what Application hands over from UEX (account, market, threads).
#include "GuiInternal.h"
#include "Cockpit.h"
#include "Lang.h"

namespace SCMiner {

namespace K = cockpit;

namespace {

// The card as a panel (the approved sheet, welcome_cockpit), px at 100 %
constexpr float CARD_TOP = 10.0f;       // under the head band to the first words
constexpr float CARD_END = 16.0f;       // under the last buttons
constexpr float CARD_BUTTON_H = 30.0f;  // the card's own buttons keep the page's height
constexpr float CARD_BUTTON_W = 120.0f; // ...the ones it ends with, at least
constexpr float CARD_GAP = 10.0f;       // between two buttons
constexpr float BODY_STEP = 16.0f, SMALL_STEP = 15.0f;   // a further line of its words
constexpr float USE_WORDS = 22.0f;      // a use's words after its icon
constexpr float HINT_ROW = 20.0f;       // the way out under the band where the title leaves no room
constexpr float HEAD_TITLE_X = 38.0f;   // the kit's head: from the panel's left to its title

// A use's words without the mark that listed it
std::wstring bare(const std::wstring& words) {
    const size_t from = words.find_first_not_of(L" \u00B7");
    return from == std::wstring::npos ? std::wstring() : words.substr(from);
}

}  // namespace

void MinerGUI::setUexAccount(const UexAccount& account) {
    uexAccount_ = account;
    // a key kept after Paste key: the next window asks whether to report prices
    for (UexCardView* view : {&uexCard_, &uexWelcome_}) {
        if (view->step == 1 && view->keyChangesAtPaste >= 0 && account.keyChanges > view->keyChangesAtPaste &&
            !account.keyEnd.empty()) {
            view->keyChangesAtPaste = -1;
            view->step = account.on ? 1 : 3;
        }
    }
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
    if (hwnd_ && uexWelcome_.step) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::openUexCardForShot(int step) {
    uexCard_.step = step;
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
}

void MinerGUI::setUexMarket(const std::string& ore, std::shared_ptr<const std::vector<UexListing>> listings,
                            long long fetchedAt, const std::string& note) {
    MarketEntry& entry = uexMarket_[ore];
    if (listings) {
        entry.listings = std::move(listings);
        entry.fetchedAt = fetchedAt;
    }
    entry.note = note;
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
    // ...and the rock view, whose line may now have something to say
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::setUexThreads(std::shared_ptr<const UexThreads> threads) {
    uexThreads_ = std::move(threads);
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
}

void MinerGUI::openUexTabForShot(const char* ore, const char* gem) {
    if (ore) {
        plannerUex_ = true;
        plannerByPlace_ = false;
        plannerMineral_ = ore;
        plannerGem_ = gem ? gem : "";
        plannerPlace_.clear();
    } else {
        plannerUex_ = false;
    }
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
}

// "6 Oct 2026", on the player's own calendar
static std::wstring dayOf(long long utc) {
    static const wchar_t* const MONTHS[] = {TR_NOOP(L"Jan"), TR_NOOP(L"Feb"), TR_NOOP(L"Mar"), TR_NOOP(L"Apr"), TR_NOOP(L"May"), TR_NOOP(L"Jun"),
                                            TR_NOOP(L"Jul"), TR_NOOP(L"Aug"), TR_NOOP(L"Sep"), TR_NOOP(L"Oct"), TR_NOOP(L"Nov"), TR_NOOP(L"Dec")};
    const std::time_t t = (std::time_t)utc;
    std::tm local{};
    if (utc <= 0 || localtime_s(&local, &t) != 0 || local.tm_mon < 0 || local.tm_mon > 11) return L"";
    return std::to_wstring(local.tm_mday) + L" " + tr(MONTHS[local.tm_mon]) + L" " + std::to_wstring(local.tm_year + 1900);
}

void MinerGUI::pressUexCard(int action, UexCardView& view, HWND owner) {
    switch (action) {
        case 11:   // Paste key: what the clipboard holds - the application checks it
            view.keyChangesAtPaste = uexAccount_.keyChanges;
            if (onUexAccount_) onUexAccount_(1, clipboardText(owner));
            break;
        case 12:
            if (onUexAccount_) onUexAccount_(2, "");
            break;
        case 13:   // Refinery jobs...: the question, with a key in
            if (!uexAccount_.keyEnd.empty()) view.step = 3;
            break;
        case 14:   // Close, Done, Skip
            if (view.welcome) closeUexWelcome();
            else view.step = 0;
            break;
        case 17:   // Opt out
            if (onUexAccount_) onUexAccount_(4, "");
            break;
        case 18:   // Get key: the player's UEX account page, at its Secret Key - where the
                   // datarunner tools send their players too (behind UEX's login)
            ShellExecuteW(owner, L"open", L"https://uexcorp.space/account/home/tab/account_main#panel-secret-key",
                          nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case 19:   // Yes: refinery jobs go to UEX
            if (!uexAccount_.hasToken) break;
            if (onUexAccount_) onUexAccount_(3, "");
            if (view.welcome) closeUexWelcome();
            else view.step = 1;
            break;
        case 20:   // No: the account without reports
            if (onUexAccount_) onUexAccount_(4, "");
            if (view.welcome) closeUexWelcome();
            else view.step = 1;
            break;
        case 21:   // the UEX Datarunner on: pictures taken from now on are read
            if (uexAccount_.hasToken && onUexAccount_) onUexAccount_(6, "");
            break;
        case 22:
            if (onUexAccount_) onUexAccount_(7, "");
            break;
        case 23:   // UEX's page for becoming a datarunner
            ShellExecuteW(owner, L"open", L"https://uexcorp.space/data/signup", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case 24:   // sending without a click, on or off: there only while the Datarunner is on
            if (uexAccount_.datarunner && onUexAccount_) onUexAccount_(uexAccount_.datarunnerAuto ? 11 : 10, "");
            break;
        default:
            break;
    }
}

void MinerGUI::showUexWelcome(int step) {
    uexWelcome_.welcome = true;
    uexWelcome_.step = step;
    if (step) uexWelcome_.keyChangesAtPaste = -1;
    // a card drawn by the parent cannot cover a child window: the buttons
    // take turns with it, as with the other cards
    buttonsUnderCard(step != 0);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::closeUexWelcome() {
    showUexWelcome(0);
    if (onUexAccount_) onUexAccount_(5, "");
}

bool MinerGUI::startCardWaits() const {
    if (headless_ || overlayMode_ || !hwnd_ || !IsWindowVisible(hwnd_)) return true;
    return keysOpen_ || aboutOpen_ || backupOpen_ || whatsNewOpen_ || loadoutOpen_ || newsVisible_ || lookingOpen_ ||
           shipPickerOpen_ || placePickerOpen_ || datarunnerOpen_ || uexWelcome_.step;
}

void MinerGUI::openUexWelcomeForShot(int step) {
    showUexWelcome(step);
}

// The UEX card, over the Ore Finder or - the first start's offer - over the
// main window. Step 1 the account: what it gives and the key (Get key, Paste
// key); once one is in, whether refinery jobs go to it and the way to that.
// Step 3 asks whether they should: yes, and they do; no, and the account is
// kept without.
void MinerGUI::drawUexCard(Gdiplus::Graphics& g, int cw, int ch, UexCardView& view, POINT hover) {
    view.hits.clear();
    const float px = scaleF(1.0f);
    Gdiplus::Font bodyFont = K::font(K::Style::Body, px), smallFont = K::font(K::Style::Small, px);

    // the window behind it, veiled: the card is what is asked now (the main
    // window frosts its own)
    if (!view.welcome) {
        Gdiplus::SolidBrush veil(Gdiplus::Color(205, COL_BG.GetR(), COL_BG.GetG(), COL_BG.GetB()));
        g.FillRectangle(&veil, 0.0f, 0.0f, (float)cw, (float)ch);
    }

    const float M = (float)scale(MARGIN);
    const float cardX = M + (view.welcome ? scaleF(4) : scaleF(20));
    const float cardW = (float)cw - 2 * cardX;
    const float left = cardX + scaleF(K::PANEL_PAD);
    const float width = cardW - 2 * scaleF(K::PANEL_PAD);
    const UexAccount& account = uexAccount_;
    const long long now = (long long)std::time(nullptr);
    const bool keyed = !account.keyEnd.empty();

    const std::wstring title = view.step == 3        ? tr(L"Send refinery jobs to UEX?")
                               : view.welcome && !keyed ? tr(L"Connect your UEX account?")
                                                        : tr(L"UEX account");
    // the way out at the head's right, or under it where the two do not fit
    const std::wstring exitHint = view.welcome && view.step == 1 && !keyed ? tr(L"Esc or click outside to skip")
                                                                           : tr(L"Esc or click outside to close");
    const bool exitBelow = scaleF(HEAD_TITLE_X) + K::textWidth(g, px, K::caps(title), K::Style::Head) + scaleF(12) +
                               K::textWidth(g, px, exitHint, K::Style::Small) + scaleF(K::PANEL_PAD) >
                           cardW;

    // what came of the last press or report, and what stands in the way
    std::wstring trouble;
    if (view.step != 1 && !account.hasToken) trouble = tr(L"This build has no UEX app token. Reporting is unavailable.");
    else if (account.keyTrouble) trouble = tr(L"UEX did not accept this key. Copy it again from your UEX account page and paste it.");
    else if (view.step == 1 && account.on && account.accountTrouble == "blocked") {
        trouble = tr(L"UEX has blocked reports from this account.");
    } else if (view.step == 1 && account.on && account.accountTrouble == "unverified") {
        trouble = tr(L"UEX needs this account verified with RSI first. You can do that on your UEX account page.");
    } else if (view.step == 1 && keyed && account.datarunner && account.accountTrouble == "datarunner") {
        trouble = tr(L"UEX takes reports from registered datarunners only. Click Sign up on UEX, then send again.");
    }
    std::wstring news;
    if (!account.note.empty()) {
        news = (account.noteAt > 0 ? clockOf(account.noteAt, now) + L"  \u00B7  " : L"") + shownW(account.note);
    }

    // The whole card from one list of its parts, run once to measure it and
    // once to draw it: what `paint` leaves out moves nothing
    float cardY = 0;
    const auto run = [&](bool paint) {
        float y = cardY + scaleF(K::HEAD_H) + 1.0f;
        if (exitBelow) {
            if (paint) K::text(g, px, left, y + scaleF(16), exitHint, K::Style::Small, COL_TEXT_FAINT);
            y += scaleF(HINT_ROW);
        }
        y += scaleF(CARD_TOP);
        const auto words = [&](const std::wstring& said, K::Style style, const Gdiplus::Color& ink, float after,
                               const K::Sign& sign = {}) {
            const float indent = sign ? scaleF(USE_WORDS) : 0.0f;
            const float step = scaleF(style == K::Style::Body ? BODY_STEP : SMALL_STEP);
            const Gdiplus::Font& f = style == K::Style::Body ? bodyFont : smallFont;
            if (paint && sign) K::icon(g, px, sign, left, y + scaleF(1), COL_TEXT_DIM);
            for (const std::wstring& row : fittedRows(fitLines(g, said, f, width - indent))) {
                if (paint) K::text(g, px, left + indent, y + scaleF(12), row, style, ink);
                y += step;
            }
            y += scaleF(after);
        };
        const auto rule = [&](float before, float after) {
            y += scaleF(before);
            if (paint) K::rowRule(g, px, cardX, std::round(y), cardW);
            y += 1.0f + scaleF(after);
        };
        // a button from `x`, as wide as `least` or its word; its hit kept
        const auto button = [&](const wchar_t* label, float x, float least, int action, bool primary = false,
                                bool off = false, std::optional<bool> check = std::nullopt) {
            const K::Button how{.h = CARD_BUTTON_H, .check = check, .off = off, .hover = hover};
            const float w = (std::max)(scaleF(least), K::buttonWidth(g, px, label, how));
            const Gdiplus::RectF box(std::round(x), std::round(y), std::round(w), std::round(scaleF(CARD_BUTTON_H)));
            if (paint) {
                K::Button drawn = how;
                drawn.w = box.Width;
                const float mid = box.Y + box.Height / 2;
                if (primary) K::primaryButton(g, px, box.GetRight(), mid, label, drawn);
                else K::button(g, px, box.GetRight(), mid, label, drawn);
                view.hits.push_back({box, action});
            }
            return box;
        };

        if (view.step == 3) {
            words(tr(L"Bedrock can add the refinery jobs you start to the refinery list on your UEX account."),
                  K::Style::Body, COL_TEXT_DIM, 8);
            words(tr(L"For each job it sends the refinery, the method, the cost, the processing time and the "
                     L"materials with their amounts. Nothing else is sent."),
                  K::Style::Body, COL_TEXT_DIM, 8);
            words(tr(L"Your account stays connected either way."), K::Style::Body, COL_TEXT, 8);
        } else {
            if (account.on) {
                std::wstring state = tr(L"Your UEX account is connected");
                if (!account.user.empty()) state += tr(L" as ") + toW(account.user);
                state += tr(L". Your refinery jobs have been added to it since ") + dayOf(account.since) + L".";
                words(state, K::Style::Body, COL_TEXT, 4);
            } else if (keyed) {
                words(tr(L"Your UEX account is connected. Refinery jobs are not sent."), K::Style::Body, COL_TEXT, 6);
                words(tr(L"In the Ore Finder's UEX market tab, clicking a listing with an existing conversation opens "
                         L"that conversation."),
                      K::Style::Body, COL_TEXT_DIM, 4);
            } else {
                words(tr(L"Bedrock can use your account on UEX (uexcorp.space):"), K::Style::Body, COL_TEXT_DIM, 8);
                words(bare(tr(L"\u00B7  In the Ore Finder's UEX market tab, clicking a listing with an existing "
                              L"conversation opens that conversation.")),
                      K::Style::Body, COL_TEXT_DIM, 6, K::Icon::Chat);
                words(bare(tr(L"\u00B7  Optionally, Bedrock can also add your refinery jobs to your UEX account. This "
                              L"is asked next.")),
                      K::Style::Body, COL_TEXT_DIM, 0, K::Icon::Flask);
                rule(8, 8);
                words(view.welcome ? tr(L"This is optional. If skipped, the account can be connected later in the Ore "
                                        L"Finder (Connect UEX, bottom right).")
                                   : tr(L"This is optional. Prices and the UEX market tab work without an account."),
                      K::Style::Body, COL_TEXT_DIM, 0);
            }
            rule(8, 8);
#ifdef _WIN32
            const wchar_t* kept = tr(L"The key is stored only on this PC, encrypted for your Windows user.");
#else
            const wchar_t* kept = tr(L"The key is stored only on this PC, readable only by your user.");
#endif
            words(std::wstring(tr(L"Your secret key is on your UEX account page under Secret Key. Click Get key to open "
                                  L"that page (log in if prompted), copy the key, then click Paste key. ")) +
                      kept,
                  K::Style::Small, COL_TEXT_DIM, 6);
        }

        if (view.step == 1) {
            // the key: pasted, or not yet; its last four characters and nothing more
            const Gdiplus::RectF get = button(tr(L"Get key"), left, 96, 18);
            const Gdiplus::RectF paste = button(tr(L"Paste key"), get.GetRight() + scaleF(CARD_GAP), 96, 11);
            const float at = paste.GetRight() + scaleF(14), base = y + scaleF(19);
            const std::wstring keyText = keyed ? tr(L"Key \u2026") + toW(account.keyEnd) : std::wstring(tr(L"No key"));
            if (paint) {
                if (keyed) K::text(g, px, at, base, keyText, K::Style::Body);
                else K::stateLight(g, px, at, base, keyText, COL_TEXT_FAINT, K::Align::Left);
            }
            if (keyed) {
                // Remove key at the row's end - under it where the row has no
                // room (it ran into the key in the narrowest window)
                const float w = (std::max)(scaleF(96), K::buttonWidth(g, px, tr(L"Remove key"), {.h = CARD_BUTTON_H}));
                const bool below = at + K::textWidth(g, px, keyText, K::Style::Body) + scaleF(12) + w > left + width;
                if (below) y += scaleF(36);
                button(tr(L"Remove key"), below ? left : left + width - w, 96, 12);
            }
            y += scaleF(CARD_BUTTON_H);
        }

        // The UEX Datarunner, once a key is in: what it does, what a report
        // carries, how a picture is taken - and its switch, and while it is
        // on the switch for sending without a click
        if (view.step == 1 && keyed) {
            rule(10, 8);
            if (paint) {
                const float end = K::groupLabel(g, px, left, y + scaleF(12), tr(L"UEX DATARUNNER"));
                K::stateLight(g, px, end + scaleF(12), y + scaleF(12),
                              bare(account.datarunner ? tr(L"  \u00B7  ON") : tr(L"  \u00B7  OFF")),
                              account.datarunner ? COL_GREEN : COL_TEXT_FAINT, K::Align::Left);
            }
            y += scaleF(22);
            words(std::wstring(tr(L"Report commodity terminal prices to UEX from your own screenshots. Bedrock reads "
                                  L"each new picture in the game's ScreenShots folder and shows every row with its "
                                  L"part of the picture. ")) +
                      (account.datarunnerAuto ? tr(L"A list Bedrock read for sure while you held it still goes to UEX "
                                                   L"by itself. Print Screen pictures and anything unsure wait until "
                                                   L"you have checked the values and clicked Send.")
                                              : tr(L"Nothing is sent until you have checked the values and clicked "
                                                   L"Send.")),
                  K::Style::Body, COL_TEXT_DIM, 6);
            words(tr(L"A report carries the values you checked, the picture and your UEX name, and other datarunners "
                     L"can see it. UEX takes reports from registered datarunners only."),
                  K::Style::Body, COL_TEXT_DIM, 6);
            words(tr(L"At a commodity terminal, select the terminal's own inventory, nothing picked, first row fully "
                     L"visible, then press Print Screen."),
                  K::Style::Small, COL_TEXT_DIM, 8);
            const Gdiplus::RectF turn = account.datarunner
                                            ? button(tr(L"Turn off"), left, CARD_BUTTON_W, 22)
                                            : button(tr(L"Turn on"), left, CARD_BUTTON_W, 21, true, !account.hasToken);
            button(tr(L"Sign up on UEX"), turn.GetRight() + scaleF(CARD_GAP), 0, 23);
            y += scaleF(36);
            // ...and under it, while it is on, whether pages read for sure go
            // without a click
            if (account.datarunner) {
                button(tr(L"Send without a click"), left, 0, 24, false, false, account.datarunnerAuto);
                y += scaleF(36);
            }
            y -= scaleF(6);
        }

        const auto note = [&](const std::wstring& said, const Gdiplus::Color& ink) {
            if (said.empty()) return;
            y += scaleF(8);
            words(said, K::Style::Small, ink, 0);
        };
        note(trouble, COL_RED);
        note(news, COL_TEXT_DIM);

        rule(12, 12);
        if (view.step == 3) {
            const Gdiplus::RectF yes = button(tr(L"Yes"), left, CARD_BUTTON_W, 19, true, !account.hasToken);
            button(tr(L"No"), yes.GetRight() + scaleF(CARD_GAP), CARD_BUTTON_W, 20);
        } else if (account.on) {
            const Gdiplus::RectF stop = button(tr(L"Stop sending"), left, CARD_BUTTON_W, 17);
            button(tr(L"Close"), stop.GetRight() + scaleF(CARD_GAP), CARD_BUTTON_W, 14);
        } else if (keyed) {
            const Gdiplus::RectF jobs = button(tr(L"Refinery jobs\u2026"), left, CARD_BUTTON_W + 20, 13);
            button(view.welcome ? tr(L"Done") : tr(L"Close"), jobs.GetRight() + scaleF(CARD_GAP), CARD_BUTTON_W, 14);
        } else {
            button(view.welcome ? tr(L"Skip") : tr(L"Close"), left, CARD_BUTTON_W, 14);
        }
        return y + scaleF(CARD_BUTTON_H + CARD_END);
    };

    const float cardH = run(false);
    cardY = std::round((std::max)(scaleF(view.welcome ? 70 : 100), ((float)ch - cardH) / 2.0f - scaleF(40)));
    view.rect = Gdiplus::RectF(cardX, cardY, cardW, cardH);
    K::panel(g, px, cardX, cardY, cardW, cardH);
    K::panelHead(g, px, cardX, cardY, cardW, K::Icon::Link, title,
                 {.right = exitBelow ? std::wstring() : exitHint, .rightStyle = K::Style::Small,
                  .rightColour = COL_TEXT_FAINT});
    run(true);
}

}  // namespace SCMiner
