// The UEX card in the Ore Finder: the welcome, the offer and the account,
// and what Application hands over from UEX (account, market, threads).
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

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

void MinerGUI::tickUexOffer() {
    if (!uexOfferPending_ || headless_ || overlayMode_ || !hwnd_ || !IsWindowVisible(hwnd_)) return;
    if (keysOpen_ || aboutOpen_ || backupOpen_ || whatsNewOpen_ || loadoutOpen_ || newsVisible_ || lookingOpen_ ||
        shipPickerOpen_ || placePickerOpen_ || datarunnerOpen_) {
        return;
    }
    uexOfferPending_ = false;
    showUexWelcome(1);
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
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font btnFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush redBrush(COL_RED);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);

    // the window behind it, veiled: the card is what is asked now (the main
    // window frosts its own)
    if (!view.welcome) {
        Gdiplus::SolidBrush veil(Gdiplus::Color(205, COL_BG.GetR(), COL_BG.GetG(), COL_BG.GetB()));
        g.FillRectangle(&veil, 0.0f, 0.0f, (float)cw, (float)ch);
    }

    const float M = (float)scale(MARGIN);
    const float cardX = M + (view.welcome ? scaleF(4) : scaleF(20));
    const float cardW = (float)cw - 2 * cardX;
    const float left = cardX + scaleF(18);
    const float width = cardW - 2 * scaleF(18);
    const UexAccount& account = uexAccount_;
    const long long now = (long long)std::time(nullptr);
    const bool keyed = !account.keyEnd.empty();

    // The words first: they decide how tall the card is
    struct Words { std::wstring text; const Gdiplus::Font* font; Gdiplus::SolidBrush* brush; float after; };
    std::vector<Words> words;
    std::wstring title;
    if (view.step == 3) {
        title = tr(L"Send refinery jobs to UEX?");
        words.push_back({tr(L"Bedrock can add the refinery jobs you start to the refinery list on your UEX account."),
                         &textFont, &dimBrush, scaleF(8)});
        words.push_back({tr(L"For each job it sends the refinery, the method, the cost, the processing time and the "
                         L"materials with their amounts. Nothing else is sent."),
                         &textFont, &dimBrush, scaleF(8)});
        words.push_back({tr(L"Your account stays connected either way."), &textFont, &textBrush, scaleF(16)});
    } else {
        title = view.welcome && !keyed ? tr(L"Connect your UEX account?") : tr(L"UEX account");
        if (account.on) {
            std::wstring state = tr(L"Your UEX account is connected");
            if (!account.user.empty()) state += tr(L" as ") + toW(account.user);
            state += tr(L". Your refinery jobs have been added to it since ") + dayOf(account.since) + L".";
            words.push_back({state, &textFont, &textBrush, scaleF(10)});
        } else if (keyed) {
            words.push_back({tr(L"Your UEX account is connected. Refinery jobs are not sent."), &textFont, &textBrush,
                             scaleF(6)});
            words.push_back({tr(L"In the Ore Finder's UEX market tab, clicking a listing "
                             L"with an existing conversation opens that conversation."),
                             &textFont, &dimBrush, scaleF(10)});
        } else {
            words.push_back({tr(L"Bedrock can use your account on UEX (uexcorp.space):"), &textFont, &dimBrush, scaleF(6)});
            words.push_back({tr(L"\u00B7  In the Ore Finder's UEX market tab, clicking a listing "
                             L"with an existing conversation opens that conversation."),
                             &textFont, &dimBrush, scaleF(2)});
            words.push_back({tr(L"\u00B7  Optionally, Bedrock can also add your refinery "
                             L"jobs to your UEX account. This is asked next."),
                             &textFont, &dimBrush, scaleF(6)});
            words.push_back({view.welcome ? tr(L"This is optional. If skipped, the account can be connected "
                                            L"later in the Ore Finder (Connect UEX, bottom right).")
                                          : tr(L"This is optional. Prices and the UEX market tab work without an account."),
                             &textFont, &dimBrush, scaleF(12)});
        }
#ifdef _WIN32
        const wchar_t* kept = tr(L"The key is stored only on this PC, encrypted for your Windows user.");
#else
        const wchar_t* kept = tr(L"The key is stored only on this PC, readable only by your user.");
#endif
        words.push_back({std::wstring(tr(L"Your secret key is on your UEX account page under Secret Key. Click Get key to "
                                      L"open that page (log in if prompted), copy the key, then click Paste key. ")) + kept,
                         &subFont, &faintBrush, scaleF(8)});
    }
    float wordsH = 0;
    for (const Words& w : words) {
        Gdiplus::RectF room;
        g.MeasureString(w.text.c_str(), -1, w.font, Gdiplus::RectF(0, 0, width, scaleF(400)), nullptr, &room);
        wordsH += room.Height + w.after;
    }
    // The UEX Datarunner, once a key is in: what it does, what a report
    // carries, how a picture is taken - and its switch, and while it is on
    // the switch for sending without a click
    std::vector<Words> runner;
    if (view.step == 1 && keyed) {
        runner.push_back({std::wstring(tr(L"Report commodity terminal prices to UEX from your own screenshots. Bedrock "
                                       L"reads each new picture in the game's ScreenShots folder and shows every row "
                                       L"with its part of the picture. ")) +
                              (account.datarunnerAuto ? tr(L"A list Bedrock read for sure while you held it still goes to "
                                                        L"UEX by itself. Print Screen pictures and anything unsure wait "
                                                        L"until you have checked the values and clicked Send.")
                                                      : tr(L"Nothing is sent until you have checked the values and "
                                                        L"clicked Send.")),
                          &textFont, &dimBrush, scaleF(6)});
        runner.push_back({tr(L"A report carries the values you checked, the picture and your UEX name, and other "
                          L"datarunners can see it. UEX takes reports from registered datarunners only."),
                          &textFont, &dimBrush, scaleF(6)});
        runner.push_back({tr(L"At a commodity terminal, select the terminal's own inventory, nothing picked, first row "
                          L"fully visible, then press Print Screen."),
                          &subFont, &faintBrush, scaleF(8)});
    }
    float runnerH = 0;
    if (!runner.empty()) {
        runnerH = scaleF(14) + scaleF(24) + scaleF(36) + (account.datarunner ? scaleF(36) : 0.0f);
        for (const Words& w : runner) {
            Gdiplus::RectF room;
            g.MeasureString(w.text.c_str(), -1, w.font, Gdiplus::RectF(0, 0, width, scaleF(400)), nullptr, &room);
            runnerH += room.Height + w.after;
        }
    }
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
    // the key's row: Get key, Paste key, the key's last four and Remove key -
    // Remove key under them where the row has no room (it ran into the key
    // in the narrowest window)
    const std::wstring keyText = keyed ? tr(L"Key \u2026") + toW(account.keyEnd) : tr(L"No key");
    bool removeBelow = false;
    if (view.step == 1 && keyed) {
        Gdiplus::RectF keyRoom;
        g.MeasureString(keyText.c_str(), -1, &textFont, Gdiplus::PointF(0, 0), &keyRoom);
        removeBelow = scaleF(96 + 10 + 96 + 12) + keyRoom.Width + scaleF(12 + 96) > width;
    }
    const float keyRowH = view.step == 1 ? scaleF(36) * (removeBelow ? 2 : 1) : 0.0f;
    const float lineH = scaleF(18);
    // what stands in the way takes the lines it needs - two in a narrow
    // window
    float troubleH = 0;
    if (!trouble.empty()) {
        Gdiplus::RectF room;
        g.MeasureString(trouble.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, width, scaleF(200)), nullptr, &room);
        troubleH = (std::max)(lineH, room.Height + scaleF(4));
    }
    // ...and so does the last word from UEX
    float newsH = 0;
    if (!news.empty()) {
        Gdiplus::RectF room;
        g.MeasureString(news.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, width, scaleF(200)), nullptr, &room);
        newsH = (std::max)(lineH, room.Height + scaleF(4));
    }
    const float buttonsH = scaleF(34);
    const float buttonW = scaleF(120);
    const float second = left + buttonW + scaleF(12);
    // The way out beside the title, or under it where the two do not fit
    // on one line
    const wchar_t* exitHint = view.welcome && view.step == 1 && !keyed ? tr(L"Esc or click outside to skip")
                                                                       : tr(L"Esc or click outside to close");
    Gdiplus::RectF titleW, exitW;
    g.MeasureString(title.c_str(), -1, &markFont, Gdiplus::PointF(0, 0), &titleW);
    g.MeasureString(exitHint, -1, &subFont, Gdiplus::PointF(0, 0), &exitW);
    const bool exitBelow = titleW.Width + scaleF(12) + exitW.Width > width;
    const float exitH = exitBelow ? scaleF(16) : 0.0f;
    const float cardH = scaleF(16) + scaleF(34) + exitH + wordsH + keyRowH + runnerH + troubleH +
                        newsH + scaleF(8) + buttonsH + scaleF(16);
    const float cardY = (std::max)(scaleF(view.welcome ? 70 : 100), ((float)ch - cardH) / 2.0f - scaleF(40));
    view.rect = Gdiplus::RectF(cardX, cardY, cardW, cardH);
    refplanGlassPane(g, view.rect, scaleF(R_CARD), scaleF(18), COL_CARD);

    float y = cardY + scaleF(16);
    g.DrawString(title.c_str(), -1, &markFont, Gdiplus::PointF(left, y), &textBrush);
    if (exitBelow) {
        g.DrawString(exitHint, -1, &subFont, Gdiplus::PointF(left, y + scaleF(30)), &faintBrush);
    } else {
        g.DrawString(exitHint, -1, &subFont, Gdiplus::RectF(left, y + scaleF(8), width, scaleF(16)), &rightAlign,
                     &faintBrush);
    }
    y += scaleF(34) + exitH;
    for (const Words& w : words) {
        Gdiplus::RectF room;
        g.MeasureString(w.text.c_str(), -1, w.font, Gdiplus::RectF(0, 0, width, scaleF(400)), nullptr, &room);
        g.DrawString(w.text.c_str(), -1, w.font, Gdiplus::RectF(left, y, width, room.Height + scaleF(2)), nullptr, w.brush);
        y += room.Height + w.after;
    }
    auto button = [&](const wchar_t* label, float x, float w, float top, ButtonKind kind, int action) {
        const Gdiplus::RectF box(x, top, w, scaleF(30));
        drawButton(g, box, label, btnFont, kind, isHot(hover, box), scaleF(R_CONTROL));
        view.hits.push_back({box, action});
        return box;
    };
    if (view.step == 1) {
        // the key: pasted, or not yet; its last four characters and nothing more
        const Gdiplus::RectF get = button(tr(L"Get key"), left, scaleF(96), y, ButtonKind::Secondary, 18);
        const Gdiplus::RectF paste = button(tr(L"Paste key"), get.GetRight() + scaleF(10), scaleF(96), y, ButtonKind::Secondary, 11);
        g.DrawString(keyText.c_str(), -1, &textFont, Gdiplus::PointF(paste.GetRight() + scaleF(12), y + scaleF(6)),
                     keyed ? &textBrush : &faintBrush);
        if (keyed) {
            button(tr(L"Remove key"), removeBelow ? left : left + width - scaleF(96), scaleF(96),
                   removeBelow ? y + scaleF(36) : y, ButtonKind::Ghost, 12);
        }
        y += keyRowH;
    }
    if (!runner.empty()) {
        hairline(g, left, y + scaleF(6), left + width);
        y += scaleF(14);
        const std::wstring heading = tr(L"UEX DATARUNNER");
        g.DrawString(heading.c_str(), -1, &btnFont, Gdiplus::PointF(left, y + scaleF(2)), &textBrush);
        Gdiplus::RectF headRoom;
        g.MeasureString(heading.c_str(), -1, &btnFont, Gdiplus::PointF(0, 0), &headRoom);
        Gdiplus::SolidBrush stateBrush(account.datarunner ? COL_GREEN : COL_TEXT_FAINT);
        g.DrawString(account.datarunner ? tr(L"  \u00B7  ON") : tr(L"  \u00B7  OFF"), -1, &btnFont,
                     Gdiplus::PointF(left + headRoom.Width, y + scaleF(2)), &stateBrush);
        y += scaleF(24);
        for (const Words& w : runner) {
            Gdiplus::RectF room;
            g.MeasureString(w.text.c_str(), -1, w.font, Gdiplus::RectF(0, 0, width, scaleF(400)), nullptr, &room);
            g.DrawString(w.text.c_str(), -1, w.font, Gdiplus::RectF(left, y, width, room.Height + scaleF(2)), nullptr,
                         w.brush);
            y += room.Height + w.after;
        }
        if (account.datarunner) {
            button(tr(L"Turn off"), left, buttonW, y, ButtonKind::Secondary, 22);
        } else {
            button(tr(L"Turn on"), left, buttonW, y, account.hasToken ? ButtonKind::Primary : ButtonKind::Ghost, 21);
        }
        button(tr(L"Sign up on UEX"), second, buttonW + scaleF(16), y, ButtonKind::Secondary, 23);
        y += scaleF(36);
        // ...and under it, while it is on, whether pages read for sure go
        // without a click: a quiet button carrying its tick, as the Settings
        // and Refinery windows draw their boxes
        if (account.datarunner) {
            const wchar_t* label = tr(L"Send without a click");
            Gdiplus::RectF labelRoom;
            g.MeasureString(label, -1, &btnFont, Gdiplus::PointF(0, 0), &labelRoom);
            const float boxS = scaleF(11), pad = scaleF(10);
            const Gdiplus::RectF b(left, y, pad + boxS + scaleF(7) + labelRoom.Width + pad, scaleF(30));
            const bool hot = isHot(hover, b);
            drawButton(g, b, L"", btnFont, ButtonKind::Secondary, hot, scaleF(R_CONTROL));
            const Gdiplus::RectF box(b.X + pad, b.Y + (b.Height - boxS) / 2.0f, boxS, boxS);
            if (account.datarunnerAuto) {
                fillRoundRect(g, box, scaleF(2), COL_ACCENT);
                Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.8f));
                g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(5.5f), box.X + scaleF(4.5f), box.Y + scaleF(8));
                g.DrawLine(&tick, box.X + scaleF(4.5f), box.Y + scaleF(8), box.X + scaleF(8.5f), box.Y + scaleF(3));
            } else {
                strokeRoundRect(g, box, scaleF(2), hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
            }
            Gdiplus::StringFormat leftMid;
            leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            Gdiplus::SolidBrush ink(hot ? COL_TEXT : tint(COL_TEXT, 215));
            g.DrawString(label, -1, &btnFont,
                         Gdiplus::RectF(box.GetRight() + scaleF(7), b.Y, b.GetRight() - box.GetRight(), b.Height),
                         &leftMid, &ink);
            view.hits.push_back({b, 24});
            y += scaleF(36);
        }
    }
    if (!trouble.empty()) {
        g.DrawString(trouble.c_str(), -1, &subFont, Gdiplus::RectF(left, y, width, troubleH), nullptr, &redBrush);
        y += troubleH;
    }
    if (!news.empty()) {
        g.DrawString(news.c_str(), -1, &subFont, Gdiplus::RectF(left, y, width, newsH), nullptr, &dimBrush);
        y += newsH;
    }
    y += scaleF(8);
    if (view.step == 3) {
        button(tr(L"Yes"), left, buttonW, y, account.hasToken ? ButtonKind::Primary : ButtonKind::Ghost, 19);
        button(tr(L"No"), second, buttonW, y, ButtonKind::Secondary, 20);
    } else if (account.on) {
        button(tr(L"Stop sending"), left, buttonW, y, ButtonKind::Secondary, 17);
        button(tr(L"Close"), second, buttonW, y, ButtonKind::Ghost, 14);
    } else if (keyed) {
        button(tr(L"Refinery jobs\u2026"), left, buttonW + scaleF(20), y, ButtonKind::Secondary, 13);
        button(view.welcome ? tr(L"Done") : tr(L"Close"), second + scaleF(20), buttonW, y, ButtonKind::Ghost, 14);
    } else {
        button(view.welcome ? tr(L"Skip") : tr(L"Close"), left, buttonW, y, ButtonKind::Secondary, 14);
    }
}

}  // namespace SCMiner
