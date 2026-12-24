#pragma once

#define NOMINMAX
#include <Windows.h>
#include <d3d11.h>
#include <dxgi1_5.h>
#include <wrl/client.h>
#include <opencv2/opencv.hpp>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "DuplicationRetry.h"

namespace SCMiner {

// Grabs the screen through the Desktop Duplication API instead of GDI.
//
// GDI's BitBlt hands back an 8-bit SDR image. On a display running in HDR that
// image has every highlight cut off at pure white: measured on the same scene,
// 22.7 % of the screen centre was 255/255/255 with HDR on against 0.4 % with it
// off, and the HUD text simply drowned in the white. No threshold, channel or
// template can recover that - the information is gone before the reader ever
// sees it.
//
// Duplication gives the desktop in its own format: the 16-bit float scRGB
// buffer when the display is in HDR, plain BGRA when it is not. The float
// buffer keeps the highlights, and this class tone-maps them down itself
// rather than letting Windows clip them.
//
// SDR is passed through byte for byte, so an SDR display gives the same
// image as GDI does.
class DxgiCapture {
public:
    ~DxgiCapture();

    // A region in virtual-screen coordinates, as 8-bit BGR. Empty when
    // duplication is unavailable (no permission, a remote session, a driver
    // that refuses) - the caller then falls back to GDI.
    cv::Mat grab(const cv::Rect& region, bool light = true) { return grab(region, -1, nullptr, light); }
    // ...waiting up to waitMs for a new frame (-1: as above) and saying which
    // frame the picture is of - a count that goes up with every new frame
    // copied, whoever asked: the marker label's follower shares this
    // duplication with the scan (one per output and process). `light` false
    // leaves rawStats to the other pictures: on an HDR desktop it is 9 ms of
    // the processor for one of 5120x1440 (24 December 2026).
    cv::Mat grab(const cv::Rect& region, int waitMs, std::uint64_t* frame, bool light);

    // The marker label's follower takes its box in two halves
    // (ScreenCapture::grabBox), so that it never waits inside the duplication
    // or on the GPU while it holds the capture's lock. copyBox takes a new
    // frame if one is there (else keeps the copy held) and has the GPU copy
    // the box out of it, waiting for neither; readBox hands the box over once
    // the GPU is done - StillCopying until then. `tick` is how often the
    // follower asks: for that long and FOLLOWER_MARGIN more, what it asked
    // counts as the screen as it is, and the scan's grabs take it without
    // waiting for another frame (waitFor).
    bool copyBox(const cv::Rect& box, std::chrono::microseconds tick);
    enum class BoxRead { Done, StillCopying, Failed };
    BoxRead readBox(cv::Mat& box, std::uint64_t* frame);

    // How long a grab waits for a new frame, in ms: `waitMs` where one is
    // given; none where the duplication was asked less than `freshFor` ago -
    // the follower's tick and its margin: a frame that came since is taken
    // without waiting, and if none came the copy held is still the screen;
    // else ACQUIRE_TIMEOUT_MS (16). Public for the self-test.
    static unsigned waitFor(int waitMs, bool content, std::chrono::microseconds sinceAsked,
                            std::chrono::microseconds freshFor);

    // Whether the last successful grab came from an HDR (float) desktop
    bool lastFrameWasHdr() const { return hdr_; }
    // The monitor the last grab was of, in virtual-screen coordinates: a
    // region that reaches past it comes back cut to it
    const cv::Rect& outputRect() const { return outputRect_; }

    // Where the light actually sits in the last HDR frame, in scRGB units
    // (1.0 = SDR white, 80 nits). Needed to set the tone curve from measurement
    // rather than from an assumption about what the game outputs. Empty for an
    // SDR frame, where the question does not arise.
    std::string rawStats() const;

    // The half-float to display-byte table, exposed so it can be checked
    // without an HDR display to hand: on a machine that never runs HDR the
    // branch that uses it is never executed, and a mistake in it would only
    // ever surface on somebody else's setup.
    static std::vector<unsigned char> makeToneCurve();
    const std::string& lastError() const { return lastError_; }

private:
    template <typename T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;

    // Builds (or rebuilds) the duplication for the monitor the region sits on
    bool ensureFor(const cv::Rect& region);
    void reset();
    // The newest frame into desktop_ if one came since the last time, waiting
    // up to `timeout` ms for one; false where the duplication broke
    bool acquire(unsigned timeout);
    struct Staging {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;   // a box of desktop_, CPU-readable
        cv::Size size{0, 0};
        DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    };
    bool ensureStaging(Staging& staging, int width, int height, DXGI_FORMAT format);
    cv::Mat convert(const D3D11_MAPPED_SUBRESOURCE& mapped, int width, int height, bool light) const;

    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGIOutputDuplication> duplication_;
    ComPtr<ID3D11Texture2D> desktop_;   // our own copy of the last frame
    Staging staging_;                   // the scan's region
    // the follower's box, a texture of its own: the two sizes taking turns
    // in one would have it made anew for nearly every grab
    Staging boxStaging_;
    bool boxPending_ = false;           // copyBox has sent a box the GPU is copying
    cv::Size boxSize_{0, 0};
    std::uint64_t boxFrame_ = 0;        // ...of this frame

    HMONITOR monitor_ = nullptr;
    cv::Rect outputRect_;               // the monitor in virtual-screen coords
    DXGI_FORMAT format_ = DXGI_FORMAT_UNKNOWN;
    bool hdr_ = false;
    bool content_ = false;              // a presented frame has been seen
    std::uint64_t frames_ = 0;          // frames copied into desktop_
    // when the duplication was last asked - what it said then (a new frame,
    // or nothing new) makes desktop_ the screen as it was at that moment
    std::chrono::steady_clock::time_point askedAt_{};
    std::chrono::microseconds freshFor_{0};   // the follower's tick and margin (copyBox)

    DuplicationRetry retry_;            // when DuplicateOutput is asked again after a refusal
    std::string lastError_;

    // Maps every possible half-float bit pattern straight to a display byte,
    // tone-mapping and sRGB-encoding on the way. Built once - doing the curve
    // per pixel with expf and powf would cost more than the capture itself.
    std::vector<unsigned char> toneCurve_;
    void buildToneCurve();

    // scRGB value * 16, clamped to 255 - so one byte covers 0 .. 16.0 in
    // sixteenths, which is the range that matters
    std::vector<unsigned char> rawScale_;
    mutable std::vector<long long> rawHistogram_;
};

} // namespace SCMiner
