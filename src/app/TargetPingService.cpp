// The ping for a target ore in the app: the Settings' box with its line in
// region_config.txt, the signatures the scan reads handed to TargetPing's
// rule, and an own sound in the ping's place - a file chosen in Settings,
// kept in the data folder. The rule, the ping, the check of a sound file and
// playing are TargetPing's.
#include "AppInternal.h"
#include "TargetPing.h"

namespace SCMiner {

// The own sound's place in the data folder
static std::filesystem::path targetSoundFile() {
    return std::filesystem::path(dataPath(TargetPing::SOUND_FILE));
}

void Application::setupTargetPing() {
    if (!gui_) return;
    gui_->setTargetPing(targetPing_);
    gui_->setTargetPingCallback([this](bool on) { setTargetPing(on); });
    // an own sound kept from before: checked again as it is read
    const TargetPing::Sound kept = TargetPing::keptSound(targetSoundFile());
    if (kept.fault == TargetPing::SoundFault::None) {
        TargetPing::setSound(kept.wav);
        gui_->setTargetSound(kept.name.empty() ? TargetPing::SOUND_FILE : kept.name);
    }
    gui_->setTargetSoundDefaultCallback([this]() { defaultTargetSound(); });
}

// Once a round: a file chosen in Settings is read, checked and copied off
// this thread; taken, it is the sound from here on and plays once - what was
// chosen. Refused, the Settings say why and the sound in use stays.
void Application::serviceTargetSound() {
    if (!gui_) return;
    std::wstring chosen;
    if (!targetSoundJob_.busy() && gui_->takeTargetSoundPick(chosen)) {
        targetSoundJob_.start([file = std::filesystem::path(chosen), keep = targetSoundFile()] {
            return TargetPing::takeSound(file, keep);
        });
    }
    if (!targetSoundJob_.ready()) return;
    // (an exception in the job: refused as no sound, the one in use stays)
    const TargetPing::Sound sound = targetSoundJob_.take("[target ping] sound").value_or(TargetPing::Sound{});
    if (sound.fault != TargetPing::SoundFault::None) {
        gui_->setTargetSoundRefused((int)sound.fault);
        return;
    }
    TargetPing::setSound(sound.wav);
    gui_->setTargetSound(sound.name.empty() ? TargetPing::SOUND_FILE : sound.name);
    soundTargetPing();
}

// Use default: the ping again, the own sound's file gone; the ping plays once
void Application::defaultTargetSound() {
    TargetPing::setSound({});
    std::error_code ec;
    std::filesystem::remove(targetSoundFile(), ec);
    if (gui_) gui_->setTargetSound(std::string());
    soundTargetPing();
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
