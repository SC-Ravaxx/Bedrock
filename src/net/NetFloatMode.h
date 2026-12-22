// The float settings the engine works under, whatever the thread it is on was set to: round to nearest, and a number
// too small for an ordinary float counts as zero, going in and coming out (OpenCV's dnn module sets the same for its
// forward pass). With them an answer depends on the bytes alone - not on a thread's settings - and no loop crawls
// through denormal numbers, which these nets' weights hold by the thousand. Taken for a load, for a pass and for
// every stripe of a loop on OpenCV's thread pool; given back at the end of each.
// Not for a fast table's file: it is inline code (NetKernels.h says why such a file takes none).
#pragma once

#include <xmmintrin.h>

namespace SCMiner {
namespace net {

class FloatMode {
public:
    FloatMode() : before_(_mm_getcsr()) { _mm_setcsr(ROUND_NEAREST_TINY_IS_ZERO); }
    ~FloatMode() { _mm_setcsr(before_); }
    FloatMode(const FloatMode&) = delete;
    FloatMode& operator=(const FloatMode&) = delete;

private:
    // MXCSR: every exception masked (0x1F80), flush to zero (0x8000), denormals are zero (0x0040)
    enum : unsigned { ROUND_NEAREST_TINY_IS_ZERO = 0x9FC0 };
    unsigned before_;
};

}  // namespace net
}  // namespace SCMiner
