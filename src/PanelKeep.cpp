// The rock panel's pictures kept for a bug report: which looks are kept, and
// the ring of files they go into.
#include "PanelKeep.h"

#include "PanelFive.h"
#include "ScanPanel.h"

#include <opencv2/imgcodecs.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace SCMiner {

namespace {

constexpr const char* RING_NAME = "panel5";   // the files' name, panel5_<n>

bool isRockMass(const std::string& mass) {
    return !mass.empty() && mass[0] != '0' &&
           std::all_of(mass.begin(), mass.end(), [](char c) { return c >= '0' && c <= '9'; });
}

}  // namespace

bool PanelKeep::sameRock(const std::string& a, const std::string& b) {
    // right-aligned, as numeralsOff counts them
    const size_t n = (std::max)(a.size(), b.size());
    int off = 0;
    for (size_t i = 0; i < n; i++) {
        const char x = i < a.size() ? a[a.size() - 1 - i] : 0;
        const char y = i < b.size() ? b[b.size() - 1 - i] : 0;
        const bool zeroEight = (x == '0' || x == '8') && (y == '0' || y == '8');
        if (x != y && !zeroEight) off++;
    }
    return off <= 1;
}

std::string PanelKeep::massOf(const ScanPanel& panel) {
    // 5.0's reader gives the text where it found the mass's word
    return panel.figures[0].text;
}

cv::Rect PanelKeep::cut(const ScanPanel& panel, const cv::Size& frame) {
    return fivePanelCut(panel, frame);
}

PanelKeep::Kept PanelKeep::look(const ScanPanel& panel, const cv::Size& frame, double seconds) {
    if (!panel.found && panel.labels.x < 0) return Kept::None;   // no panel; how long, seenAt_ tells
    // back after a while: another stay, as RockViewHold has it - nobody
    // scans a new rock inside twelve seconds
    if (seconds - seenAt_ >= AWAY) {
        unreadFrom_ = -1;
        unreadKept_ = false;
    }
    seenAt_ = seconds;
    const std::string mass = massOf(panel);
    const bool rock = isRockMass(mass);
    const bool kept = rock && std::any_of(rocks_.begin(), rocks_.end(),
                                          [&](const std::string& other) { return sameRock(mass, other); });
    if (panel.found) {
        unreadFrom_ = -1;
        if (!rock || kept || cut(panel, frame).area() <= 0) return Kept::None;
        rocks_.push_back(mass);
        while ((int)rocks_.size() > RING) rocks_.pop_front();
        return Kept::Rock;
    }
    // the labels, and no figures: the game's first look at a rock it is
    // still scanning is that for a second or two, and a MOLE turret's panel
    // most of the time between the looks the second reader reads
    if (unreadFrom_ < 0) unreadFrom_ = seconds;
    if (kept || unreadKept_ || seconds - unreadFrom_ < UNREAD_AFTER || seconds - unreadAt_ < UNREAD_EVERY ||
        cut(panel, frame).area() <= 0) {
        return Kept::None;
    }
    unreadKept_ = true;
    unreadAt_ = seconds;
    return Kept::Unread;
}

int PanelKeep::nextNumber(const std::string& dir) {
    if (last_ == 0) {
        // the newest file of the ring, as an earlier start left it
        std::filesystem::file_time_type when{};
        std::error_code ec;
        for (int n = 1; n <= RING; n++) {
            const std::filesystem::path file =
                std::filesystem::path(dir) / (std::string(RING_NAME) + "_" + std::to_string(n) + ".png");
            if (!std::filesystem::exists(file, ec)) continue;
            const auto t = std::filesystem::last_write_time(file, ec);
            if (ec) continue;
            if (last_ == 0 || t > when) {
                last_ = n;
                when = t;
            }
        }
    }
    last_ = last_ % RING + 1;
    return last_;
}

bool PanelKeep::write(const std::string& dir, const cv::Mat& frame, const ScanPanel& panel, Kept kept,
                      const About& about, std::string* written) {
    const cv::Rect part = cut(panel, frame.size());
    if (kept == Kept::None || part.area() <= 0) return false;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const std::string name = std::string(RING_NAME) + "_" + std::to_string(nextNumber(dir));
    const std::filesystem::path base = std::filesystem::path(dir) / name;
    bool saved = false;
    try {
        saved = cv::imwrite((base.string() + ".png"), frame(part));
    } catch (const cv::Exception&) {
        saved = false;
    }
    if (!saved) return false;
    // The first five lines as the PTU's panel5 files had them, which the
    // tools read; what it is after them
    std::ofstream out(base.string() + ".txt", std::ios::trunc);
    out << "frame " << frame.cols << "x" << frame.rows << "\ncut " << part.x << "," << part.y << " " << part.width << "x"
        << part.height << "\ntone mapped " << (about.toneMapped ? 1 : 0) << "\nlabels " << panel.labels.x << ","
        << panel.labels.y << " x" << panel.labelScale << "\nread " << panel.note << "\n";
    out << "kept " << (kept == Kept::Rock ? "rock " + massOf(panel) : std::string("unread")) << "\n";
    out << "panel 5.0\n";
    if (panel.found) {
        char figures[96];
        std::snprintf(figures, sizeof(figures), "%.0f kg, %.0f %%, %.2f, %.2f SCU", panel.stats.mass,
                      panel.stats.resistance, panel.stats.instability, panel.stats.scu);
        out << "figures " << figures << (panel.stats.ore.empty() ? "" : ", " + panel.stats.ore) << "\n";
    }
    out << "ship " << (about.ship.empty() ? "not named by the game's log" : about.ship)
        << (about.ship.empty() ? "" : about.seated ? ", seated" : ", not seated") << "\n";
    if (!about.channel.empty()) out << "channel " << about.channel << "\n";
    if (written) *written = name;
    return true;
}

}  // namespace SCMiner
