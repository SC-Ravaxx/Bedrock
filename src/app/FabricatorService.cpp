// The fabrication kiosk: its blueprint list looked for on the screen, the
// tooltip at the pointer read, and the blueprint it names marked owned in the
// library. What to do when is FabricatorWatch's; reading the picture is
// FabricatorKiosk's.
#include "AppInternal.h"

namespace SCMiner {

// Like the refinery's terminal (lookForRefinery): the picture taken on the
// window's thread, read off it. While the player is in a seat or at a rock
// no kiosk is in reach, and the scan has the screen to itself.
void Application::lookForFabricator() {
    if (!gui_) return;
    const auto now = std::chrono::steady_clock::now();
    // a look read: a sure name off the tooltip marks its blueprint owned
    if (fabricatorJob_.ready()) {
        const KioskReading read = fabricatorJob_.take("[fabricator] reading").value_or(KioskReading{});
        const int blueprint = fabricator_.take(read, now);
        bool fresh = false;
        if (blueprint >= 0) {
            fresh = library_.seenAtKiosk(blueprint);
            fabricator_.marked(blueprint, fresh);
            if (fresh) {
                pushLibrary();
                // ...and into the game's texts, as for a blueprint received:
                // a few seconds' grace, the kiosk marks several in a row
                gameTextsDue_ = true;
                gameTextsDueAt_ = now + std::chrono::seconds(5);
            }
        }
        // what the tooltip named, where the pointer was and where its box: a
        // first visit shows whether Windows' pointer follows the game's arrow
        if (FabricatorWatch::readsTooltip(read.list)) {
            const std::string line = fabricator_.consoleLine(read, blueprint, fresh);
            if (!line.empty()) std::cout << "\n[fabricator] " << line << std::endl;
        }
    }
    // what the foot says of it, pushed where it changed - by the clock too
    const std::wstring words = fabricator_.footWords(now);
    if (words != fabricatorFootPushed_) {
        fabricatorFootPushed_ = words;
        gui_->setFabricatorFoot(words);
    }
    if (!fabricator_.lookNow(now, fabricatorJob_.busy())) return;
    fabricator_.looked(now);
    if (!FabricatorWatch::mayLook(gameOnScreen(), seated(), inScan_, now - lastRockPanel_ < std::chrono::seconds(30))) return;
    const auto viewport = ScreenCapture::gameViewport();
    if (!viewport) return;
    const HWND game = ScreenCapture::gameWindow();
    if (game && gameCovered(game)) return;
    // the pointer as the picture is taken: the tooltip stands at it
    POINT cursor{};
    const bool pointed = GetCursorPos(&cursor) != FALSE;
    const cv::Mat frame = screenCapture_.captureRegion(regionOf(*viewport));
    if (frame.empty()) return;
    cv::Point pointer(-1, -1);
    if (!pointed || !pointerInPicture(cursor.x, cursor.y, *viewport, frame.size(), pointer)) pointer = cv::Point(-1, -1);
    TextLineReader* reader = ownReader(fabricatorLines_);
    if (!reader->ready()) return;
    const cv::Rect lastBar = fabricator_.lastBar(now);
    // (no thread to be had: the next look tries again)
    fabricatorJob_.start([frame, pointer, reader, lastBar]() {
        return FabricatorWatch::look(frame, pointer, *reader, lastBar);
    });
}

}  // namespace SCMiner
