// The drag of a window that bypasses the window manager, kept under the pointer while the GUI thread is behind
// (LinuxWindows::followsDrag): a thread with an X connection of its own reads the pointer every POLL and moves the
// window to where the GUI's last move would have it, until the button is up.
#include "Win32ShimInternal.h"
#include "LinuxWindows.h"

#include <xcb/xcb.h>

#include <atomic>
#include <chrono>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <thread>

namespace {

namespace W = SCMiner::LinuxWindows;
using Clock = std::chrono::steady_clock;

// 250 reads a second while a drag runs: a hand at 1000 px/s goes 4 px between two, the strip is 45 px wide
constexpr auto POLL = std::chrono::milliseconds(4);
// ...and the button up this long ends the thread where the drag's end was never told (its window gone)
constexpr auto UP_GIVE_UP = std::chrono::milliseconds(1000);

class Follower {
public:
    ~Follower() { stop(); }

    void told(std::uint32_t window, W::Point pointer, W::Point placed) {
        {
            std::lock_guard<std::mutex> hold(lock_);
            offset_ = {pointer.x - placed.x, pointer.y - placed.y};
            pointerAtGuiMove_ = pointer;
            guiMoved_ = Clock::now();
            if (running_ && window_ == window) return;
        }
        stop();
        window_ = window;
        running_ = true;
        thread_ = std::thread([this, window] { run(window); });
    }

    void stop() {
        running_ = false;
        if (thread_.joinable()) thread_.join();
    }

private:
    void run(std::uint32_t window) {
        xcb_connection_t* c = xcb_connect(nullptr, nullptr);
        if (xcb_connection_has_error(c)) {
            xcb_disconnect(c);
            running_ = false;
            return;
        }
        const xcb_window_t root = xcb_setup_roots_iterator(xcb_get_setup(c)).data->root;
        W::Point placed{INT_MIN, INT_MIN};
        Clock::time_point up = Clock::now();
        while (running_) {
            std::this_thread::sleep_for(POLL);
            while (xcb_generic_event_t* e = xcb_poll_for_event(c)) free(e);   // errors of a window gone meanwhile
            xcb_query_pointer_reply_t* q = xcb_query_pointer_reply(c, xcb_query_pointer(c, root), nullptr);
            if (!q) break;
            const W::Point pointer{q->root_x, q->root_y};
            const bool down = (q->mask & XCB_BUTTON_MASK_1) != 0;
            free(q);
            if (down) up = Clock::now();
            else if (Clock::now() - up >= UP_GIVE_UP) break;
            W::Point to;
            {
                std::lock_guard<std::mutex> hold(lock_);
                const long behind =
                    (long)std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - guiMoved_).count();
                const bool moved = pointer.x != pointerAtGuiMove_.x || pointer.y != pointerAtGuiMove_.y;
                if (!W::followsDrag(behind, down, moved)) continue;
                to = {pointer.x - offset_.x, pointer.y - offset_.y};
            }
            if (to.x == placed.x && to.y == placed.y) continue;
            const std::uint32_t xy[] = {(std::uint32_t)to.x, (std::uint32_t)to.y};   // INT16 on the wire
            xcb_configure_window(c, window, XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y, xy);
            xcb_flush(c);
            placed = to;
        }
        xcb_disconnect(c);
        running_ = false;
    }

    std::mutex lock_;
    W::Point offset_, pointerAtGuiMove_;
    Clock::time_point guiMoved_;
    std::uint32_t window_ = 0;
    std::atomic<bool> running_{false};
    std::thread thread_;
};

Follower& follower() {
    static Follower f;
    return f;
}

}  // namespace

namespace bedrock_shim {

void followDrag(std::uint32_t window, int pointerX, int pointerY, int windowX, int windowY) {
    follower().told(window, {pointerX, pointerY}, {windowX, windowY});
}

void endFollowDrag() { follower().stop(); }

}  // namespace bedrock_shim
