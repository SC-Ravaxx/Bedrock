// The marker label's window and the thread that keeps it under the game's
// signal marker (MarkerLabel.h is its pure part). Windows only: on Linux the
// label is never made.
//
// The thread owns the window - it is made, painted, moved and shown there - so
// a scan that holds the main thread for a third of a second never holds the
// label. The main thread arms it with each accepted reading (the plate on the
// screen and its picture from that reading's frame) and hands it the picture
// the GUI painted; the thread then finds the plate again on every new frame in
// a small box about its last place and moves the window with it.
#pragma once
#ifdef _WIN32

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include <Windows.h>
#include <opencv2/core.hpp>

#include "MarkerLabel.h"

namespace SCMiner {

class MarkerLabelWindow {
public:
    // A box of the screen as the scan's own capture gives it, and the number of
    // the frame it is of (the same number again: nothing new on the screen);
    // `tick` is how often the follower asks (ScreenCapture::grabBox)
    using Grab = std::function<cv::Mat(const cv::Rect& box, std::uint64_t* frame, std::chrono::microseconds tick)>;
    // The game's window, for whether it is in front (ScreenCapture::gameWindow)
    using GameWindow = std::function<HWND()>;
    MarkerLabelWindow(Grab grab, GameWindow game);
    ~MarkerLabelWindow();   // the thread ends and takes the window with it
    MarkerLabelWindow(const MarkerLabelWindow&) = delete;
    MarkerLabelWindow& operator=(const MarkerLabelWindow&) = delete;

    // An accepted reading of `value`: the plate on the screen, the reading's
    // crop and where that crop stands on the screen, the game's viewport. A
    // value other than the one up, or a label that was down, is a new sighting
    // (the plate's picture cut from the crop); the same one read again renews
    // the picture at the sighting's size (MarkerLabel::renewIn). `digits`: the
    // row the reader read the figures from, on the screen (empty: not known) -
    // the marker's ink is looked for on it (MarkerLabel::inkAbout).
    void sighted(int value, const cv::Rect& plate, const cv::Mat& crop, const cv::Point& cropAt,
                 const cv::Rect& viewport, const cv::Rect& digits = cv::Rect());
    // The picture to show, premultiplied BGRA rows of `width` pixels (the GUI
    // paints it: MinerGUI::paintMarkerLabel)
    void setPicture(int width, int height, std::vector<std::uint32_t> pixels);
    // Whether it may be up: the setting, live, no rock's panel - and the value
    // the overlay shows now. Not allowed, or another value: down until the next
    // reading. `why`: what keeps it from being allowed, for the dev build's
    // diary (debug/marker_label.txt, MarkerLabel::Diary).
    void allow(bool allowed, int valueOnShow, const char* why = nullptr);
    // Kept out of screen captures (MinerGUI::keptOutOfCaptures); left in, the
    // scan's ownWindows blacks it out of its own picture
    void keepOutOfCaptures(bool out);
    // Since when it is up for this sighting - the ten seconds of the red rim
    // count from there - or nothing while it is down
    std::optional<std::chrono::steady_clock::time_point> upSince() const;
    // For the signature on show (ShownSignature.h): the value whose marker the
    // follower follows now (0: none), and the value whose marker it lost last -
    // unseen for LOST_AFTER_S - and when
    struct Following {
        int value = 0;
        int lost = 0;
        std::chrono::steady_clock::time_point lostAt{};
    };
    Following following() const;

    // What following has cost so far: steps taken (a new frame each), their
    // milliseconds (grab and match), the frames between them
    struct Cost {
        long long steps = 0;
        double stepMs = 0.0, worstMs = 0.0;
        long long ticks = 0;
    };
    Cost cost() const;

    // The label's window as its thread makes it, hidden: layered (its
    // picture by UpdateLayeredWindow), the mouse going through it, never
    // activated, not in the taskbar or Alt+Tab, over the game. Public for the
    // self-test, which makes one, never shows it and destroys it again.
    static HWND makeWindow();
    // `bitmap` (premultiplied 32-bit, `size`) into the window at `at` on the
    // screen by UpdateLayeredWindow - shown or hidden as it was
    static bool putPicture(HWND hwnd, HBITMAP bitmap, const cv::Size& size, const cv::Point& at);
    // Out of screen captures or in them (MinerGUI::keptOutOfCaptures decides)
    static bool excludeFromCaptures(HWND hwnd, bool out);
    // Whether the game counts as the window in front, `front` being the
    // foreground window: the game itself, or one of Bedrock's own windows -
    // the overlay, the full window, a dialog of its. The overlay is switched
    // on and off from Bedrock's window, so that click puts Bedrock in front;
    // asked for the game alone, the label went down at the switch and stayed
    // down until the player clicked into the game again. Another program in
    // front, or the game minimised, takes it down as before.
    static bool gameInFront(HWND front, HWND game);

private:
    void run();
    void tick(HWND hwnd);
    void showPicture(HWND hwnd, const cv::Rect& at);
    void takeDown(HWND hwnd);
    // A line in the dev build's diary when `kind` is a new state (`detail`
    // only made then); nothing in other builds
    void note(const std::string& kind, const std::function<std::string()>& detail);

    Grab grab_;
    GameWindow game_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<DWORD> threadId_{0};

    mutable std::mutex lock_;
    // ---- under lock_: what the main thread hands over ----
    bool allowed_ = false;
    bool armed_ = false;           // a reading put it up and nothing took it down since
    bool newSighting_ = false;     // ...and it has not been shown for this one yet
    int value_ = 0;
    cv::Rect plate_;               // the plate on the screen where the sighting's reading found it
    std::optional<cv::Rect> renewedAt_;   // ...and where a renewal put it (the follower had lost it lately)
    MarkerLabel::Pictures platePictures_;   // the sighting's picture and the one followed now
    cv::Rect ink_;                 // the marker as seen inside it (MarkerLabel::inkBox), from the sighting
    cv::Rect row_;                 // ...and the figures' row in it (MarkerLabel::figuresMatch); empty: not known
    cv::Rect viewport_;
    std::vector<std::uint32_t> pixels_;
    cv::Size pictureSize_;
    bool pictureNew_ = false;
    bool keepOut_ = false;
    std::optional<std::chrono::steady_clock::time_point> upSince_;
    Cost cost_;
    long long sighting_ = 0;       // goes up with every reading handed over
    bool followedLately_ = false;  // the last step found the marker
    bool widenOnce_ = false;       // a reading renewed the picture: the next step looks wider
    std::string notAllowed_;       // what keeps it from being allowed (the diary)
    std::string disarmed_;         // what took it down last (the diary)
    Following following_;          // (following())

    // ---- the thread's own ----
    bool shown_ = false;
    cv::Rect at_;                  // where the window stands
    MarkerLabel::Follower follower_;   // searches only while the label is up
    MarkerLabel::Figures figures_;     // ...and whether the figures under it are still the sighting's
    int changedValue_ = 0;             // the value taken down last because its figures changed
    std::uint64_t lastFrame_ = 0;
    bool keptOut_ = false;
    std::chrono::microseconds tick_{16667};   // how often it steps (the display's rate)
    HWND gameHwnd_ = nullptr;
    std::chrono::steady_clock::time_point gameAsked_{};
    HBITMAP bitmap_ = nullptr;
    void* bits_ = nullptr;
    cv::Size bitmapSize_;
    // the diary's (dev builds): its lines, and how following went since the sighting
    MarkerLabel::Diary diary_;
    cv::Rect sightedAt_;           // the reading's plate on the screen
    int found_ = 0, missed_ = 0, emptyGrabs_ = 0;
    double lastScore_ = 0.0;
    cv::Mat lastView_;             // the last box followed in, and where it stood
    cv::Rect lastBox_;
    bool pictured_ = false;        // this sighting's pictures are taken
    int pictures_ = 0;             // ...and how many sightings have had theirs
};

}  // namespace SCMiner

#endif  // _WIN32
