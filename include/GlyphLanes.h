// Many dot products at once: one row of figures against every template of a set, eight templates side by side.
//
// A lane is one template's sum, added up in doubles in the order the plain loop adds it up, so every result is the
// plain loop's to the last bit. SSE2, which every 64-bit PC has. The signature reader compares each digit it cuts with
// 310 templates and more, and each pin strip with 66 of them at 25 places: one template at a time that was 44 of the
// 102 ms a scan took (48 mining scans, 24 Dec 2026).
#pragma once

#include <cstddef>
#include <vector>

namespace SCMiner {

class GlyphLanes {
public:
    // One more template; all of a set are of one length
    void add(const std::vector<float>& values);
    void clear();
    int count() const { return count_; }
    int length() const { return length_; }

    // sums[k] = the sum over i of probe[i] times template k's value i; `sums` holds count() of them
    void dots(const float* probe, double* sums) const;
    // The same against a window of `rows` x `cols` in a picture whose rows begin `step` floats apart: each row's
    // products are added up for themselves, then the rows' sums
    void windowDots(const float* window, size_t step, int rows, int cols, double* sums) const;

private:
    static constexpr int LANES = 8;
    // The eight templates that begin with number `first`, eight values a place
    const float* eightFrom(int first) const { return values_.data() + static_cast<size_t>(first) * length_; }

    std::vector<float> values_;
    int count_ = 0, length_ = 0;
};

}  // namespace SCMiner
