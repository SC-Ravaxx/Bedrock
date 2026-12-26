// The notes and the player's own things out to a file and back in: the
// file dialog, exporting and importing notes, and the backup card.
#include "Cockpit.h"
#include "GuiInternal.h"
#include "Lang.h"
#include "WholeFile.h"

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
    clearNoteNotice();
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
    if (!WholeFile::write(file, text)) {
        noteNotice_ = tr(L"Cannot write to ") + file.filename().wstring();
        noteNoticeBad_ = true;
        return;
    }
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
    clearNoteNotice();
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
    clearNoteNotice();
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
        noteNoticeHead_ = noteBare(tr(L" - Nothing was imported"));
        noteNotice_ = shownW(error);
        return false;
    }
    // Every [[link]] has to name something this build knows. One that does
    // not is no longer a link, it is a pair of brackets in the middle of a
    // sentence - so the file is refused whole rather than half-read, and
    // what lands is either right or nothing at all.
    for (const auto& n : notes) {
        const std::wstring problem = brokenLink(toW(n.body));
        if (problem.empty()) continue;
        noteNoticeHead_ = noteBare(tr(L" - Nothing was imported"));
        noteNoticeName_ = toW(n.name);
        noteNotice_ = problem;
        return false;
    }
    const int landed = book_.importNotes(notes);
    book_.load();          // the tree sorts itself; read it back as it now is
    noteFolder_ = -1;
    noteIndex_ = -1;
    openNote(-1, -1);
    if (landed == 0) {
        noteNoticeHead_ = noteBare(tr(L"Nothing could be written - "));
        noteNotice_ = shownW(book_.lastError());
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

namespace {

namespace K = cockpit;

// The backup card as its approved sheet has it (dichte\backup_places_cockpit), px at 100 %: baselines and the middle
// of its two buttons below the panel's head, and what each part takes
constexpr float WHAT_FIRST = 23.0f;     // the first row of what the file holds
constexpr float WHAT_ROW = 24.0f;
constexpr float WHAT_COLUMN = 140.0f;   // three columns; two where a translated entry is wider
constexpr float TAKE_H = 34.0f;         // Back up and Restore keep their height
constexpr float TAKE_GAP = 14.0f;
constexpr float SMALL_LINE = 15.0f;

// Words cut out of a longer line of old keep their keys: what parted them from it goes
std::wstring bare(std::wstring words) {
    const wchar_t* PARTS = L" \u00B7:";
    words.erase(words.find_last_not_of(PARTS) + 1);
    words.erase(0, words.find_first_not_of(PARTS));
    return words;
}

std::wstring counted(int n, const wchar_t* one, const wchar_t* many) {
    return std::to_wstring(n) + (n == 1 ? one : many);
}

}  // namespace

MinerGUI::BackupOutcome MinerGUI::backedUpOutcome(int files, int backups, const std::wstring& file) {
    BackupOutcome out;
    out.state = bare(tr(L"Backed up "));
    out.files = counted(files, tr(L" file"), tr(L" files"));
    if (backups > 0) out.blackbox = counted(backups, tr(L" Blackbox backup"), tr(L" Blackbox backups"));
    out.file = file;
    return out;
}

MinerGUI::BackupOutcome MinerGUI::restoredOutcome(int files, const std::wstring& aside, int added, bool alreadyThere,
                                                  const std::wstring& error) {
    BackupOutcome out;
    out.state = bare(tr(L"Restored "));
    out.files = counted(files, tr(L" file"), tr(L" files"));
    out.lines.push_back(bare(tr(L"  \u00B7  Previous data moved to ")) + L" " + aside);
    if (added > 0) {
        out.lines.push_back(counted(added, tr(L" Blackbox backup added"), tr(L" Blackbox backups added")));
    } else if (alreadyThere) {
        out.lines.push_back(bare(tr(L"  \u00B7  Blackbox backups already there")));
    }
    if (!error.empty()) out.lines.push_back(error);
    out.lines.push_back(bare(tr(L"  \u00B7  Settings apply after restart")));
    return out;
}

void MinerGUI::drawBackupCard(Gdiplus::Graphics& g, int cw, int ch) {
    // what is behind is frosted by the caller before this is drawn
    const float px = scaleF(1.0f);
    const float x = (float)scale(MARGIN) - scaleF(6);
    const float w = (float)cw - 2 * (float)scale(MARGIN) + scaleF(12);
    const float y = (float)scale(120);
    const float left = x + scaleF(K::PANEL_PAD);
    const float right = x + w - scaleF(K::PANEL_PAD);
    const float width = right - left;
    const float half = (width - scaleF(TAKE_GAP)) / 2.0f;
    const Gdiplus::Font smallFont = K::font(K::Style::Small, px);
    auto rows = [&](const std::wstring& words, float room) {
        return fittedRows(fitLines(g, words, smallFont, room));
    };

    // What the file holds
    const struct {
        K::Icon icon;
        const wchar_t* word;
    } holds[] = {{K::Icon::Pencil, tr(L"Notes")},           {K::Icon::Ship, tr(L"Ships")},
                 {K::Icon::Cart, tr(L"Shopping list")},     {K::Icon::Target, tr(L"Target ores")},
                 {K::Icon::Document, tr(L"Blueprint library")}, {K::Icon::Layers, tr(L"Blackbox backups")}};
    int columns = 3;
    for (const auto& held : holds) {
        if (K::iconValueWidth(g, px, held.word, K::Style::Body) > scaleF(WHAT_COLUMN - 8)) columns = 2;
    }
    const float column = columns == 3 ? scaleF(WHAT_COLUMN) : width / 2.0f;
    const int holdRows = (int)std::size(holds) / columns;
    const std::vector<std::wstring> whereTo = rows(tr(L"Saved to one file in a location of your choice."), width);
    const std::vector<std::wstring> saves =
        rows(tr(L"Saves all data to a file of your choice. Nothing here is changed."), half);
    const std::vector<std::wstring> loads =
        rows(tr(L"Loads a backup. Current data is set aside first, never deleted."), half);
    std::vector<std::wstring> said;   // what a restore says more, or why nothing came of the press
    for (const std::wstring& line : backupOutcome_.lines) {
        for (const std::wstring& row : rows(line, width)) said.push_back(row);
    }
    if (!backupNotice_.empty()) said = rows(backupNotice_, width - scaleF(12));
    const bool done = !backupOutcome_.state.empty();
    const bool refused = !backupNotice_.empty();

    // Laid out from the head down, in the window's pixels from the panel's content
    const float whereBase = scaleF(WHAT_FIRST + (float)(holdRows - 1) * WHAT_ROW + 25);
    const float firstRule = whereBase + scaleF(13 + (float)(whereTo.size() - 1) * SMALL_LINE);
    const float takeMid = firstRule + scaleF(30);
    const float takeLines = (float)(std::max)(saves.size(), loads.size());
    const float secondRule = takeMid + scaleF(32 + takeLines * SMALL_LINE);
    float end = secondRule - scaleF(10);   // ...of what stands above the folder
    const float resultBase = secondRule + scaleF(23);
    const float fileBase = resultBase + scaleF(25);
    const float saidBase = done ? fileBase + (backupOutcome_.file.empty() ? 0.0f : scaleF(19)) : resultBase;
    if (done) end = backupOutcome_.file.empty() ? resultBase : fileBase;
    if (!said.empty()) end = saidBase + scaleF((float)(said.size() - 1) * SMALL_LINE);
    const float pathBase = end + scaleF(22);

    const float head = scaleF(K::HEAD_H + 1);
    K::panel(g, px, x, y, w, head + pathBase + scaleF(12));
    K::panelHead(g, px, x, y, w, K::Icon::Folder, tr(L"Your data"),
                 {.right = tr(L"Click anywhere to close"), .rightStyle = K::Style::Small,
                  .rightColour = COL_TEXT_FAINT});
    const float top = y + head;

    for (int i = 0; i < (int)std::size(holds); i++) {
        K::iconValue(g, px, left + (float)(i % columns) * column,
                     top + scaleF(WHAT_FIRST + (float)(i / columns) * WHAT_ROW), holds[i].icon, holds[i].word, COL_TEXT,
                     K::Style::Body, &COL_TEXT_DIM);
    }
    auto block = [&](const std::vector<std::wstring>& lines, float bx, float base, const Gdiplus::Color& colour) {
        for (const std::wstring& line : lines) {
            K::text(g, px, bx, base, line, K::Style::Small, colour);
            base += scaleF(SMALL_LINE);
        }
    };
    block(whereTo, left, top + whereBase, COL_TEXT_DIM);
    K::rowRule(g, px, x, top + firstRule, w);

    // The two ways out of here. Each says underneath what it will do, so
    // nobody has to find out by doing it. Backing up is what the card is
    // for and changes nothing, so it is the amber one; restoring is the
    // step to think about first, and stays quiet.
    backupDoHit_ = K::primaryButton(g, px, left + half, top + takeMid, tr(L"Back up"),
                                    {.w = half, .h = TAKE_H, .hover = hoverMain_});
    restoreDoHit_ = K::button(g, px, right, top + takeMid, tr(L"Restore"),
                              {.w = half, .h = TAKE_H, .hover = hoverMain_});
    block(saves, left, top + takeMid + scaleF(35), COL_TEXT_DIM);
    block(loads, left + half + scaleF(TAKE_GAP), top + takeMid + scaleF(35), COL_TEXT_DIM);

    // What came of the last press, when anything did
    if (done || refused) K::rowRule(g, px, x, top + secondRule, w);
    if (done) {
        float at = K::stateLight(g, px, left, top + resultBase, backupOutcome_.state, COL_GREEN, K::Align::Left) +
                   scaleF(16);
        at = K::iconValue(g, px, at, top + resultBase, K::Icon::Document, backupOutcome_.files, COL_TEXT,
                          K::Style::Body, &COL_TEXT_DIM);
        if (!backupOutcome_.blackbox.empty()) {
            K::iconValue(g, px, at + scaleF(16), top + resultBase, K::Icon::Layers, backupOutcome_.blackbox, COL_TEXT,
                         K::Style::Body, &COL_TEXT_DIM);
        }
        if (!backupOutcome_.file.empty()) {
            K::text(g, px, left, top + fileBase, K::cut(g, px, backupOutcome_.file, K::Style::Strong, width),
                    K::Style::Strong);
        }
        block(said, left, top + saidBase, COL_TEXT_DIM);
    } else if (refused) {
        const Gdiplus::Color tone = backupNoticeBad_ ? COL_RED : COL_GREEN;
        Gdiplus::SolidBrush dot(tone);
        g.FillEllipse(&dot, left, top + resultBase - scaleF(7), scaleF(6), scaleF(6));
        block(said, left + scaleF(12), top + resultBase, tone);
    }

    // Where the data lives. A folder too long for the card gives up its
    // middle rather than its end, because the end is the part that names it.
    std::wstring where = toW(AppPaths::data().string());
    if (K::textWidth(g, px, where, K::Style::Small) > width) {
        const std::wstring whole = where;
        for (size_t drop = 2; drop + 4 < whole.size(); drop++) {
            const size_t kept = (whole.size() - drop) / 3;
            where = whole.substr(0, kept) + L"\u2026" + whole.substr(kept + drop);
            if (K::textWidth(g, px, where, K::Style::Small) <= width) break;
        }
    }
    K::text(g, px, left, top + pathBase, where, K::Style::Small, COL_TEXT_FAINT);
}

void MinerGUI::openBackupForShot() {
    showBackup(true);
    // a result, so the picture shows where one lands
    backupOutcome_ = backedUpOutcome(7, 3, L"Bedrock data 2026-09-12.bedrock");
    InvalidateRect(hwnd_, nullptr, TRUE);
}

// ...and after a restore, or a press that was refused
void MinerGUI::backupResultForShot(bool refused) {
    backupOutcome_ = refused ? BackupOutcome() : restoredOutcome(7, L"before-restore\\2026-09-12 1830", 2, false, L"");
    backupNotice_ = refused ? std::wstring(L"Cannot read Bedrock data 2026-09-12.bedrock") : std::wstring();
    backupNoticeBad_ = refused;
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::backUpData() {
    backupOutcome_ = {};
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
    // Not .txt: see DataBackup.h - an editor that saves it breaks it
    const std::wstring suggested = datedFileName(tr(L"Bedrock data"), L".bedrock");
    const std::wstring path =
        askForDataFile(hwnd_, true, suggested,
                       dialogFilter({{tr(L"Bedrock backup (*.bedrock)"), L"*.bedrock"}, {tr(L"All files"), L"*.*"}}).c_str(),
                       tr(L"Back up Bedrock data"), L"bedrock");
    if (path.empty()) return;   // thought better of it

    const std::filesystem::path file(path);
    const std::string text = SCMiner::DataBackup::write(entries);
    if (!SCMiner::WholeFile::write(file, text)) {
        backupNotice_ = tr(L"Cannot write to ") + file.filename().wstring();
        backupNoticeBad_ = true;
        return;
    }
    backupOutcome_ = backedUpOutcome((int)files, backups, file.filename().wstring());
}

void MinerGUI::restoreData() {
    backupOutcome_ = {};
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
    int added = 0;
    bool alreadyThere = false;
    std::wstring refusal;
    if (SCMiner::DataBackup::blackboxBackups(entries) > 0) {
        std::string bbError;
        const auto bb = SCMiner::DataBackup::restoreBlackbox(SCMiner::GameFiles::where().root, entries, bbError);
        added = bb.added;
        alreadyThere = bb.added == 0 && bbError.empty();
        if (!bbError.empty()) refusal = shownW(bbError);
    }
    backupNoticeBad_ = false;
    backupOutcome_ = restoredOutcome(
        restored, toW(std::string(SCMiner::DataBackup::ASIDE)) + L"\\" + toW(asideName), added, alreadyThere, refusal);
}

}  // namespace SCMiner
