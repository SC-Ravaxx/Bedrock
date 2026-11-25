// A file's time on disk as system time: the one place that knows how each
// standard library gets from its file clock to the system's. Not here: the
// marks of what was read, which BlueprintLibrary and PluginHost keep in a
// count of their own (see writtenAt).
#pragma once

#include <chrono>
#include <filesystem>
#include <system_error>

namespace SCMiner {
namespace FileTimes {

// A file time as system time. The file clock's own count is not Unix time:
// MSVC's runs from 1601, GCC's from 2174.
inline std::chrono::system_clock::time_point systemTimeOf(std::filesystem::file_time_type written) {
#ifdef _WIN32
    const auto system = std::chrono::clock_cast<std::chrono::system_clock>(written);
#else
    // clock_cast is GCC 13's; the Linux package is built with GCC 11, whose
    // file_clock knows the way to system time itself
    const auto system = std::chrono::file_clock::to_sys(written);
#endif
    return std::chrono::time_point_cast<std::chrono::system_clock::duration>(system);
}

// A file's time on disk in Unix seconds; 0 when it cannot be read.
// BlueprintLibrary's and PluginHost's writeTime are not this, on purpose:
// under Windows they give the file clock's count from 1601, because the
// marks already stored ("the logs are read up to here") are in that count.
inline long long writtenAt(const std::filesystem::path& file) {
    std::error_code ec;
    const auto written = std::filesystem::last_write_time(file, ec);
    if (ec) return 0;
    return (long long)std::chrono::duration_cast<std::chrono::seconds>(systemTimeOf(written).time_since_epoch())
        .count();
}

}  // namespace FileTimes
}  // namespace SCMiner
