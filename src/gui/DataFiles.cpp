// The notes and the player's own things out to a file and back in: the
// file dialog, exporting and importing notes, and the backup card.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

// ---- notes out to a file, and back in -------------------------------------
// The notes live under %LOCALAPPDATA%, which is the right place to keep them
// and the wrong place to ask anybody to go. So: out to a file wherever you
// like, and in from a file somebody handed you.

namespace {

// "2 notes" / "1 note", which reads better than the bare number
std::wstring noteCountText(size_t n) {
    return std::to_wstring((int)n) + (n == 1 ? tr(L" note") : tr(L" notes"));
}

}  // namespace

std::wstring MinerGUI::brokenLink(const std::wstring& text) {
    auto lineAt = [&](size_t pos) {
        int n = 1;
        for (size_t k = 0; k < pos && k < text.size(); k++) {
            if (text[k] == L'\n') n++;
        }
        return n;
    };
    size_t i = 0;
    while (true) {
        const size_t open = text.find(L"[[", i);
        if (open == std::wstring::npos) break;
        const size_t close = text.find(L"]]", open + 2);
        const size_t eol = text.find_first_of(L"\r\n", open);
        if (close == std::wstring::npos || (eol != std::wstring::npos && close > eol)) {
            return tr(L"Line ") + std::to_wstring(lineAt(open)) + tr(L": unclosed [[");
        }
        const std::wstring name = text.substr(open + 2, close - open - 2);
        const auto& table = linkTable();
        if (table.find(normaliseName(name)) == table.end()) {
            return tr(L"Line ") + std::to_wstring(lineAt(open)) + L": [[" + name +
                   tr(L"]] is not a known ore, location or recipe");
        }
        i = close + 2;
    }
    return L"";
}

void MinerGUI::exportNotes(int folder, int note) {
    noteNotice_.clear();
    noteNoticeBad_ = false;
    if (headless_) return;
    saveNote();   // what is being written this minute belongs in the file too
    const auto notes = book_.collect(folder, note);
    if (notes.empty()) {
        noteNotice_ = tr(L"Nothing to export yet");
        noteNoticeBad_ = true;
        return;
    }
    std::wstring suggested = (notes.size() == 1) ? toW(notes.front().name) : tr(L"Bedrock notes");
    // the dialog puts the extension on the end; a dot inside a note's name
    // would otherwise be taken for one
    for (auto& c : suggested) {
        if (c == L'.') c = L' ';
    }
    suggested += L".txt";
    const std::wstring path = askForDataFile(notes_, true, suggested,
                                             dialogFilter({{tr(L"Bedrock notes (*.txt)"), L"*.txt"}, {tr(L"All files"), L"*.*"}}).c_str(),
                                             tr(L"Export notes"), L"txt");
    if (path.empty()) return;   // thought better of it
    const std::string text = NoteBook::writeBundle(notes);
    const std::filesystem::path file(path);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        noteNotice_ = tr(L"Cannot write to ") + file.filename().wstring();
        noteNoticeBad_ = true;
        return;
    }
    out.write(text.data(), (std::streamsize)text.size());
    out.close();
    noteNotice_ = tr(L"Exported ") + noteCountText(notes.size()) + tr(L" to ") + file.filename().wstring();
    // The bundle is one readable text file, which is what makes it worth
    // sending; a picture cannot be in it. Said out loud rather than left to
    // be discovered at the other end, where the note arrives without them.
    // The data backup takes the whole notes folder, pictures and all.
    {
        int withPictures = 0;
        for (int f = 0; f < (int)book_.folders().size(); f++) {
            for (int n = 0; n < (int)book_.folders()[f].notes.size(); n++) {
                if (folder >= 0 && f != folder) continue;
                if (note >= 0 && n != note) continue;
                if (!book_.media(f, n).empty()) withPictures++;
            }
        }
        if (withPictures) {
            noteNotice_ += tr(L"  ·  Pictures not included (") +
                           std::to_wstring(withPictures) +
                           (withPictures == 1 ? tr(L" note has some)") : tr(L" notes have some)"));
        }
    }
    // A [[link]] typed by hand that names nothing would be refused on the way
    // back in. Better said here, beside the file, than at the far end on
    // somebody else's machine.
    for (const auto& n : notes) {
        const std::wstring problem = brokenLink(toW(n.body));
        if (problem.empty()) continue;
        noteNotice_ += tr(L"  \u00B7  Warning: \"") + toW(n.name) + tr(L"\" has ") + problem +
                       tr(L", an import would reject the file");
        noteNoticeBad_ = true;
        break;
    }
}

void MinerGUI::importNotes() {
    noteNotice_.clear();
    noteNoticeBad_ = false;
    if (headless_) return;
    saveNote();
    const std::wstring path = askForDataFile(notes_, false, L"",
                                             dialogFilter({{tr(L"Bedrock notes (*.txt)"), L"*.txt"}, {tr(L"All files"), L"*.*"}}).c_str(),
                                             tr(L"Import notes"), L"txt");
    if (path.empty()) return;   // thought better of it
    importNotesFrom(std::filesystem::path(path));
}

bool MinerGUI::importNotesFrom(const std::filesystem::path& file) {
    noteNotice_.clear();
    noteNoticeBad_ = true;   // most ways out of here are a refusal
    const std::wstring shown = file.filename().wstring();
    std::ifstream in(file, std::ios::binary);
    if (!in.is_open()) {
        noteNotice_ = tr(L"Cannot read ") + shown;
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    std::vector<NoteBook::BundleNote> notes;
    std::string error;
    if (!NoteBook::readBundle(text, notes, error)) {
        noteNotice_ = shownW(error) + tr(L" - Nothing was imported");
        return false;
    }
    // Every [[link]] has to name something this build knows. One that does
    // not is no longer a link, it is a pair of brackets in the middle of a
    // sentence - so the file is refused whole rather than half-read, and
    // what lands is either right or nothing at all.
    for (const auto& n : notes) {
        const std::wstring problem = brokenLink(toW(n.body));
        if (problem.empty()) continue;
        noteNotice_ = L"\"" + toW(n.name) + L"\": " + problem + tr(L" - Nothing was imported");
        return false;
    }
    const int landed = book_.importNotes(notes);
    book_.load();          // the tree sorts itself; read it back as it now is
    noteFolder_ = -1;
    noteIndex_ = -1;
    openNote(-1, -1);
    if (landed == 0) {
        noteNotice_ = tr(L"Nothing could be written - ") + shownW(book_.lastError());
        return false;
    }
    noteNoticeBad_ = false;
    noteNotice_ = tr(L"Imported ") + noteCountText((size_t)landed) + tr(L" from ") + shown;
    if (landed < (int)notes.size()) {
        noteNotice_ += L"  \u00B7  " + std::to_wstring((int)notes.size() - landed) +
                       tr(L" could not be written");
    }
    noteNotice_ += tr(L"  \u00B7  Nothing was overwritten");
    return true;
}

// ---- the player's own things, out to a file and back ----------------------
// The notebook can already travel on its own, but the shopping list, the
// ores being watched for and the blueprint library cannot, and those are
// the things nobody can make again. See DataBackup for the format.

void MinerGUI::drawBackupCard(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font btnFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);

    // what is behind is frosted by the caller before this is drawn

    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6);
    const float cardW = (float)cw - 2 * M + scaleF(12);
    const float left = cardX + scaleF(16);
    const float right = cardX + cardW - scaleF(16);
    const float width = right - left;

    // What came of the last press, when anything did, lies on a wash of its
    // own colour. It is measured first, because the card grows to hold it.
    const float noticePad = scaleF(7);
    float noticeH = 0;
    if (!backupNotice_.empty()) {
        Gdiplus::RectF room;
        g.MeasureString(backupNotice_.c_str(), -1, &subFont,
                        Gdiplus::RectF(0, 0, width - 2 * scaleF(10), scaleF(200)), &room);
        noticeH = room.Height + 2 * noticePad;
    }
    Gdiplus::RectF card(cardX, (float)scale(120), cardW,
                        scaleF(14 + 32 + 48 + 92 + 14 + 20) + (noticeH > 0 ? noticeH + scaleF(12) : 0.0f));
    glassSheet(g, card, scaleF(R_CARD), scaleF(18));

    float y = card.Y + scaleF(14);
    g.DrawString(tr(L"Your data"), -1, &markFont, Gdiplus::PointF(left, y), &textBrush);
    g.DrawString(tr(L"Click anywhere to close"), -1, &subFont,
                 Gdiplus::RectF(left, y + scaleF(8), width, scaleF(16)), &rightAlign,
                 &faintBrush);
    y += scaleF(32);

    Gdiplus::RectF blurb(left, y, width, scaleF(34));
    g.DrawString(tr(L"Notes, ships, shopping list, target ores, blueprint library and all "
                 L"Blackbox backups, saved to one file in a location of your choice."),
                 -1, &textFont, blurb, nullptr, &dimBrush);
    y += scaleF(48);

    // The two ways out of here. Each says underneath what it will do, so
    // nobody has to find out by doing it. Backing up is what the card is
    // for and changes nothing, so it is the amber one; restoring is the
    // step to think about first, and stays quiet.
    auto choice = [&](const wchar_t* label, const wchar_t* what, float x, float w, ButtonKind kind) {
        Gdiplus::RectF box(x, y, w, scaleF(34));
        drawButton(g, box, label, btnFont, kind, isHot(hoverMain_, box), scaleF(R_CONTROL));
        Gdiplus::RectF under(x, y + scaleF(42), w, scaleF(46));
        g.DrawString(what, -1, &subFont, under, nullptr, &dimBrush);
        return box;
    };
    const float half = (width - scaleF(14)) / 2.0f;
    backupDoHit_ = choice(tr(L"Back up"),
                          tr(L"Saves all data to a file of your choice. Nothing here is changed."),
                          left, half, ButtonKind::Primary);
    restoreDoHit_ = choice(tr(L"Restore"),
                           tr(L"Loads a backup. Current data is "
                           L"set aside first, never deleted."),
                           left + half + scaleF(14), half, ButtonKind::Secondary);
    y += scaleF(92);

    if (noticeH > 0) {
        const Gdiplus::Color tone = backupNoticeBad_ ? COL_RED : COL_GREEN;
        Gdiplus::RectF note(left, y, width, noticeH);
        fillRoundRect(g, note, scaleF(R_CONTROL), tint(tone, 26));
        Gdiplus::SolidBrush toneBrush(tone);
        g.DrawString(backupNotice_.c_str(), -1, &subFont,
                     Gdiplus::RectF(left + scaleF(10), y + noticePad, width - 2 * scaleF(10),
                                    noticeH - 2 * noticePad + scaleF(2)),
                     nullptr, &toneBrush);
        y += noticeH + scaleF(12);
    }

    // Where the data lives. A folder too long for the card gives up its
    // middle rather than its end, because the end is the part that names it.
    std::wstring where = toW(AppPaths::data().string());
    Gdiplus::RectF whereW;
    g.MeasureString(where.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &whereW);
    if (whereW.Width > width) {
        const std::wstring whole = where;
        for (size_t drop = 2; drop + 4 < whole.size(); drop++) {
            const size_t head = (whole.size() - drop) / 3;
            where = whole.substr(0, head) + L"\u2026" + whole.substr(head + drop);
            g.MeasureString(where.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &whereW);
            if (whereW.Width <= width) break;
        }
    }
    g.DrawString(where.c_str(), -1, &subFont, Gdiplus::PointF(left, y), &faintBrush);
}

void MinerGUI::openBackupForShot() {
    showBackup(true);
    // a line in it, so the picture shows where a result lands
    backupNotice_ = L"Backed up 7 files and 3 Blackbox backups to Bedrock data 2026-09-12.bedrock";
    backupNoticeBad_ = false;
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::backUpData() {
    backupNotice_.clear();
    backupNoticeBad_ = false;
    if (headless_) return;
    saveNote();   // whatever is being written this minute belongs in it

    auto entries = SCMiner::DataBackup::collect(AppPaths::data());
    if (entries.empty()) {
        backupNotice_ = tr(L"No data to back up yet");
        backupNoticeBad_ = true;
        return;
    }
    const size_t files = entries.size();
    // ...and Star Citizen's own files, as Blackbox last backed them up
    const auto blackbox = SCMiner::DataBackup::collectBlackbox(SCMiner::GameFiles::where().root);
    const int backups = SCMiner::DataBackup::blackboxBackups(blackbox);
    entries.insert(entries.end(), blackbox.begin(), blackbox.end());
    std::wstring suggested = tr(L"Bedrock data");
    {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        if (localtime_s(&local, &now) == 0) {
            wchar_t when[16] = {};
            wcsftime(when, 16, L" %Y-%m-%d", &local);
            suggested += when;
        }
    }
    // Not .txt: see DataBackup.h - an editor that saves it breaks it
    suggested += L".bedrock";
    const std::wstring path =
        askForDataFile(hwnd_, true, suggested,
                       dialogFilter({{tr(L"Bedrock backup (*.bedrock)"), L"*.bedrock"}, {tr(L"All files"), L"*.*"}}).c_str(),
                       tr(L"Back up Bedrock data"), L"bedrock");
    if (path.empty()) return;   // thought better of it

    const std::filesystem::path file(path);
    const std::string text = SCMiner::DataBackup::write(entries);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        backupNotice_ = tr(L"Cannot write to ") + file.filename().wstring();
        backupNoticeBad_ = true;
        return;
    }
    out.write(text.data(), (std::streamsize)text.size());
    out.close();
    backupNotice_ = tr(L"Backed up ") + std::to_wstring((int)files) + (files == 1 ? tr(L" file") : tr(L" files")) +
                    (backups > 0 ? tr(L" and ") + std::to_wstring(backups) +
                                       (backups == 1 ? tr(L" Blackbox backup") : tr(L" Blackbox backups"))
                                 : std::wstring()) +
                    tr(L" to ") + file.filename().wstring();
}

void MinerGUI::restoreData() {
    backupNotice_.clear();
    backupNoticeBad_ = true;   // most ways out of here are a refusal
    if (headless_) return;
    saveNote();

    // Backups are .bedrock; an older .txt backup reads just the same
    const std::wstring path =
        askForDataFile(hwnd_, false, L"",
                       dialogFilter({{tr(L"Bedrock backup (*.bedrock, *.txt)"), L"*.bedrock;*.txt"}, {tr(L"All files"), L"*.*"}})
                           .c_str(),
                       tr(L"Restore Bedrock data"), L"bedrock");
    if (path.empty()) {
        backupNoticeBad_ = false;
        return;
    }
    const std::filesystem::path file(path);
    std::ifstream in(file, std::ios::binary);
    if (!in.is_open()) {
        backupNotice_ = tr(L"Cannot read ") + file.filename().wstring();
        return;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    std::vector<SCMiner::DataBackup::Entry> entries;
    std::string error;
    if (!SCMiner::DataBackup::read(text, entries, error)) {
        backupNotice_ = shownW(error) + tr(L" - Nothing was changed");
        return;
    }
    std::string asideName;
    if (!SCMiner::DataBackup::restore(AppPaths::data(), entries, asideName, error)) {
        backupNotice_ = shownW(error) + tr(L" - Nothing was changed");
        return;
    }
    // The backup has just overwritten what this window holds, so it is read
    // again at once; otherwise the next save (a ship sat in, a blueprint handed
    // in) would write the old data back over it. The blueprint library is
    // reloaded by the Application; settings wait for the next start, the one
    // place they are all applied.
    loadCart();
    loadLookingFor();
    book_.load();
    noteFolder_ = -1;
    noteIndex_ = -1;
    // The ships as the backup has them - and a backup with none leaves none,
    // the way a new install starts
    fits_.clear();
    fit_ = -1;
    ship_ = nullptr;
    fittedGadget_ = nullptr;
    nameEditing_ = false;
    removeArmed_ = false;
    heads_.assign(1, MiningLoadout());
    headShown_ = 0;
    loadout_ = heads_[0];
    setFiringAll();
    loadLoadout();
    // ...then, as at a start, the fit of the ship sat in now
    {
        const std::string seated = fromW(shipLabel_);
        const std::string hull = hull_;
        shipLabel_.clear();
        setShip(seated, shipInSeat_, hull);
    }
    if (dataRestoredCallback_) dataRestoredCallback_();
    if (notes_) InvalidateRect(notes_, nullptr, TRUE);
    if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);

    const int restored = (int)std::count_if(entries.begin(), entries.end(),
                                            [](const SCMiner::DataBackup::Entry& e) {
                                                return SCMiner::DataBackup::carried(e.path);
                                            });
    // Blackbox's backups go back into its folder, beside the ones there now
    std::wstring blackbox;
    if (SCMiner::DataBackup::blackboxBackups(entries) > 0) {
        std::string bbError;
        const auto bb = SCMiner::DataBackup::restoreBlackbox(SCMiner::GameFiles::where().root, entries, bbError);
        if (bb.added > 0) {
            blackbox = L"  \u00B7  " + std::to_wstring(bb.added) +
                       (bb.added == 1 ? tr(L" Blackbox backup added") : tr(L" Blackbox backups added"));
        } else if (bbError.empty()) {
            blackbox = tr(L"  \u00B7  Blackbox backups already there");
        }
        if (!bbError.empty()) blackbox += L"  \u00B7  " + shownW(bbError);
    }
    backupNoticeBad_ = false;
    backupNotice_ = tr(L"Restored ") + std::to_wstring(restored) +
                    (restored == 1 ? tr(L" file") : tr(L" files")) +
                    tr(L"  \u00B7  Previous data moved to ") + toW(std::string(SCMiner::DataBackup::ASIDE)) +
                    L"\\" + toW(asideName) + blackbox +
                    tr(L"  \u00B7  Settings apply after restart");
}

}  // namespace SCMiner
