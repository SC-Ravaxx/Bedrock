// Plugins: the list of installed and offered plugins and a plugin's page,
// drawn from the pieces it gives (Plugins::UiItem), and their input.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

// ---------------------------------------------------------------------------
// Plugins (PluginHost.h): a window of their own. With no plugin open it
// lists them - those installed and those the server offers - and with one
// open it is that plugin's: the pieces it draws (Plugins::UiItem), laid out
// top to bottom in the app's own look. The list is made of the same pieces,
// so one routine draws both.
// ---------------------------------------------------------------------------

LRESULT CALLBACK MinerGUI::PluginsProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->handlePluginsMessage(hwnd, uMsg, wParam, lParam);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

bool MinerGUI::createPlugins() {
    if (plugins_) return true;
    RECT desired = {0, 0, scale(PLUGINS_WIDTH), scale(PLUGINS_HEIGHT)};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    AdjustWindowRectExForDpi(&desired, style, FALSE, 0, dpi_);
    plugins_ = CreateWindowExW(0, L"BedrockPlugins", tr(L"Bedrock \u00B7 Plugins"), style, CW_USEDEFAULT, CW_USEDEFAULT,
                               desired.right - desired.left, desired.bottom - desired.top, hwnd_, nullptr, hInstance_,
                               nullptr);
    if (!plugins_) {
        std::cerr << "[GUI] plugins window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(plugins_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    placePlugins();
    return true;
}

void MinerGUI::placePlugins() {
    if (headless_) {
        SetWindowPos(plugins_, HWND_BOTTOM, -32000, -29000, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        return;
    }
    // To the right of the main window, like the Blueprints, or to its left
    // where the screen ends
    RECT main, mine;
    GetWindowRect(hwnd_, &main);
    GetWindowRect(plugins_, &mine);
    const int w = mine.right - mine.left, h = mine.bottom - mine.top;
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfo(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    int x = main.right + scale(8);
    if (x + w > mi.rcWork.right) x = (std::max)((int)mi.rcWork.left, (int)main.left - w - scale(8));
    int y = main.top;
    if (y + h > mi.rcWork.bottom) y = (std::max)((int)mi.rcWork.top, (int)mi.rcWork.bottom - h);
    SetWindowPos(plugins_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void MinerGUI::togglePlugins() {
    if (!plugins_ && !createPlugins()) return;
    pluginsVisible_ = !pluginsVisible_;
    if (pluginsVisible_) {
        // the server's list, once per start: what it offers changes seldom
        if (!pluginsAsked_ && pluginAction_) {
            pluginsAsked_ = true;
            pluginAction_("", "refresh");
        }
        refreshPluginView(false);
        placePlugins();
        ShowWindow(plugins_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
        InvalidateRect(plugins_, nullptr, TRUE);
    } else {
        endPluginTyping(false);
        ShowWindow(plugins_, SW_HIDE);
    }
    if (btnPlugins_) InvalidateRect(btnPlugins_, nullptr, FALSE);   // the piece, amber while it is open
}

void MinerGUI::openPlugin(const std::string& id) {
    endPluginTyping(false);
    pluginShown_ = id;
    pluginScroll_ = 0;
    if (!pluginsVisible_) {
        togglePlugins();
    } else {
        refreshPluginView(false);
        if (plugins_) {
            if (!headless_) SetForegroundWindow(plugins_);
            InvalidateRect(plugins_, nullptr, TRUE);
        }
    }
}

// The main window's page of them, right of the rail: the list, or one
// plugin's own (`id`)
void MinerGUI::showPluginPage(const std::string& id) {
    closeOtherSheets(pluginPage_);   // the scan page's lists and cards go
    endPluginTyping(false);
    if (!(pluginPage_ && pluginShown_ == id)) pluginScroll_ = 0;
    pluginPage_ = true;
    gearPage_ = false;   // (one page at a time)
    leaveShopsPage();
    leaveCommunityPage();
    leaveWalletPage();
    pluginShown_ = id;
    // the server's list, once per start, as the window of their own has it
    if (!pluginsAsked_ && pluginAction_) {
        pluginsAsked_ = true;
        pluginAction_("", "refresh");
    }
    refreshPluginView(false);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::setPlugins(std::vector<PluginEntry> list, const std::string& serverNote) {
    pluginList_ = std::move(list);
    pluginServerNote_ = serverNote;
    // a plugin open that is gone: back to the list
    if (!pluginShown_.empty() &&
        std::none_of(pluginList_.begin(), pluginList_.end(),
                     [&](const PluginEntry& e) { return e.id == pluginShown_ && e.installed; })) {
        pluginShown_.clear();
        pluginScroll_ = 0;
    }
    if (pluginsVisible_ || pluginPage_) {
        refreshPluginView(false);
        if (plugins_ && pluginsVisible_) InvalidateRect(plugins_, nullptr, FALSE);
    }
    railRepaint();   // the rail lists them
}

int MinerGUI::pluginUpdates() const {
    return (int)std::count_if(pluginList_.begin(), pluginList_.end(), [](const PluginEntry& e) {
        return e.installed && Plugins::updateOffered(e.version, e.offered, e.offeredNeeds, BEDROCK_VERSION);
    });
}

void MinerGUI::pluginChanged(const std::string& id) {
    if (!(pluginsVisible_ || pluginPage_) || id != pluginShown_) return;
    refreshPluginView(false);
    if (plugins_ && pluginsVisible_) InvalidateRect(plugins_, nullptr, FALSE);
    if (pluginPage_ && hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::setPluginNote(const std::string& id, const std::string& note) {
    pluginNote_ = note;
    pluginNoteId_ = id;
    pluginNoteAt_ = std::chrono::steady_clock::now();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool MinerGUI::pluginNoteShowing() const {
    return !pluginNote_.empty() && std::chrono::steady_clock::now() - pluginNoteAt_ < std::chrono::seconds(60);
}

void MinerGUI::pluginStateForShot(const std::string& id, const std::vector<std::string>& open,
                                  const std::map<std::string, int>& picks,
                                  const std::map<std::string, std::string>& typed) {
    Plugins::UiState& state = pluginUi_[id];
    state.open = std::set<std::string>(open.begin(), open.end());
    state.picks = picks;
    state.typed = typed;
    if (pluginShown_ == id) refreshPluginView(false);
    if (plugins_) InvalidateRect(plugins_, nullptr, TRUE);
    if (pluginPage_ && hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

// What the window shows anew: the list, or the plugin's own draw. A click
// is answered by the draw it happens in - the part of the window above the
// button is drawn before the plugin hears of it - so after one, the plugin
// draws a second time, and that is what shows.
void MinerGUI::refreshPluginView(bool twice) {
    if (pluginShown_.empty()) {
        pluginCurrent_.title = TR_NOOP("Plugins");
        int installed = 0, offered = 0;
        for (const auto& e : pluginList_) {
            if (e.installed) installed++;
            else if (!e.offered.empty()) offered++;
        }
        pluginCurrent_.subtitle = (installed ? englishNote(TR_NOOP("{0} installed"), {std::to_string(installed)})
                                             : std::string(TR_NOOP("None installed"))) +
                                  (offered ? "  \u00B7  " + englishNote(TR_NOOP("{0} available"), {std::to_string(offered)}) : std::string());
        pluginCurrent_.items = pluginListPieces();
        return;
    }
    if (!pluginView_) return;
    Plugins::UiState& state = pluginUi_[pluginShown_];
    pluginCurrent_ = pluginView_(pluginShown_, state);
    if (twice) pluginCurrent_ = pluginView_(pluginShown_, state);
}

// The list, as pieces: a card for each plugin installed, then those the
// server has that are not
std::vector<Plugins::UiItem> MinerGUI::pluginListPieces() {
    using Plugins::UiItem;
    std::vector<UiItem> out;
    auto text = [&](const std::string& t, UiItem::Tone tone = UiItem::Tone::Plain) {
        UiItem i;
        i.kind = UiItem::Kind::Text;
        i.text = t;
        i.tone = tone;
        out.push_back(i);
    };
    auto heading = [&](const std::string& t) {
        UiItem i;
        i.kind = UiItem::Kind::Heading;
        i.text = t;
        out.push_back(i);
    };
    const bool armedFresh = std::chrono::steady_clock::now() - pluginRemoveAt_ < std::chrono::seconds(5);

    heading(TR_NOOP("INSTALLED"));
    bool any = false;
    for (const auto& e : pluginList_) {
        if (!e.installed) continue;
        any = true;
        UiItem card;
        card.kind = UiItem::Kind::Card;
        card.id = "p:" + e.id;
        card.text = e.name;
        card.value = e.version + (e.description.empty() ? std::string() : "  \u00B7  " + e.description);
        card.open = true;
        // (an update for a newer Bedrock is none yet: no chip, no button, no count)
        const bool update = Plugins::updateOffered(e.version, e.offered, e.offeredNeeds, BEDROCK_VERSION);
        if (!e.problem.empty()) {
            card.chip = e.problem.substr(0, e.problem.find(" - "));
            card.tone = UiItem::Tone::Bad;
        } else if (!e.error.empty()) {
            card.chip = TR_NOOP("STOPPED");
            card.tone = UiItem::Tone::Bad;
        } else if (e.historyAll > 0) {
            card.chip = TR_NOOP("READING LOGS");
            card.tone = UiItem::Tone::Warn;
        } else if (update) {
            card.chip = englishNote(TR_NOOP("UPDATE {0}"), {e.offered});
            card.tone = UiItem::Tone::Warn;
        } else {
            card.chip = TR_NOOP("RUNNING");
            card.tone = UiItem::Tone::Good;
        }
        out.push_back(card);
        if (!e.problem.empty()) {
            const size_t dash = e.problem.find(" - ");
            text(dash == std::string::npos ? e.problem : e.problem.substr(dash + 3), UiItem::Tone::Bad);
        } else if (!e.error.empty()) {
            text(englishNote(TR_NOOP("Stopped by an error - {0}"), {e.error}), UiItem::Tone::Bad);
        } else if (e.historyAll > 0) {
            UiItem bar;
            bar.kind = UiItem::Kind::Progress;
            bar.fraction = (double)e.historyDone / (double)e.historyAll;
            bar.text = std::string(TR_NOOP("Reading older game logs")) + "  \u00B7  " +
                       englishNote(TR_NOOP("{0} of {1}"), {std::to_string(e.historyDone), std::to_string(e.historyAll)});
            out.push_back(bar);
        }
        UiItem buttons;
        buttons.kind = UiItem::Kind::Buttons;
        auto button = [&](const std::string& id, const std::string& label, const std::string& kind) {
            buttons.optionIds.push_back(id);
            buttons.options.push_back(label);
            buttons.kinds.push_back(kind);
        };
        // an update offered comes first and lit, Open behind it
        const bool updateFirst = update && !e.busy;
        if (updateFirst) button("install:" + e.id, englishNote(TR_NOOP("Update to {0}"), {e.offered}), "primary");
        if (e.running) button("open:" + e.id, TR_NOOP("Open"), updateFirst ? "plain" : "primary");
        if (e.busy) button("", TR_NOOP("Installing..."), "plain");
        if (!e.running && e.problem.empty()) button("restart:" + e.id, TR_NOOP("Start again"), "plain");
        // on the rail or not: the list kept tidy
        if (e.problem.empty()) button((e.shown ? "hide:" : "show:") + e.id, TR_NOOP("Show"), e.shown ? "ticked" : "tick");
        const bool armed = pluginRemoveArmed_ == e.id && armedFresh;
        button("remove:" + e.id, armed ? TR_NOOP("Click again to remove") : TR_NOOP("Remove"), "danger");
        out.push_back(buttons);
        UiItem end;
        end.kind = UiItem::Kind::CardEnd;
        out.push_back(end);
    }
    if (!any) text(TR_NOOP("No plugins installed"), UiItem::Tone::Dim);

    heading(TR_NOOP("AVAILABLE"));
    bool offeredAny = false;
    for (const auto& e : pluginList_) {
        if (e.installed || e.offered.empty()) continue;
        offeredAny = true;
        UiItem card;
        card.kind = UiItem::Kind::Card;
        card.id = "o:" + e.id;
        card.text = e.name;
        card.value = e.offered + (e.offeredText.empty() ? std::string() : "  \u00B7  " + e.offeredText);
        card.open = true;
        const bool tooNew = Plugins::needsNewerBedrock(e.offeredNeeds, BEDROCK_VERSION);
        if (tooNew) {
            card.chip = englishNote(TR_NOOP("NEEDS BEDROCK {0}"), {e.offeredNeeds});
            card.tone = UiItem::Tone::Warn;
        }
        out.push_back(card);
        UiItem buttons;
        buttons.kind = UiItem::Kind::Buttons;
        if (e.busy) {
            buttons.optionIds.push_back("");
            buttons.options.push_back(TR_NOOP("Installing..."));
            buttons.kinds.push_back("plain");
        } else if (!tooNew) {
            buttons.optionIds.push_back("install:" + e.id);
            buttons.options.push_back(TR_NOOP("Install"));
            buttons.kinds.push_back("primary");
        } else {
            text(TR_NOOP("Update Bedrock to install it"), UiItem::Tone::Dim);
        }
        if (!buttons.options.empty()) out.push_back(buttons);
        UiItem end;
        end.kind = UiItem::Kind::CardEnd;
        out.push_back(end);
    }
    if (!pluginServerNote_.empty()) {
        text(pluginServerNote_, UiItem::Tone::Dim);
    } else if (!offeredAny) {
        text(TR_NOOP("No other plugins available"), UiItem::Tone::Dim);
    }
    UiItem again;
    again.kind = UiItem::Kind::Buttons;
    again.optionIds.push_back("refresh");
    again.options.push_back(TR_NOOP("Check again"));
    again.kinds.push_back("plain");
    out.push_back(again);
    return out;
}

float MinerGUI::paintPluginPieces(Gdiplus::Graphics& g, const std::vector<Plugins::UiItem>& items, int cw, float top,
                                  bool draw, std::vector<float>& cardEnds, float stopBelow) {
    using Plugins::UiItem;
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font bodyFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font chipFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat centre;
    centre.SetAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat oneLine;
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat rightLine;
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    rightLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    // ...and the same two broken into lines, for a title or a label that
    // does not fit on one: on a 480 px page a cut loses the end of a name
    Gdiplus::StringFormat lines;
    lines.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    lines.SetTrimming(Gdiplus::StringTrimmingNone);
    Gdiplus::StringFormat rightLines;
    rightLines.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLines.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightLines.SetTrimming(Gdiplus::StringTrimmingNone);

    const float M = (float)scale(MARGIN);
    const float right = (float)cw - M;
    const float padX = scaleF(14);
    const float left = M + padX, edge = right - padX;
    // a colour for a tone, `plain` where it has none
    auto toneColour = [&](UiItem::Tone t, const Gdiplus::Color& plain) {
        switch (t) {
            case UiItem::Tone::Good: return COL_GREEN;
            case UiItem::Tone::Warn: return COL_YELLOW;
            case UiItem::Tone::Bad: return COL_RED;
            case UiItem::Tone::Dim: return COL_TEXT_FAINT;
            default: return plain;
        }
    };
    auto width = [&](const std::wstring& t, const Gdiplus::Font& f) {
        Gdiplus::RectF w;
        g.MeasureString(t.c_str(), -1, &f, Gdiplus::PointF(0, 0), &w);
        return w.Width;
    };
    // A text in lines `room` wide, broken where its parts meet (fitLines):
    // the measuring and the drawing both ask, so the rows, the card ends
    // and the scrolling agree
    auto fit = [&](const std::wstring& t, const Gdiplus::Font& f, float room) { return fitLines(g, t, f, room); };
    auto hit = [&](const Gdiplus::RectF& r, int kind, const std::string& id, int value) {
        if (draw) pluginHits_.push_back({r, kind, id, value});
    };
    float y = top;
    size_t card = 0;          // the cards met so far
    bool inOpen = false;      // inside an open card
    auto closeCard = [&]() {
        if (!inOpen) return;
        y += scaleF(8);
        if (!draw) {
            if (cardEnds.size() < card) cardEnds.resize(card, y);
            cardEnds[card - 1] = y;
        }
        y += scaleF(12);
        inOpen = false;
    };
    for (size_t n = 0; n < items.size(); n++) {
        const UiItem& it = items[n];
        // what lies below the pane is not drawn: the measuring knows its height
        if (draw && y > stopBelow) break;
        switch (it.kind) {
            case UiItem::Kind::Heading: {
                closeCard();
                if (y > top) y += scaleF(10);
                if (draw) {
                    const std::wstring t = shownW(it.text);
                    g.DrawString(t.c_str(), -1, &headFont, Gdiplus::PointF(left, y), &faintBrush);
                    // ...and just after it its mark, the cards' pill in the warning colour
                    const std::wstring markText = shownW(it.mark);
                    if (!markText.empty()) {
                        Gdiplus::RectF size;
                        g.MeasureString(t.c_str(), -1, &headFont, Gdiplus::PointF(0, 0), &size);
                        const float markW = width(markText, chipFont) + scaleF(18);
                        const float x = (std::min)(left + size.Width + scaleF(6), edge - markW);
                        const Gdiplus::RectF pill(x, y + size.Height / 2.0f - scaleF(10), markW, scaleF(20));
                        const Gdiplus::Color colour = toneColour(UiItem::Tone::Warn, COL_ACCENT);
                        fillRoundRect(g, pill, pill.Height / 2.0f, tint(colour, 36));
                        Gdiplus::SolidBrush ink(colour);
                        g.DrawString(markText.c_str(), -1, &chipFont, pill, &centre, &ink);
                    }
                }
                y += scaleF(28);
                break;
            }
            case UiItem::Kind::Text: {
                const std::wstring t = shownW(it.text);
                Gdiplus::RectF box(left, y, edge - left, scaleF(2000)), measured;
                g.MeasureString(t.c_str(), -1, &bodyFont, box, nullptr, &measured);
                if (draw) {
                    Gdiplus::SolidBrush ink(toneColour(it.tone, COL_TEXT_DIM));
                    g.DrawString(t.c_str(), -1, &bodyFont, box, nullptr, &ink);
                }
                y += measured.Height + scaleF(6);
                break;
            }
            case UiItem::Kind::Tabs:
            case UiItem::Kind::Chips: {
                const bool tabs = it.kind == UiItem::Kind::Tabs;
                const Gdiplus::Font& font = tabs ? buttonFont : chipFont;
                const float h = scaleF(tabs ? 28 : 22);
                float x = left;
                for (size_t k = 0; k < it.options.size(); k++) {
                    const std::wstring label = shownW(it.options[k]);
                    const float w = width(label, font) + scaleF(tabs ? 28 : 20);
                    if (x > left && x + w > edge) {
                        x = left;
                        y += h + scaleF(6);
                    }
                    const Gdiplus::RectF box(x, y, w, h);
                    if (draw) {
                        const bool hot = isHot(hoverPlugins_, box);
                        if ((int)k + 1 == it.picked) {
                            drawButton(g, box, label.c_str(), font, ButtonKind::Selected, hot,
                                       tabs ? scaleF(R_CONTROL) : h / 2.0f);
                        } else {
                            fillRoundRect(g, box, tabs ? scaleF(R_CONTROL) : h / 2.0f, hot ? COL_HOVER : COL_CARD_HI);
                            g.DrawString(label.c_str(), -1, &font, box, &centre, hot ? &textBrush : &dimBrush);
                        }
                    }
                    hit(box, 1, it.id, (int)k + 1);
                    x += w + scaleF(6);
                }
                y += h + scaleF(tabs ? 14 : 10);
                break;
            }
            case UiItem::Kind::Search: {
                const float h = scaleF(26);
                const Gdiplus::RectF box(left, y, (std::min)(scaleF(340), edge - left), h);
                const bool typing = pluginTyping_ == it.id && !pluginTypingNumber_;
                if (draw) {
                    const float round = h / 2.0f;
                    fillRoundRect(g, box, round,
                                  typing ? COL_CARD_HI : (isHot(hoverPlugins_, box) ? COL_HOVER : COL_CARD_HI));
                    if (typing) {
                        const float ring = scaleF(2);
                        strokeRoundRect(g, Gdiplus::RectF(box.X - ring, box.Y - ring, box.Width + 2 * ring, box.Height + 2 * ring),
                                        round + ring, tint(COL_ACCENT, 46), ring);
                        strokeRoundRect(g, box, round, tint(COL_ACCENT, 210));
                    }
                    {
                        Gdiplus::Pen lens(typing ? COL_ACCENT : COL_TEXT_FAINT, scaleF(1.4f));
                        lens.SetStartCap(Gdiplus::LineCapRound);
                        lens.SetEndCap(Gdiplus::LineCapRound);
                        const float r = scaleF(3.8f);
                        const float lx = box.X + scaleF(14), ly = box.Y + h / 2.0f - scaleF(1);
                        g.DrawEllipse(&lens, lx - r, ly - r, 2 * r, 2 * r);
                        const float rim = r * 0.72f;
                        g.DrawLine(&lens, lx + rim, ly + rim, lx + rim + scaleF(3), ly + rim + scaleF(3));
                    }
                    const Gdiplus::RectF typed(box.X + scaleF(24), box.Y, box.Width - scaleF(34), box.Height);
                    const std::wstring words = shownW(it.text);
                    if (words.empty() && !typing) {
                        g.DrawString(toW(it.value).c_str(), -1, &subFont, typed, &oneLine, &faintBrush);
                    } else {
                        g.DrawString(words.c_str(), -1, &subFont, typed, &oneLine, &textBrush);
                    }
                    if (typing) drawSearchCaret(g, words, subFont, typed, oneLine, box, scaleF(1));
                }
                hit(box, 6, it.id, 0);
                y += h + scaleF(12);
                break;
            }
            case UiItem::Kind::Card: {
                closeCard();
                card++;
                const bool open = it.open;
                // the chip at the right, then the title and the line under it
                // in what is left, each on more lines where it does not fit
                const std::wstring chipText = shownW(it.chip);
                const float chipW = chipText.empty() ? 0.0f : width(chipText, chipFont) + scaleF(18);
                // ...and left of it the card's mark, a word in the warning colour
                const std::wstring markText = shownW(it.mark);
                const float markW = markText.empty() ? 0.0f : width(markText, chipFont) + scaleF(18);
                const float pillsW = chipW + (markW > 0 ? markW + (chipW > 0 ? scaleF(6) : 0.0f) : 0.0f);
                const float chipLeft = pillsW == 0 ? edge : edge - pillsW - scaleF(12);
                const Fitted title = fit(shownW(it.text), nameFont, chipLeft - left);
                const Fitted sub = fit(toW(it.value), subFont, chipLeft - left);
                // ...and the note, a third line and fainter, where there is one
                // (in the subtitle's place where that is empty)
                const Fitted note = fit(toW(it.note), subFont, chipLeft - left);
                const float noteH = note.text.empty() ? 0.0f : (it.value.empty() ? 0.0f : scaleF(16)) + note.more;
                const float headH = scaleF(46) + title.more + sub.more + noteH;
                const Gdiplus::RectF head(M, y - scaleF(4), right - M, headH);
                if (draw) {
                    if (open) {
                        const float bottom = card <= cardEnds.size() ? cardEnds[card - 1] : y + headH;
                        const Gdiplus::RectF band(M, y - scaleF(4), right - M, bottom - (y - scaleF(4)));
                        dropShadow(g, band, scaleF(R_CARD), scaleF(10));
                        fillRoundRect(g, band, scaleF(R_CARD), COL_CARD);
                        cardLight(g, band, scaleF(R_CARD), scaleF(44));
                        if (pluginShown_.empty()) cardEdge(g, band, scaleF(R_CARD));
                        else strokeRoundRect(g, band, scaleF(R_CARD), tint(COL_ACCENT, 150));
                    } else if (isHot(hoverPlugins_, head)) {
                        fillRoundRect(g, head, scaleF(R_CONTROL), COL_CARD);
                    }
                    if (!chipText.empty()) {
                        const Gdiplus::RectF pill(edge - chipW, y + scaleF(5), chipW, scaleF(20));
                        const Gdiplus::Color colour = toneColour(it.tone, COL_ACCENT);
                        fillRoundRect(g, pill, pill.Height / 2.0f, tint(colour, 36));
                        Gdiplus::SolidBrush ink(colour);
                        g.DrawString(chipText.c_str(), -1, &chipFont, pill, &centre, &ink);
                    }
                    if (!markText.empty()) {
                        const Gdiplus::RectF pill(edge - pillsW, y + scaleF(5), markW, scaleF(20));
                        const Gdiplus::Color colour = toneColour(UiItem::Tone::Warn, COL_ACCENT);
                        fillRoundRect(g, pill, pill.Height / 2.0f, tint(colour, 36));
                        Gdiplus::SolidBrush ink(colour);
                        g.DrawString(markText.c_str(), -1, &chipFont, pill, &centre, &ink);
                    }
                    // a faint card, one that matters less, a step dimmer throughout
                    g.DrawString(title.text.c_str(), -1, &nameFont,
                                 Gdiplus::RectF(left, y, chipLeft - left, scaleF(22) + title.more),
                                 title.more > 0 ? &lines : &oneLine, it.faint ? &dimBrush : &textBrush);
                    const float subY = y + scaleF(21) + title.more;
                    if (!sub.text.empty()) {
                        g.DrawString(sub.text.c_str(), -1, &subFont,
                                     Gdiplus::RectF(left, subY, chipLeft - left, scaleF(16) + sub.more),
                                     sub.more > 0 ? &lines : &oneLine, it.faint ? &faintBrush : &dimBrush);
                    }
                    if (!note.text.empty()) {
                        const float noteY = sub.text.empty() ? subY : subY + scaleF(16) + sub.more;
                        g.DrawString(note.text.c_str(), -1, &subFont,
                                     Gdiplus::RectF(left, noteY, chipLeft - left, scaleF(16) + note.more),
                                     note.more > 0 ? &lines : &oneLine, &faintBrush);
                    }
                    // a fold mark at the left edge, where a plugin's card opens and shuts
                    if (!pluginShown_.empty()) {
                        Gdiplus::Pen mark(open ? COL_ACCENT : COL_TEXT_FAINT, scaleF(1.4f));
                        mark.SetStartCap(Gdiplus::LineCapRound);
                        mark.SetEndCap(Gdiplus::LineCapRound);
                        const float cx = M + scaleF(6), cy = y + scaleF(11);
                        if (open) {
                            g.DrawLine(&mark, cx - scaleF(3), cy - scaleF(1.5f), cx, cy + scaleF(1.5f));
                            g.DrawLine(&mark, cx, cy + scaleF(1.5f), cx + scaleF(3), cy - scaleF(1.5f));
                        } else {
                            g.DrawLine(&mark, cx - scaleF(1.5f), cy - scaleF(3), cx + scaleF(1.5f), cy);
                            g.DrawLine(&mark, cx + scaleF(1.5f), cy, cx - scaleF(1.5f), cy + scaleF(3));
                        }
                    }
                }
                if (!pluginShown_.empty()) hit(head, 2, it.id, 0);
                y += headH;
                if (open) {
                    inOpen = true;
                } else {
                    y += scaleF(4);
                }
                break;
            }
            case UiItem::Kind::CardEnd:
                closeCard();
                break;
            case UiItem::Kind::Row: {
                const std::wstring value = toW(it.value);
                const float vw = (std::min)(width(value, bodyFont) + scaleF(4), (edge - left) * 0.6f);
                const float labelW = edge - left - vw - scaleF(10);
                const Fitted label = fit(shownW(it.text), bodyFont, labelW);
                const Fitted shown = fit(value, bodyFont, vw);
                const float h = scaleF(20) + (std::max)(label.more, shown.more);
                // a row with an id opens and shuts as a card's head does
                const bool opens = !it.id.empty();
                const Gdiplus::RectF whole(M, y, right - M, h);
                if (draw) {
                    if (opens && isHot(hoverPlugins_, whole)) fillRoundRect(g, whole, scaleF(R_CONTROL), COL_CARD);
                    g.DrawString(label.text.c_str(), -1, &bodyFont, Gdiplus::RectF(left, y, labelW, h),
                                 label.more > 0 ? &lines : &oneLine, &dimBrush);
                    Gdiplus::SolidBrush ink(toneColour(it.tone, COL_TEXT));
                    g.DrawString(shown.text.c_str(), -1, &bodyFont, Gdiplus::RectF(edge - vw, y, vw, h),
                                 shown.more > 0 ? &rightLines : &rightLine, &ink);
                    if (opens && !pluginShown_.empty()) {
                        Gdiplus::Pen mark(it.open ? COL_ACCENT : COL_TEXT_FAINT, scaleF(1.4f));
                        mark.SetStartCap(Gdiplus::LineCapRound);
                        mark.SetEndCap(Gdiplus::LineCapRound);
                        const float cx = M + scaleF(6), cy = y + scaleF(10);
                        if (it.open) {
                            g.DrawLine(&mark, cx - scaleF(3), cy - scaleF(1.5f), cx, cy + scaleF(1.5f));
                            g.DrawLine(&mark, cx, cy + scaleF(1.5f), cx + scaleF(3), cy - scaleF(1.5f));
                        } else {
                            g.DrawLine(&mark, cx - scaleF(1.5f), cy - scaleF(3), cx + scaleF(1.5f), cy);
                            g.DrawLine(&mark, cx + scaleF(1.5f), cy, cx - scaleF(1.5f), cy + scaleF(3));
                        }
                    }
                }
                if (opens && !pluginShown_.empty()) hit(whole, 2, it.id, 0);
                y += h;
                break;
            }
            case UiItem::Kind::Counter: {
                // the label beside the counter on as many lines as it takes,
                // the counter in the middle of them
                const float ctrlH = scaleF(26);
                const float bw = scaleF(26), vw = scaleF(64);
                const float minusX = edge - bw - scaleF(4) - vw - scaleF(4) - bw;
                const float labelW = minusX - left - scaleF(10);
                const Fitted label = fit(shownW(it.text), bodyFont, labelW);
                const float h = ctrlH + label.more;
                const float cy = y + label.more / 2.0f;
                const Gdiplus::RectF plus(edge - bw, cy, bw, ctrlH);
                const Gdiplus::RectF value(plus.X - scaleF(4) - vw, cy, vw, ctrlH);
                const Gdiplus::RectF minus(value.X - scaleF(4) - bw, cy, bw, ctrlH);
                const bool typing = pluginTyping_ == it.id && pluginTypingNumber_;
                if (draw) {
                    Gdiplus::SolidBrush ink(toneColour(it.tone, COL_TEXT));
                    g.DrawString(label.text.c_str(), -1, &bodyFont, Gdiplus::RectF(left, y, labelW, h),
                                 label.more > 0 ? &lines : &oneLine, it.tone == UiItem::Tone::Plain ? &textBrush : &ink);
                    drawButton(g, minus, L"\u2212", buttonFont, ButtonKind::Secondary, isHot(hoverPlugins_, minus),
                               scaleF(R_CONTROL));
                    drawButton(g, plus, L"+", buttonFont, ButtonKind::Secondary, isHot(hoverPlugins_, plus),
                               scaleF(R_CONTROL));
                    fillRoundRect(g, value, scaleF(R_CONTROL), typing ? COL_CARD_HI : COL_BG);
                    strokeRoundRect(g, value, scaleF(R_CONTROL),
                                    typing ? tint(COL_ACCENT, 210)
                                           : isHot(hoverPlugins_, value) ? tint(COL_TEXT, 40) : COL_BORDER);
                    const std::wstring figure = typing ? pluginNumber_ : toW(it.value);
                    Gdiplus::SolidBrush figureInk(typing ? COL_ACCENT : toneColour(it.tone, COL_TEXT));
                    g.DrawString(figure.c_str(), -1, &numFont, value, &centre, &figureInk);
                }
                hit(minus, 4, it.id, -1);
                hit(plus, 4, it.id, 1);
                hit(value, 5, it.id, 0);
                y += h + scaleF(4);
                break;
            }
            case UiItem::Kind::Number: {
                // the label at the left, a wide field at the right: the figure
                // with its thousands marked, the unit faint after it
                const float ctrlH = scaleF(30);
                const float fieldW = (std::min)(scaleF(190), (edge - left) * 0.55f);
                const float labelW = edge - left - fieldW - scaleF(12);
                const Fitted label = fit(shownW(it.text), bodyFont, labelW);
                const float h = (std::max)(ctrlH, scaleF(20) + label.more);
                const Gdiplus::RectF field(edge - fieldW, y + (h - ctrlH) / 2.0f, fieldW, ctrlH);
                const bool typing = pluginTyping_ == it.id && pluginTypingNumber_;
                if (draw) {
                    g.DrawString(label.text.c_str(), -1, &bodyFont, Gdiplus::RectF(left, y, labelW, h),
                                 label.more > 0 ? &lines : &oneLine, &textBrush);
                    fillRoundRect(g, field, scaleF(R_CONTROL), typing ? COL_CARD_HI : COL_BG);
                    strokeRoundRect(g, field, scaleF(R_CONTROL),
                                    typing ? tint(COL_ACCENT, 210)
                                           : isHot(hoverPlugins_, field) ? tint(COL_TEXT, 40) : COL_BORDER);
                    std::wstring figure = typing ? pluginNumber_ : toW(it.value);
                    for (int k = (int)figure.size() - 3; k > 0; k -= 3) figure.insert((size_t)k, L",");
                    const std::wstring unit = toW(it.note);
                    const float unitW = unit.empty() ? 0.0f : width(unit, subFont) + scaleF(10);
                    const Gdiplus::RectF inner(field.X + scaleF(10), field.Y, field.Width - scaleF(20) - unitW, field.Height);
                    Gdiplus::SolidBrush figureInk(typing ? COL_ACCENT : COL_TEXT);
                    g.DrawString(figure.c_str(), -1, &numFont, inner, &rightLine, &figureInk);
                    if (!unit.empty()) {
                        g.DrawString(unit.c_str(), -1, &subFont,
                                     Gdiplus::RectF(field.GetRight() - scaleF(10) - unitW + scaleF(6), field.Y, unitW, field.Height),
                                     &oneLine, &faintBrush);
                    }
                    if (typing) {
                        const float end = inner.GetRight() + scaleF(2);
                        Gdiplus::Pen caret(COL_ACCENT, scaleF(1.2f));
                        g.DrawLine(&caret, end, field.Y + scaleF(6), end, field.GetBottom() - scaleF(6));
                    }
                }
                hit(field, 5, it.id, 1);
                y += h + scaleF(6);
                break;
            }
            case UiItem::Kind::Buttons: {
                if (it.options.empty()) break;
                const float h = scaleF(30);
                y += scaleF(4);
                float x = left;
                for (size_t k = 0; k < it.options.size(); k++) {
                    const std::wstring label = shownW(it.options[k]);
                    const float w = (std::max)(scaleF(96), width(label, buttonFont) + scaleF(32));
                    if (x > left && x + w > edge) {
                        x = left;
                        y += h + scaleF(6);
                    }
                    const Gdiplus::RectF box(x, y, w, h);
                    const std::string& kind = k < it.kinds.size() ? it.kinds[k] : std::string();
                    const std::string& id = k < it.optionIds.size() ? it.optionIds[k] : std::string();
                    const ButtonKind look = kind == "primary" ? ButtonKind::Primary
                                            : kind == "danger" ? ButtonKind::Danger
                                                               : ButtonKind::Secondary;
                    const bool tick = kind == "tick" || kind == "ticked";
                    if (draw && tick) {
                        // a box to tick, as the Datarunner's: the box, then its word
                        const bool hot = !id.empty() && isHot(hoverPlugins_, box);
                        drawButton(g, box, L"", buttonFont, ButtonKind::Secondary, hot, scaleF(R_CONTROL));
                        const float boxS = scaleF(11);
                        const Gdiplus::RectF mark(box.X + scaleF(12), box.Y + (h - boxS) / 2.0f, boxS, boxS);
                        if (kind == "ticked") {
                            fillRoundRect(g, mark, scaleF(2), COL_ACCENT);
                            Gdiplus::Pen pen(COL_ACCENT_INK, scaleF(1.8f));
                            g.DrawLine(&pen, mark.X + scaleF(2.5f), mark.Y + scaleF(5.5f), mark.X + scaleF(4.5f), mark.Y + scaleF(8));
                            g.DrawLine(&pen, mark.X + scaleF(4.5f), mark.Y + scaleF(8), mark.X + scaleF(8.5f), mark.Y + scaleF(3));
                        } else {
                            strokeRoundRect(g, mark, scaleF(2), hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
                        }
                        Gdiplus::SolidBrush ink(hot ? COL_TEXT : tint(COL_TEXT, 215));
                        g.DrawString(label.c_str(), -1, &buttonFont,
                                     Gdiplus::RectF(mark.GetRight() + scaleF(7), box.Y, box.GetRight() - mark.GetRight() - scaleF(7), h),
                                     &oneLine, &ink);
                    } else if (draw) {
                        drawButton(g, box, label.c_str(), buttonFont, look, !id.empty() && isHot(hoverPlugins_, box),
                                   scaleF(R_CONTROL));
                    }
                    if (!id.empty()) hit(box, 3, id, 0);
                    x += w + scaleF(8);
                }
                y += h + scaleF(8);
                break;
            }
            case UiItem::Kind::Progress: {
                const Fitted words = fit(shownW(it.text), subFont, edge - left);
                if (draw) {
                    if (!words.text.empty()) {
                        g.DrawString(words.text.c_str(), -1, &subFont, Gdiplus::RectF(left, y, edge - left, scaleF(16) + words.more),
                                     words.more > 0 ? &lines : &oneLine, &dimBrush);
                    }
                    const Gdiplus::RectF track(left, y + scaleF(19) + words.more, edge - left, scaleF(6));
                    fillRoundRect(g, track, track.Height / 2.0f, COL_CARD_HI);
                    if (it.fraction > 0) {
                        const Gdiplus::RectF done(track.X, track.Y, (std::max)(track.Height, (float)(track.Width * it.fraction)),
                                                  track.Height);
                        fillRoundRect(g, done, track.Height / 2.0f, toneColour(it.tone, COL_ACCENT));
                    }
                }
                y += scaleF(32) + words.more;
                break;
            }
            case UiItem::Kind::Gap:
                y += scaleF(10);
                break;
        }
    }
    closeCard();
    return y - top;
}

bool MinerGUI::copyText(const std::string& text) {
    // lines as Windows has them on the clipboard
    std::wstring w;
    for (wchar_t c : toW(text)) {
        if (c == L'\n') w += L'\r';
        if (c != L'\r') w += c;
    }
    return putOnClipboard(plugins_ ? plugins_ : hwnd_, w);
}

void MinerGUI::paintPluginsTo(HDC hdc) {
    if (plugins_) paintPlugins(hdc);
}

void MinerGUI::paintPlugins(HDC hdc) {
    RECT rc;
    GetClientRect(plugins_, &rc);
    const int cw = rc.right, ch = rc.bottom;
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        Gdiplus::SolidBrush bg(COL_BG);
        g.FillRectangle(&bg, 0, 0, cw, ch);
        paintPluginView(g, cw, ch, false);
    }
    BitBlt(hdc, 0, 0, cw, ch, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

void MinerGUI::paintPluginView(Gdiplus::Graphics& g, int cw, int ch, bool page) {
    // the pointer as the pieces know it: the window's own, or the main
    // window's over its page (its pixels the page's, onPaint)
    const POINT keptHover = hoverPlugins_;
    if (page) hoverPlugins_ = hoverMain_;
    {
        pluginHits_.clear();

        Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font footFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
        Gdiplus::SolidBrush accentBrush(COL_ACCENT);
        Gdiplus::StringFormat oneLine;
        oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        const float M = (float)scale(MARGIN);
        const float right = (float)cw - M;

        // the title: the plugin's own, or the list's; a way back to the list
        // at the right while a plugin is open. On the main window's page
        // the title and its line are the window's header's, as the scan's
        // are, and the rail is the way back.
        float titleRight = right;
        float top = scaleF(68);
        float footY = (float)ch - scaleF(38);
        if (page) {
            top = scaleF(64);
            footY = (float)ch - scaleF(32);
        } else if (!pluginShown_.empty()) {
            const wchar_t* back = tr(L"All plugins");
            Gdiplus::RectF w;
            g.MeasureString(back, -1, &buttonFont, Gdiplus::PointF(0, 0), &w);
            const Gdiplus::RectF box(right - w.Width - scaleF(28), scaleF(14), w.Width + scaleF(28), scaleF(28));
            drawButton(g, box, back, buttonFont, ButtonKind::Secondary, isHot(hoverPlugins_, box), scaleF(R_CONTROL));
            pluginHits_.push_back({box, 7, "", 0});
            titleRight = box.X - scaleF(12);
        }
        if (!page) {
            g.FillRectangle(&accentBrush, M, (float)scale(18), scaleF(8), scaleF(8));
            g.DrawString(shownW(pluginCurrent_.title).c_str(), -1, &markFont,
                         Gdiplus::RectF(M + scaleF(14), (float)scale(6), titleRight - M - scaleF(14), scaleF(30)),
                         &oneLine, &textBrush);
            g.DrawString(shownW(pluginCurrent_.subtitle).c_str(), -1, &subFont,
                         Gdiplus::RectF(M + scaleF(15), (float)scale(36), titleRight - M - scaleF(15), scaleF(16)),
                         &oneLine, &dimBrush);
        }

        // the pieces, in a pane that scrolls
        const float viewH = footY - scaleF(8) - top;
        std::vector<float> cardEnds;
        const float contentH = paintPluginPieces(g, pluginCurrent_.items, cw, 0.0f, false, cardEnds);
        pluginScroll_ = std::clamp(pluginScroll_, 0.0f, (std::max)(0.0f, contentH - viewH));
        for (float& e : cardEnds) e += top - pluginScroll_;
        {
            const Gdiplus::GraphicsState kept = g.Save();
            g.SetClip(Gdiplus::RectF(0, top - scaleF(6), (float)cw, viewH + scaleF(10)));
            paintPluginPieces(g, pluginCurrent_.items, cw, top - pluginScroll_, true, cardEnds, top + viewH + scaleF(10));
            g.Restore(kept);
        }
        // what is under the pane's edges cannot be clicked
        pluginHits_.erase(std::remove_if(pluginHits_.begin(), pluginHits_.end(),
                                         [&](const PluginHit& h) {
                                             return h.kind != 7 && (h.rect.GetBottom() < top || h.rect.Y > top + viewH);
                                         }),
                          pluginHits_.end());
        // a bar at the right where there is more than the pane holds
        if (contentH > viewH + 1.0f) {
            const float trackH = viewH;
            const float barH = (std::max)(scaleF(30), trackH * viewH / contentH);
            const float barY = top + (trackH - barH) * (pluginScroll_ / (contentH - viewH));
            fillRoundRect(g, Gdiplus::RectF(right + scaleF(5), barY, scaleF(4), barH), scaleF(2), tint(COL_TEXT, 50));
        }

        // the foot: what the plugin last said, or why it stopped, or how far
        // its older logs are read
        std::wstring foot;
        Gdiplus::SolidBrush* footBrush = &faintBrush;
        if (!pluginShown_.empty()) {
            for (const auto& e : pluginList_) {
                if (e.id != pluginShown_) continue;
                if (!e.error.empty()) {
                    foot = tr(L"STOPPED - ") + shownW(e.error);
                    footBrush = nullptr;
                } else if (e.historyAll > 0) {
                    foot = tr(L"Reading older game logs  \u00B7  ") + std::to_wstring(e.historyDone) + tr(L" of ") +
                           std::to_wstring(e.historyAll);
                    footBrush = &dimBrush;
                } else if (pluginNoteShowing() && pluginNoteId_ == e.id) {
                    foot = shownW(pluginNote_);
                    footBrush = &accentBrush;
                } else {
                    foot = toW(e.name + " " + e.version);
                }
            }
        }
        Gdiplus::SolidBrush redBrush(COL_RED);
        if (!foot.empty()) hairline(g, M, footY, right);
        g.DrawString(foot.c_str(), -1, &footFont, Gdiplus::RectF(M, footY + scaleF(8), right - M, scaleF(18)), &oneLine,
                     footBrush ? footBrush : &redBrush);
    }
    hoverPlugins_ = keptHover;
}

void MinerGUI::endPluginTyping(bool keep) {
    if (pluginTyping_.empty()) return;
    if (pluginTypingNumber_ && keep && !pluginShown_.empty()) {
        // the figure typed goes to the plugin with its next draw
        const std::string figures = fromW(pluginNumber_);
        if (!figures.empty()) pluginUi_[pluginShown_].numbers[pluginTyping_] = std::atoll(figures.c_str());
    }
    const bool number = pluginTypingNumber_;
    pluginTyping_.clear();
    pluginTypingNumber_ = false;
    pluginNumber_.clear();
    if (number && keep) refreshPluginView(true);
}

void MinerGUI::pluginClicked(const PluginHit& hit, HWND host) {
    const bool page = host == hwnd_;
    if (hit.kind == 7) {
        openPlugin("");
        return;
    }
    if (pluginShown_.empty()) {
        // the list: Bedrock's own buttons
        if (hit.kind != 3) return;
        const size_t colon = hit.id.find(':');
        const std::string action = hit.id.substr(0, colon);
        const std::string id = colon == std::string::npos ? std::string() : hit.id.substr(colon + 1);
        if (action == "open") {
            if (page) showPluginPage(id);
            else openPlugin(id);
            return;
        }
        if (action == "remove") {
            const auto now = std::chrono::steady_clock::now();
            if (pluginRemoveArmed_ != id || now - pluginRemoveAt_ > std::chrono::seconds(5)) {
                pluginRemoveArmed_ = id;
                pluginRemoveAt_ = now;
                refreshPluginView(false);
                return;
            }
            pluginRemoveArmed_.clear();
        }
        if (pluginAction_) pluginAction_(id, action);
        refreshPluginView(false);
        return;
    }
    Plugins::UiState& state = pluginUi_[pluginShown_];
    switch (hit.kind) {
        case 1:
            state.picks[hit.id] = hit.value;
            pluginScroll_ = 0;
            break;
        case 2:
            if (!state.open.erase(hit.id)) state.open.insert(hit.id);
            state.clicked = hit.id;
            break;
        case 3:
            state.clicked = hit.id;
            break;
        case 4:
            state.clicked = hit.id + (hit.value < 0 ? ":-" : ":+");
            break;
        case 5:
            pluginTyping_ = hit.id;
            pluginTypingNumber_ = true;
            pluginNumberDigits_ = hit.value == 1 ? 12 : 6;   // a number field's, a counter's
            pluginNumber_.clear();
            if (host) SetFocus(host);
            return;
        case 6:
            pluginTyping_ = hit.id;
            pluginTypingNumber_ = false;
            if (host) SetFocus(host);
            return;
        default:
            return;
    }
    refreshPluginView(true);
}

// a click anywhere takes the keys from the field that had them - a
// counter keeps the figure typed into it
void MinerGUI::pluginPress(HWND host, float px, float py) {
    const std::string typing = pluginTyping_;
    for (const auto& h : pluginHits_) {
        if (!h.rect.Contains(px, py)) continue;
        if (!(h.id == typing && (h.kind == 5 || h.kind == 6))) endPluginTyping(true);
        const PluginHit hit = h;   // the list is drawn anew under it
        pluginClicked(hit, host);
        InvalidateRect(host, nullptr, FALSE);
        return;
    }
    if (!typing.empty()) {
        endPluginTyping(true);
        InvalidateRect(host, nullptr, FALSE);
    }
}

bool MinerGUI::pluginChar(HWND host, wchar_t c) {
    if (pluginTyping_.empty() || pluginShown_.empty()) return false;
    if (pluginTypingNumber_) {
        if (c == VK_BACK) {
            if (!pluginNumber_.empty()) pluginNumber_.pop_back();
        } else if (c == VK_RETURN) {
            endPluginTyping(true);
        } else if (c >= L'0' && c <= L'9' && pluginNumber_.size() < pluginNumberDigits_) {
            pluginNumber_ += c;
        }
        InvalidateRect(host, nullptr, FALSE);
        return true;
    }
    std::string& typed = pluginUi_[pluginShown_].typed[pluginTyping_];
    std::wstring words = toW(typed);
    if (c == VK_BACK) {
        if (!words.empty()) words.pop_back();
    } else if (c == VK_RETURN) {
        endPluginTyping(false);
        InvalidateRect(host, nullptr, FALSE);
        return true;
    } else if (c >= L' ' && words.size() < 40) {
        words += c;
    } else {
        return true;
    }
    typed = fromW(words);
    pluginScroll_ = 0;
    refreshPluginView(false);
    InvalidateRect(host, nullptr, FALSE);
    return true;
}

bool MinerGUI::pluginKey(HWND host, WPARAM key) {
    if (key == VK_ESCAPE) {
        // Esc lets go of the field first, then empties a search, then
        // closes the window of their own (a page stays)
        if (!pluginTyping_.empty()) {
            const bool search = !pluginTypingNumber_;
            const std::string id = pluginTyping_;
            endPluginTyping(false);
            if (search && !pluginShown_.empty()) {
                pluginUi_[pluginShown_].typed[id].clear();
                refreshPluginView(false);
            }
            InvalidateRect(host, nullptr, FALSE);
            return true;
        }
        if (host != plugins_) return false;
        togglePlugins();
        return true;
    }
    if (!pluginTyping_.empty()) return false;
    if (key == VK_DOWN || key == VK_UP) {
        pluginScroll_ = (std::max)(0.0f, pluginScroll_ + (key == VK_DOWN ? 1.0f : -1.0f) * scaleF(56));
    } else if (key == VK_NEXT || key == VK_PRIOR) {
        RECT rc;
        GetClientRect(host, &rc);
        const float page = (float)rc.bottom - scaleF(140);
        pluginScroll_ = (std::max)(0.0f, pluginScroll_ + (key == VK_NEXT ? page : -page));
    } else if (key == VK_HOME) {
        pluginScroll_ = 0;
    } else {
        return false;
    }
    InvalidateRect(host, nullptr, FALSE);
    return true;
}

LRESULT MinerGUI::handlePluginsMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintPlugins(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE:
            trackHover(hwnd, hoverPlugins_, lParam);
            return 0;
        case WM_MOUSELEAVE:
            clearHover(hwnd, hoverPlugins_);
            return 0;
        case WM_MOUSEWHEEL: {
            const int notches = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
            pluginScroll_ = (std::max)(0.0f, pluginScroll_ - (float)notches * scaleF(56));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONDOWN:
            pluginPress(hwnd, (float)(short)LOWORD(lParam), (float)(short)HIWORD(lParam));
            return 0;
        case WM_CHAR:
            if (pluginChar(hwnd, (wchar_t)wParam)) return 0;
            break;
        case WM_KEYDOWN:
            if (pluginKey(hwnd, wParam)) return 0;
            break;
        case WM_CLOSE:
            togglePlugins();
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

}  // namespace SCMiner
