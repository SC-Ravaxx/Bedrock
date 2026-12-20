// The pointer's log in dev builds (CursorLog.h): started once the window is up, told each round what the overlay is
// and where the player sits; its lines go to debug/cursor_log.csv.
#include "AppInternal.h"

#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)

namespace SCMiner {

namespace {

// Past 50 MB (a day of play is a few) the file becomes cursor_log.old.csv
constexpr std::uintmax_t CURSOR_LOG_MAX_BYTES = 50ull << 20;

}  // namespace

void Application::tendCursorLog() {
    if (!gui_) return;
    if (!cursorLog_.running()) {
        CursorLog::Hooks hooks;
        hooks.gameRunning = [] { return GameFiles::gameRunning(); };
        hooks.now = [] { return clockMillis("%Y-%m-%d %H:%M:%S"); };
        hooks.write = [](const std::string& lines) {
            const DebugCsv log{"cursor_log", CursorLog::HEADER, CURSOR_LOG_MAX_BYTES};
            std::ofstream out;
            if (!openDebugCsv(out, log)) return false;
            out << lines;
            out.close();
            return !out.fail();
        };
        cursorLog_.start(gui_->windowHandle(), std::move(hooks));
        gui_->setWindowsKeyNote([this](const char* word) { cursorLog_.note(word); });
    }
    cursorLog_.setOverlay(gui_->isOverlayMode(), gui_->overlayStripOnLeft(), gui_->overlayStripWidth());
    const int seat = !telemetrySeat_.known ? 0 : telemetrySeat_.onFoot ? 1 : telemetrySeat_.pilot ? 2 : 3;
    cursorLog_.setSeat(seat);
}

}  // namespace SCMiner

#endif  // BEDROCK_DEV_TOOLS && _WIN32
