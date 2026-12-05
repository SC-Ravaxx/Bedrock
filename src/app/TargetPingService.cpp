// The ping for a target ore in the app: the Settings' box with its line in
// region_config.txt, and the signatures the scan reads handed to TargetPing's
// rule. The rule, the ping and playing it are TargetPing's.
#include "AppInternal.h"
#include "TargetPing.h"

namespace SCMiner {

void Application::setupTargetPing() {
    if (!gui_) return;
    gui_->setTargetPing(targetPing_);
    gui_->setTargetPingCallback([this](bool on) { setTargetPing(on); });
}

// The box ticked or not. Ticked, the ping plays once: what was switched on.
void Application::setTargetPing(bool on) {
    targetPing_ = on;
    saveRegionConfig();
    if (gui_) gui_->setTargetPing(targetPing_);
    if (on) soundTargetPing();
}

// The scan read this signature and the page shows its matches: where one of
// them is a target - a row that blinks - the rule says whether it is new on
// view. It hears of every such reading, the box ticked or not, so that a
// target already on view when the box is ticked is not taken for a new one.
void Application::targetRead(int signature) {
    if (!gui_ || !gui_->targetOnScanPage()) return;
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (TargetPing::onView(targetHeard_, signature, now) && targetPing_) soundTargetPing();
}

void Application::soundTargetPing() {
    // (Linux with none of the players there: the desktop's bell)
    if (!TargetPing::play()) MessageBeep(MB_ICONASTERISK);
}

}  // namespace SCMiner
