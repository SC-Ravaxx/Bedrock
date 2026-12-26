// The self-test of backups: the player's data out and back in, Blackbox's backups of
// the game's files, and the game's settings files.
#include "SelfTestSupport.h"
#include "GameTelemetry.h"

#include <ctime>

namespace selftest_detail {

// The backup card's result: how many of each in words, no separator left over from the sentence they stood in
static void checkBackupOutcome(bool& allPassed) {
    using SCMiner::MinerGUI;
    const auto none = MinerGUI::backedUpOutcome(7, 0, L"a.bedrock");
    const auto one = MinerGUI::backedUpOutcome(1, 1, L"a.bedrock");
    const auto three = MinerGUI::backedUpOutcome(7, 3, L"a.bedrock");
    allPassed &= check(none.state == L"Backed up" && none.files == L"7 files" && none.blackbox.empty() &&
                           one.files == L"1 file" && one.blackbox == L"1 Blackbox backup" &&
                           three.blackbox == L"3 Blackbox backups" && three.file == L"a.bedrock" && three.lines.empty(),
                       "the backup card counts the files and Blackbox backups a backup took");
    const auto back = MinerGUI::restoredOutcome(2, L"aside\\x", 0, true, L"");
    allPassed &= check(back.state == L"Restored" && back.files == L"2 files" && back.file.empty() &&
                           back.lines == std::vector<std::wstring>{L"Previous data moved to aside\\x",
                                                                   L"Blackbox backups already there",
                                                                   L"Settings apply after restart"},
                       "a restore says each thing on a line of its own, with no separator before it");
}

void checkBackup(bool& allPassed) {
    checkBackupOutcome(allPassed);
    // --- A backup of everything the player has made: the format, and the
    //     paths it is allowed to write ---
    {
        using SCMiner::DataBackup::Entry;
        namespace DB = SCMiner::DataBackup;
        // The two cases the format exists for: a file that talks about the
        // format, and one that does not end on a line break. Both have to
        // come back byte for byte, which is why the count is in bytes.
        const std::string tricky = "FILE\tfake.txt\t9\nno end";
        std::vector<Entry> out;
        out.push_back({"notes/Routes/Monox run.txt", tricky});
        out.push_back({"craft_list.txt", ""});
        const std::string text = DB::write(out);

        std::vector<Entry> back;
        std::string error;
        allPassed &= check(DB::read(text, back, error) && back.size() == 2,
                           "a backup reads back as many files as went in (" + error + ")");
        allPassed &= check(back.size() == 2 && back[0].bytes == tricky &&
                               back[0].path == out[0].path,
                           "a file whose text itself says FILE comes back byte for byte");
        allPassed &= check(back.size() == 2 && back[1].bytes.empty(),
                           "an empty file survives");

        allPassed &= check(!DB::read("something else entirely", back, error) &&
                               error.find("BEDROCK BACKUP") != std::string::npos,
                           "any other file is refused, and says why");
        const std::string cut = std::string(DB::MAGIC) + "\nFILE\tcut.txt\t40\nshort\n";
        allPassed &= check(!DB::read(cut, back, error) &&
                               error.find("cut.txt") != std::string::npos,
                           "a backup that stops in the middle of a file is refused by name");

        // What a backup may write to. It is a file somebody can be handed,
        // so it is treated as something that might be trying it on.
        allPassed &= check(DB::safePath("craft_list.txt") &&
                               DB::safePath("notes/Routes/Monox run.txt"),
                           "an ordinary path is allowed");
        const char* bad[] = {"../x", "notes/../../x", "/x", "C:/x", "C:", "",
                             "notes//x", "notes/", "notes/x.", "notes/x ", "a\\b"};
        std::string allowed;
        for (const char* one : bad) {
            if (DB::safePath(one)) allowed += std::string(" \"") + one + "\"";
        }
        allPassed &= check(allowed.empty(),
                           "a path that climbs out, names a drive or ends badly is refused (allowed:" +
                               (allowed.empty() ? std::string(" none") : allowed) + ")");

        // What a backup carries at all: the player's things, not a copy of
        // the game's texts or a picture a developer tool left lying about
        allPassed &= check(DB::carried("craft_list.txt") && DB::carried("notes/media/a.png") &&
                               !DB::carried("game_text_PTU.ini") && !DB::carried("scanpanel_live.PNG") &&
                               !DB::carried("debug/scan_log.csv") &&
                               !DB::carried("previous/2026-09-30 2015/craft_list.txt"),
                           "a backup carries the lists and a note's pictures, not a copy of the "
                           "game's texts, a loose picture or debug\\");
        allPassed &= check(!DB::carried("install_id.txt") && !DB::carried("uex_key.dat") &&
                               !DB::carried(SCMiner::GameTelemetry::TYPED_FILE),
                           "...nor the install's own number, the UEX key or Game Telemetry's passphrase typed into "
                           "the Settings: a backup restored elsewhere is another install");
    }

    // --- ...and the round trip over a real folder, which is where the
    //     paths, the skipping and the putting-aside actually happen ---
    {
        namespace DB = SCMiner::DataBackup;
        namespace fs = std::filesystem;
        std::error_code ec;
        const TempFolder temp("backup");
        const fs::path& root = temp.path();
        fs::create_directories(root / "notes" / "Routes", ec);
        fs::create_directories(root / "debug", ec);
        writeFile(root / "craft_list.txt", "two recipes\n");
        writeFile(root / "notes" / "Routes" / "Monox run.txt", "Iron at Monox");
        writeFile(root / "debug" / "scan_log.csv", "not worth carrying");
        fs::create_directories(root / "notes" / "media", ec);
        writeFile(root / "notes" / "media" / "20260914_114200.jpg", "\xFF\xD8 a note's picture");
        writeFile(root / "game_text_LIVE.ini", "the game's own texts");
        writeFile(root / "game_text_LIVE.txt", "10491521 1234");
        writeFile(root / "scanpanel_live.png", "a developer tool's picture");

        auto entries = DB::collect(root);
        bool carriedDebug = false, carriedNested = false, carriedPicture = false,
             carriedCopy = false, carriedLoose = false;
        for (const auto& e : entries) {
            if (e.path.find("debug/") == 0) carriedDebug = true;
            if (e.path == "notes/Routes/Monox run.txt") carriedNested = true;
            if (e.path == "notes/media/20260914_114200.jpg") carriedPicture = true;
            if (e.path.find("game_text_") == 0) carriedCopy = true;
            if (e.path == "scanpanel_live.png") carriedLoose = true;
        }
        allPassed &= check(entries.size() == 3 && carriedNested && carriedPicture && !carriedDebug,
                           "a backup carries the notes, their pictures and the lists, and leaves "
                           "debug\\ behind (" + std::to_string(entries.size()) + " files)");
        allPassed &= check(!carriedCopy && !carriedLoose,
                           "...and neither the copy of the game's texts nor the loose picture");

        // The player changes their mind about everything, then puts it back
        const std::string backup = DB::write(entries);
        writeFile(root / "craft_list.txt", "nothing at all\n");
        fs::remove(root / "notes" / "Routes" / "Monox run.txt", ec);

        std::vector<DB::Entry> back;
        std::string error, aside;
        allPassed &= check(DB::read(backup, back, error), "the backup reads back (" + error + ")");
        // ...as an older backup would, with the copy and the picture in it
        back.push_back({"game_text_LIVE.ini", "a copy from another day"});
        back.push_back({"scanpanel_live.png", "an old picture"});
        allPassed &= check(DB::restore(root, back, aside, error) && !aside.empty(),
                           "a restore goes through (" + error + ")");
        allPassed &= check(readFile(root / "craft_list.txt") == "two recipes\n",
                           "a file that was written over comes back as it was");
        allPassed &= check(readFile(root / "notes" / "Routes" / "Monox run.txt") == "Iron at Monox",
                           "a file that was deleted comes back, folder and all");
        allPassed &= check(fs::exists(root / DB::ASIDE / aside / "craft_list.txt", ec),
                           "what was there before the restore is put aside, not erased");
        allPassed &= check(fs::exists(root / "debug" / "scan_log.csv", ec),
                           "debug\\ is left where it is by a restore too");
        allPassed &= check(readFile(root / "game_text_LIVE.ini") == "the game's own texts" &&
                               readFile(root / "scanpanel_live.png") == "a developer tool's picture" &&
                               !fs::exists(root / DB::ASIDE / aside / "game_text_LIVE.ini", ec),
                           "what no backup carries is neither written back nor put aside");
        {
            std::vector<DB::Entry> copyOnly = {{"game_text_LIVE.ini", "only this"}};
            std::string none;
            allPassed &= check(!DB::restore(root, copyOnly, none, error) &&
                                   readFile(root / "craft_list.txt") == "two recipes\n",
                               "a backup with nothing to put back is refused before anything moves");
        }
        // ...and the folder it puts aside into is not itself carried next time
        auto again = DB::collect(root);
        bool carriedAside = false;
        for (const auto& e : again) {
            if (e.path.find(std::string(DB::ASIDE) + "/") == 0) carriedAside = true;
        }
        allPassed &= check(!carriedAside, "the put-aside folder is not swept into the next backup");
    }

    // --- ...and every Blackbox backup of the game's own files, carried
    //     along and put back beside the ones there, never over one ---
    {
        namespace DB = SCMiner::DataBackup;
        namespace fs = std::filesystem;
        std::error_code ec;
        const TempFolder temp("backup_blackbox");
        const fs::path& base = temp.path();
        const fs::path root = base / "backups";
        const fs::path keys = fs::path("user") / "client" / "0" / "Profiles" / "default" / "actionmaps.xml";
        const fs::path face = fs::path("user") / "client" / "0" / "CustomCharacters" / "a.chf";
        // LIVE: the newest from SC Blackbox (no characters counted), an
        // older one that counts them, and an older one still
        writeFile(root / "LIVE" / "2026-11-05_22-48-27" / "backup-info.txt", "reason=while-playing\r\nbinds=211\r\n");
        writeFile(root / "LIVE" / "2026-11-05_22-48-27" / keys, "<newest/>");
        writeFile(root / "LIVE" / "2026-10-30_11-13-19" / "backup-info.txt", "reason=start\r\ncharacters=1\r\n");
        writeFile(root / "LIVE" / "2026-10-30_11-13-19" / keys, "<older/>");
        writeFile(root / "LIVE" / "2026-10-30_11-13-19" / face, std::string("\x00\x01 a face", 8));
        writeFile(root / "LIVE" / "2026-10-01_10-00-00" / "backup-info.txt", "reason=start\r\ncharacters=0\r\n");
        writeFile(root / "LIVE" / "2026-10-01_10-00-00" / keys, "<oldest/>");
        // PTU: the newest counts them itself (none)
        writeFile(root / "PTU" / "2026-11-06_16-58-37" / "backup-info.txt", "reason=change\r\ncharacters=0\r\n");
        writeFile(root / "PTU" / "2026-11-06_16-58-37" / keys, "<ptu/>");
        writeFile(root / "log.txt", "a line\r\n");

        const auto entries = DB::collectBlackbox(root);
        bool anyCarried = false;
        for (const auto& e : entries) {
            if (DB::carried(e.path)) anyCarried = true;
        }
        const std::string pre = std::string(DB::BLACKBOX) + "/";
        auto has = [&](const std::string& path) {
            return std::any_of(entries.begin(), entries.end(), [&](const DB::Entry& e) { return e.path == pre + path; });
        };
        allPassed &= check(DB::blackboxBackups(entries) == 4 && entries.size() == 9 &&
                               has("LIVE/2026-11-05_22-48-27/user/client/0/Profiles/default/actionmaps.xml") &&
                               has("LIVE/2026-10-30_11-13-19/user/client/0/CustomCharacters/a.chf") &&
                               has("LIVE/2026-10-01_10-00-00/user/client/0/Profiles/default/actionmaps.xml") &&
                               has("PTU/2026-11-06_16-58-37/backup-info.txt") && !has("log.txt"),
                           "a backup takes every Blackbox backup of every channel, the oldest too (" +
                               std::to_string(DB::blackboxBackups(entries)) + " backups, " +
                               std::to_string(entries.size()) + " files)");
        allPassed &= check(!anyCarried, "...none of them goes into the data folder");

        // Back on another PC: a folder with one of them there already, changed
        const fs::path other = base / "other";
        writeFile(other / "LIVE" / "2026-11-05_22-48-27" / "backup-info.txt", "reason=manual\r\n");
        std::vector<DB::Entry> back;
        std::string error;
        DB::read(DB::write(entries), back, error);
        const auto first = DB::restoreBlackbox(other, back, error);
        allPassed &= check(first.added == 3 && first.there == 1 && error.empty() &&
                               readFile(other / "LIVE" / "2026-10-30_11-13-19" / face) ==
                                   std::string("\x00\x01 a face", 8) &&
                               readFile(other / "PTU" / "2026-11-06_16-58-37" / keys) == "<ptu/>" &&
                               readFile(other / "LIVE" / "2026-11-05_22-48-27" / "backup-info.txt") ==
                                   "reason=manual\r\n" &&
                               !fs::exists(other / "LIVE" / "2026-11-05_22-48-27" / keys, ec),
                           "...put back, each comes back byte for byte beside the backups there, and one there "
                           "already stays as it is (added " + std::to_string(first.added) + ", there " +
                               std::to_string(first.there) + ")");
        const auto again = DB::restoreBlackbox(other, back, error);
        allPassed &= check(again.added == 0 && again.there == 4, "...and a second time adds nothing");

        // A data backup with them in it leaves them out of the data folder
        const fs::path data = base / "data";
        writeFile(data / "craft_list.txt", "two recipes\n");
        std::vector<DB::Entry> both = DB::collect(data);
        both.insert(both.end(), back.begin(), back.end());
        std::string aside;
        allPassed &= check(DB::restore(data, both, aside, error) &&
                               readFile(data / "craft_list.txt") == "two recipes\n" &&
                               !fs::exists(data / DB::BLACKBOX, ec),
                           "...and the restore of the data writes none of them into the data folder");
    }
}

void checkGameSettingsFiles(bool& allPassed) {
    // ---- The game's settings files and SC Blackbox's backups of them ----
    {
        namespace G = SCMiner::GameFiles;
        namespace P = SCMiner::Plugins;
        const TempFolder temp("gamefiles");
        const std::filesystem::path& root = temp.path();
        std::error_code ec;
        using K = G::Kind;
        const bool named =
            G::kindOf("client\\0\\Profiles\\default\\actionmaps.xml") == K::Keybinds &&
            G::kindOf("client\\1\\profiles\\DEFAULT\\attributes.xml") == K::Settings &&
            G::kindOf("client\\0\\controls\\mappings\\layout_Pilot_exported.xml") == K::Layout &&
            G::kindOf("client\\0\\CustomCharacters\\Pilot.chf") == K::Character &&
            G::kindOf("client\\0\\Profiles\\default\\profile.xml") == K::None &&
            G::kindOf("client\\..\\Profiles\\default\\actionmaps.xml") == K::None &&
            G::kindOf("client\\0\\controls\\mappings\\..\\..\\x.xml") == K::None &&
            G::kindOf("client/0/Profiles/default/actionmaps.xml") == K::None &&
            G::kindOf("C:\\x\\client\\0\\Profiles\\default\\actionmaps.xml") == K::None &&
            G::kindOf("client\\0\\CustomCharacters\\Pilot.xml") == K::None &&
            G::kindOf("client\\0\\controls\\mappings\\a\\b.xml") == K::None && G::kindOf("") == K::None &&
            G::sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" &&
            G::sha256("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
        allPassed &= check(named, "the game's settings files by name: keybinds, settings, layouts and characters under "
                                  "a client folder, nothing else and no way out of it; SHA-256");

        // a game folder: LIVE and PTU are channels, Other is not
        const std::filesystem::path live = root / "game" / "LIVE", user = live / "user";
        const std::string am = "client\\0\\Profiles\\default\\actionmaps.xml",
                          at = "client\\0\\Profiles\\default\\attributes.xml",
                          lay = "client\\0\\controls\\mappings\\layout_Pilot_exported.xml",
                          chf = "client\\0\\CustomCharacters\\Pilot.chf";
        writeFile(user / "client" / "0" / "Profiles" / "default" / "actionmaps.xml",
                  "<ActionMaps><ActionProfiles profileName=\"default\"/></ActionMaps>");
        writeFile(user / "client" / "0" / "Profiles" / "default" / "attributes.xml", "<Attributes Version=\"1\"/>");
        writeFile(user / "client" / "0" / "Profiles" / "default" / "profile.xml", "<Profile/>");
        writeFile(user / "client" / "0" / "controls" / "mappings" / "layout_Pilot_exported.xml", "<ActionMaps/>");
        writeFile(user / "client" / "0" / "CustomCharacters" / "Pilot.chf", std::string("\x01\x02" "chf"));
        writeFile(root / "game" / "PTU" / "Data.p4k", "");
        std::filesystem::create_directories(root / "game" / "Other" / "user", ec);
        const std::vector<G::Channel> chans = G::channels(live);
        const G::Set set = G::read(user);
        const G::Hashes h = G::hashesOf(set);
        const std::vector<std::string> names = G::names(user);
        allPassed &= check(chans.size() == 2 && chans[0].name == "LIVE" && chans[1].name == "PTU" && set.size() == 4 &&
                               names.size() == 4 && names[0] == lay && names[1] == chf && names[3] == at &&
                               set.count(lay) && set.at(chf).data == std::string("\x01\x02" "chf") &&
                               h.all == "c349083686a3cc6da159cbd278de268b7031406b6ffa98a9ac88636e368ab385" &&
                               h.keybinds == "682341efe0028d141e3afbc843eaf8b8c9c49249748ae513251acba7da15b2b5" &&
                               h.characters == "d7ff7b4b1bb5b2734a8d8a21b6d1b95e45f4fbda9bf65457fa91f08814ca4922" &&
                               !G::stamp(user).empty(),
                           "a game folder's channels, LIVE first; its files read and hashed as SC Blackbox does - "
                           "all but the characters, the keybinds alone (" + h.all.substr(0, 8) + ")");

        // backups: written, listed, read, kept, removed
        const std::filesystem::path backups = root / "backups";
        G::Backup info;
        info.reason = "change";
        info.summary = "2 keybinds";
        info.detail = "Fire \xE2\x86\x92 Shoot";
        info.binds = 12;
        std::string why1, why2, why3;
        const long long before = std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::system_clock::now().time_since_epoch()).count();
        const std::string id1 = G::writeBackup(backups, "LIVE", user, set, info, why1);
        std::filesystem::create_directories(backups / "LIVE" / ".incomplete-left", ec);
        const std::string id2 = G::writeBackup(backups, "LIVE", user, set, info, why2);
        const bool cleaned = !std::filesystem::exists(backups / "LIVE" / ".incomplete-left");
        std::vector<G::Backup> listed = G::backups(backups, "LIVE");
        const G::Set again = G::backupFiles(backups, "LIVE", id1, why3);
        bool sameFiles = again.size() == set.size();
        for (const auto& [rel, f] : set) {
            sameFiles &= again.count(rel) && again.at(rel).data == f.data && again.at(rel).time == f.time;
        }
        const std::string infoText = readFile(backups / "LIVE" / id1 / "backup-info.txt");
        const bool written = id1.size() == 19 && id1[10] == '_' && !id2.empty() && id2 != id1 && cleaned &&
                             listed.size() == 2 && listed[0].id == id2 && listed[1].id == id1 &&
                             listed[1].reason == "change" && listed[1].detail == info.detail && listed[1].binds == 12 &&
                             !listed[1].kept && listed[1].allHash == h.all && listed[1].keybindHash == h.keybinds &&
                             listed[1].characters == 1 && listed[1].counted && listed[1].created >= before - 1000 &&
                             listed[1].created <= before + 60000 && sameFiles &&
                             infoText.rfind("# SC Blackbox.", 0) == 0 && infoText.find("\r\nchannel=LIVE\r\n") != std::string::npos &&
                             infoText.find("\r\nsummary=2 keybinds\r\n") != std::string::npos &&
                             !std::filesystem::exists(backups / "LIVE" / id1 / "user" / "client" / "0" / "Profiles" /
                                                      "default" / "profile.xml");
        std::string why4, why5, why6, why7;
        const bool marked = G::markBackup(backups, "LIVE", id1, true, why4);
        listed = G::backups(backups, "LIVE");
        const bool kept = marked && listed.size() == 2 && listed[1].kept && listed[1].counted && listed[1].binds == 12;
        const bool removed = G::removeBackup(backups, "LIVE", id2, why5) && !std::filesystem::exists(backups / "LIVE" / id2) &&
                             !G::removeBackup(backups, "LIVE", "..", why6) && !G::removeBackup(backups, "LIVE", "nope", why7) &&
                             G::backups(backups, "LIVE").size() == 1;
        // ...and one SC Blackbox wrote
        writeFile(backups / "LIVE" / "2026-10-29_15-47-24" / "backup-info.txt",
                  "# SC Blackbox. The game files are in the \"user\" folder next to this file.\r\n"
                  "created=2026-10-29T15:47:24.5681841+01:00\r\nchannel=LIVE\r\nsource=X\r\nreason=while-playing\r\n"
                  "summary=1 game setting\r\nkept=0\r\nbinds=211\r\nallhash=a\r\nkeybindhash=b\r\n");
        writeFile(backups / "LIVE" / "2026-10-29_15-47-24" / "user" / "client" / "0" / "Profiles" / "default" /
                      "actionmaps.xml", "<ActionMaps/>");
        listed = G::backups(backups, "LIVE");
        std::string why8;
        const G::Set theirs = G::backupFiles(backups, "LIVE", "2026-10-29_15-47-24", why8);
        const bool foreign = listed.size() == 2 && listed[1].id == "2026-10-29_15-47-24" &&
                             listed[1].created == 1793285244568LL && !listed[1].counted && listed[1].characters == 0 &&
                             listed[1].binds == 211 && theirs.size() == 1 && theirs.count(am);
        allPassed &= check(written && kept && removed && foreign,
                           "backups in SC Blackbox's form: written whole under the time's name, a second beside it, "
                           "what a write left half done cleared, listed newest first, read back byte for byte with "
                           "their times, kept, removed - and one of SC Blackbox's read (" + why1 + why2 + why3 + why4 +
                               why5 + ")");

        // files put back: whole, read-only kept so, nothing else touched
        const std::filesystem::path amFile = user / "client" / "0" / "Profiles" / "default" / "actionmaps.xml";
        std::filesystem::permissions(amFile, std::filesystem::perms::owner_write, std::filesystem::perm_options::remove, ec);
#ifdef _WIN32
        SetFileAttributesW(amFile.wstring().c_str(), GetFileAttributesW(amFile.wstring().c_str()) | FILE_ATTRIBUTE_READONLY);
#endif
        std::string why9, why10;
        const int n = G::write(user, {{am, "<ActionMaps version=\"2\"/>"}, {"client\\0\\CustomCharacters\\Scout.chf", "c2"}},
                               why9);
        const std::filesystem::perms after = std::filesystem::status(amFile, ec).permissions();
        const bool stillReadOnly = (after & std::filesystem::perms::owner_write) == std::filesystem::perms::none;
        std::filesystem::permissions(amFile, std::filesystem::perms::owner_write, std::filesystem::perm_options::add, ec);
#ifdef _WIN32
        SetFileAttributesW(amFile.wstring().c_str(), GetFileAttributesW(amFile.wstring().c_str()) & ~FILE_ATTRIBUTE_READONLY);
#endif
        const bool refused = G::write(user, {{"client\\0\\..\\..\\evil.xml", "x"}}, why10) < 0 &&
                             !std::filesystem::exists(user / "evil.xml");
        allPassed &= check(n == 2 && readFile(amFile) == "<ActionMaps version=\"2\"/>" && stillReadOnly &&
                               readFile(user / "client" / "0" / "CustomCharacters" / "Pilot.chf") ==
                                   std::string("\x01\x02" "chf") &&
                               readFile(user / "client" / "0" / "CustomCharacters" / "Scout.chf") == "c2" && refused,
                           "files put back into the game's folder: each whole, a read-only one left read-only, the "
                           "others as they were; a name out of the folder refused (" + why10 + ")");

        // the versions a channel ran: each build's first start off the names
        // of its logs (the game's, not the shader cache's) and Game.log's first
        // line, its name off the launcher's logs - hotfixes, and builds of a
        // version that come back after the next one's, are their version, a
        // build no log names keeps its number
        const auto localMs = [](int y, int mo, int d, int h, int mi, int s) {
            return localSeconds(y, mo, d, h, mi, s) * 1000;
        };
        const std::filesystem::path ran = root / "versions" / "LIVE", launcher = root / "versions" / "launcher";
        for (const char* name : {"Game Build(12000001) 01 Sep 26 (10 00 00).log", "Game Build(12881860) 09 Oct 26 (19 09 56).log",
                                 "Game Build(12881860) 08 Oct 26 (08 00 00).log", "Game Build(12913470) 13 Oct 26 (19 03 55).log",
                                 "PSOCacheGen Build(13165946) 12 Nov 26 (18 34 21).log",
                                 "Game Build(13165946) 12 Nov 26 (18 35 27).log", "Game Build(13170000) 14 Nov 26 (09 30 00).log",
                                 "Game Build(13220821) 19 Nov 26 (12 31 30).log",
                                 "Game Build(1322) 19 Xyz 26 (12 31 30).log", "notes.txt"}) {
            writeFile(ran / "logbackups" / name, "");
        }
        writeFile(ran / "Game.log", "<2026-11-29T14:33:14.934Z> BackupNameAttachment=\" Build(13300000) 29 Nov 26 (15 33 09)\""
                                    "  -- used by backup system\r\n<2026-11-29T14:33:14.934Z> Log started\r\n");
        writeFile(launcher / "log.old.log",
                  "{ \"t\":\"2026-10-08 07:50:00.000\", \"[main][info] \": \"[Pipeline] Installing Star Citizen LIVE "
                  "4.10.2-live.12881860 at C:\\\\Games (type: update)\"  },\r\n");
        writeFile(launcher / "log.log",
                  "{ \"t\":\"2026-10-13 18:00:00.000\", \"[main][info] \": \"[Pipeline] Installing Star Citizen HOTFIX "
                  "4.10.2-live.12913470 at C:\\\\Games\"  },\r\n"
                  "{ \"t\":\"2026-11-12 18:30:08.645\", \"[main][info] \": \"[PatcherPhase] Starting delta update (SC LIVE "
                  "4.10.3-live.13165946) in C:\\\\Games\"  },\r\n"
                  "{ \"t\":\"2026-11-14 09:00:00.000\", \"[main][info] \": \"Installing Star Citizen LIVE "
                  "4.10.2-live.13170000\"  },\r\n"
                  "{ \"t\":\"2026-11-19 12:00:00.000\", \"[main][info] \": \"Installing Star Citizen LIVE "
                  "4.10.3-live.13220821\"  },\r\n"
                  "{ \"t\":\"2026-11-29 15:00:00.000\", \"[main][info] \": \"Installing Star Citizen TECH-PREVIEW "
                  "4.11.0-tech-preview.13300000 at 10.0.0.1-x.123456789\"  },\r\n");
        const std::vector<G::Version> vs = G::versions(ran, launcher);
        const bool versioned =
            vs.size() == 4 && vs[0].version == "12000001" && vs[0].build == 12000001 &&
            vs[0].since == localMs(2026, 9, 1, 10, 0, 0) && vs[1].version == "4.10.2" && vs[1].build == 12881860 &&
            vs[1].since == localMs(2026, 10, 8, 8, 0, 0) &&
            vs[1].builds == std::vector<long long>{12881860, 12913470, 13170000} && vs[2].version == "4.10.3" &&
            vs[2].build == 13165946 && vs[2].builds == std::vector<long long>{13165946, 13220821} &&
            vs[2].since == localMs(2026, 11, 12, 18, 35, 27) && vs[3].version == "4.11.0" && vs[3].build == 13300000 &&
            vs[3].since == localMs(2026, 11, 29, 15, 33, 9) && G::versions(root / "versions" / "PTU", launcher).empty() &&
            G::versions(ran, root / "versions" / "none").size() == 7;
        std::string seenVersions;
        for (const G::Version& v : vs) seenVersions += v.version + "@" + std::to_string(v.build) + " ";
        allPassed &= check(versioned, "a channel's versions, oldest first: each build's first start off its logs' "
                                      "names and Game.log, its name off the launcher's logs, hotfixes and a version's "
                                      "builds that come back as that version, a build no log names by its number (" +
                                          seenVersions + ")");

        // a plugin that asks for them, and one that does not
        writeFile(root / "hosted" / "gf" / "plugin.json",
                  "{\"id\":\"gf\",\"name\":\"GF\",\"version\":\"1\",\"access\":[\"game-files\"]}");
        writeFile(root / "hosted" / "gf" / "main.lua", R"LUA(
local ticks = 0
bedrock.every(1, function() ticks = ticks + 1 end)
function draw(ui)
  local names = {}
  for _, c in ipairs(bedrock.game.channels()) do names[#names + 1] = c.name end
  local files = bedrock.game.files("LIVE")
  local n = 0
  for _ in pairs(files) do n = n + 1 end
  local h = bedrock.hashes(files)
  local id = bedrock.backups.write("LIVE", files, {reason = "manual", summary = "s", binds = 3})
  local list = bedrock.backups.list("LIVE")
  local back = bedrock.backups.files("LIVE", id)
  local am = "client\\0\\Profiles\\default\\actionmaps.xml"
  ui.text(table.concat(names, ",") .. "|" .. n .. "|" .. list[1].reason .. "|" .. tostring(list[1].binds) .. "|" ..
          (list[1].allhash == h.all and "same" or "other") .. "|" .. (back[am].data == files[am].data and "back" or "lost") ..
          "|" .. ticks)
  local ok, why = bedrock.game.restore("LIVE", {["client\\0\\Profiles\\default\\attributes.xml"] = "<Attributes Version=\"2\"/>"})
  ui.text(tostring(ok) .. "|" .. tostring(why))
  ui.text(pcall(bedrock.backups.write, "LIVE", {["client\\0\\..\\x.xml"] = "x"}, {}) and "took it" or "refused it")
  local none, nowhy = bedrock.backups.list("NOPE")
  ui.text(tostring(none) .. "|" .. tostring(nowhy))
end
)LUA");
        writeFile(root / "hosted" / "plain" / "plugin.json", "{\"id\":\"plain\",\"name\":\"Plain\",\"version\":\"1\"}");
        writeFile(root / "hosted" / "plain" / "main.lua",
                  "function draw(ui) ui.text(tostring(bedrock.game) .. '|' .. tostring(bedrock.backups) .. '|' .. "
                  "tostring(bedrock.hashes) .. '|' .. type(bedrock.every)) end\n");
        // ...and the versions of a channel through it (builds no launcher's log names)
        writeFile(live / "logbackups" / "Game Build(90000001) 01 Sep 26 (10 00 00).log", "");
        writeFile(live / "logbackups" / "Game Build(90000002) 02 Sep 26 (11 30 00).log", "");
        writeFile(root / "hosted" / "vers" / "plugin.json",
                  "{\"id\":\"vers\",\"name\":\"Vers\",\"version\":\"1\",\"access\":[\"game-files\"]}");
        writeFile(root / "hosted" / "vers" / "main.lua", R"LUA(
function draw(ui)
  local out = {}
  for _, v in ipairs(bedrock.game.versions("LIVE")) do
    out[#out + 1] = v.version .. "@" .. v.build .. "@" .. v.since .. "@" .. table.concat(v.builds, "+")
  end
  local none, why = bedrock.game.versions("NOPE")
  ui.text(table.concat(out, ",") .. "|" .. tostring(none) .. "|" .. tostring(why))
end
)LUA");
        std::string seenGf, seenPlain, seenVers;
        {
            P::Host host(root / "hosted", root / "hoststate", "2.7.0", P::trustedKeys(), true);
            host.setGameFolder(live);
            host.setBackupRoot(root / "pluginbackups");
            host.load();
            const bool ran = host.runTimers(true);
            P::UiState st;
            for (const auto& item : host.draw("gf", st)) seenGf += item.text + "/";
            P::UiState st2;
            for (const auto& item : host.draw("plain", st2)) seenPlain += item.text + "/";
            P::UiState st3;
            for (const auto& item : host.draw("vers", st3)) seenVers += item.text + "/";
            if (!ran) seenGf += "no timer";
        }
        const std::string restored = G::gameRunning() ? "nil|Star Citizen is running/" : "1|nil/";
        allPassed &= check(seenGf == "LIVE,PTU|5|manual|3|same|back|1/" + restored + "refused it/nil|no such channel/" &&
                               seenPlain == "nil|nil|nil|function/" &&
                               std::filesystem::exists(root / "pluginbackups" / "LIVE"),
                           "a plugin with game-files access: channels, files, hashes, backups written and read back, "
                           "files put back unless the game runs, a bad name refused, its timer run; one without "
                           "has none of it (" + seenGf + " / " + seenPlain + ")");
        const std::string wantVers = "90000001@90000001@" + std::to_string(localMs(2026, 9, 1, 10, 0, 0)) +
                                     "@90000001,90000002@90000002@" + std::to_string(localMs(2026, 9, 2, 11, 30, 0)) +
                                     "@90000002|nil|no such channel/";
        allPassed &= check(seenVers == wantVers, "...and the versions of a channel, oldest first with the time of "
                                                 "their first start (" + seenVers + ")");
    }
}

}  // namespace selftest_detail
