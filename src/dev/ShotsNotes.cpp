// Shots of the notebook: the notes, the media rail, names offered while
// typing (Windows only), a note dragged, an import refused, the trash and a
// note being named.
#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "DevSwitch.h"
#include "AppPaths.h"
#include "MinerGUI.h"
#include "SignatureAnalyzer.h"
#include "MiningHardware.h"
#include "RefineryData.h"
#include "CraftingData.h"
#include "UexPrices.h"
#include "UexMarket.h"
#include "WhereToBuy.h"
#include "Datarunner.h"
#include "TextLineReader.h"
#include "PluginHost.h"
#include "GameFiles.h"
#include "resource.h"
#include <ctime>
#include <memory>

#include <Windows.h>
#include <opencv2/opencv.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <dwmapi.h>
#include "ShotRun.h"

namespace SCMiner::dev_detail {

void ShotRun::shootNotes() {
    // ...and the notebook, with whatever notes\ holds
    gui.toggleNotes();
    gui.openNoteForShot();
    pump();
    shoot(gui.notesHandle(), "notes.png", true);
    gui.noteInfoForShot(true);
    pump();
    shoot(gui.notesHandle(), "notes_info.png", true);
    gui.noteInfoForShot(false);
    // ...and the media rail with something on it. A picture this run has
    // already written is used, so the shot needs nothing from outside.
    {
        const std::string picture = dir + "/blueprints.png";
        if (std::filesystem::exists(picture)) {
            gui.addMediaForShot(std::filesystem::path(picture).wstring());
            pump();
            shoot(gui.notesHandle(), "notes_media.png", true);
            gui.foldMediaForShot(false);
            pump();
            shoot(gui.notesHandle(), "notes_media_shut.png", true);
            gui.foldMediaForShot(true);
            pump();
            // ...and the picture opened in Bedrock's own window
            gui.openShotForShot();
            pump();
            shoot(gui.shotHandle(), "note_picture.png", true);
        }
    }
    gui.suggestForShot();
    pump();
    shoot(gui.suggestHandle(), "notes_suggest.png");
    // ...and the same in the window it belongs to, as it happens: a line
    // typed into the open note word by word, then a recipe's name letter by
    // letter - the names on offer from the third letter, under the end of the
    // text - and the first one taken, the way Enter takes it. Every step is a
    // frame in frames_autocomplete\ for a GIF; the fullest list is also
    // notes_autocomplete.png. The list is a window of its own, laid into the
    // notes picture where it stands. Windows only: the typing goes through
    // the rich edit control's own messages, which the Linux build's control
    // shim does not all answer, and the run crashes there.
#ifdef _WIN32
    gui.openNoteForShot();
    pump();
    if (gui.notesHandle()) {
        const std::string frames = dir + "/frames_autocomplete";
        std::filesystem::create_directories(frames, ec);
        int frame = 0;
        auto still = [&]() -> cv::Mat {
            bool okNotes = true;
            cv::Mat notes = grab(gui.notesHandle(), true, okNotes);   // draws, and learns where the text ends
            if (notes.empty() || !gui.suggestHandle() || !IsWindowVisible(gui.suggestHandle())) return notes;
            gui.placeSuggestForShot();
            bool okList = true;
            const cv::Mat list = grab(gui.suggestHandle(), false, okList);
            RECT at{};
            GetWindowRect(gui.suggestHandle(), &at);
            POINT origin{0, 0};
            ClientToScreen(gui.notesHandle(), &origin);
            const cv::Rect where(at.left - origin.x, at.top - origin.y, list.cols, list.rows);
            const cv::Rect inside = where & cv::Rect(0, 0, notes.cols, notes.rows);
            if (!list.empty() && inside.area() > 0) {
                list(cv::Rect(inside.x - where.x, inside.y - where.y, inside.width, inside.height))
                    .copyTo(notes(inside));
            }
            return notes;
        };
        auto keep = [&](const cv::Mat& picture) {
            if (picture.empty()) return;
            char name[32];
            std::snprintf(name, sizeof(name), "/%02d.png", frame++);
            cv::imwrite(frames + name, picture);
        };
        keep(still());
        for (const wchar_t* typed : {L"\r\nNext ", L"on ", L"the ", L"list: ", L"a", L"n", L"t", L"i", L"u"}) {
            gui.suggestInNoteForShot(typed);
            pump();
            const cv::Mat picture = still();
            keep(picture);
            if (std::wstring(typed) == L"u") save(picture, "notes_autocomplete.png", true);
        }
        gui.acceptSuggestForShot();
        pump();
        keep(still());
        std::cout << "frames_autocomplete: " << frame << " frames" << std::endl;
    }
#endif
    gui.dragNoteForShot(true);
    pump();
    shoot(gui.notesHandle(), "notes_drag.png", true);
    gui.dragNoteForShot(false);
    pump();
    // ...an import refused, for real: the bundle in the data folder carries
    // a [[Quantanium]] nobody spells that way. Before the trash, so the
    // tree in the picture is still whole.
    gui.importForShot((data / "import_bad.txt").wstring());
    pump();
    shoot(gui.notesHandle(), "notes_import.png", true);
    gui.openTrashForShot();
    pump();
    shoot(gui.notesHandle(), "notes_trash.png", true);
    gui.startNamingForShot();
    pump();
    shoot(gui.notesHandle(), "notes_naming.png", true);
    shootNotesStates();
}

// A folder picked with nothing open and its delete armed; then an import that worked, big enough that the left
// column scrolls
void ShotRun::shootNotesStates() {
    gui.pickNoteFolderForShot();
    pump();
    shoot(gui.notesHandle(), "notes_folder.png", true);
    const std::filesystem::path many = data / "import_many.txt";
    {
        std::ofstream out(many, std::ios::binary);
        out << "BEDROCK NOTES 1\n";
        for (int i = 1; i <= 13; i++) {
            out << "NOTE\tSurveys\tSurvey " << (i < 10 ? "0" : "") << i << "\t1\nRocks seen on the day side.\n";
        }
    }
    gui.importForShot(many.wstring());
    pump();
    shoot(gui.notesHandle(), "notes_done.png", true);
    gui.scrollNotesForShot(5000.0f);
    pump();
    shoot(gui.notesHandle(), "notes_scrolled.png", true);
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
