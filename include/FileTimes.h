// A file's time on disk as system time: the one place that knows how each
// standard library gets from its file clock to the system's - and the count
// of its own the marks of what was read are kept in (markSeconds).
#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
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

// A file's time on disk in Unix seconds; 0 when it cannot be read. Not the
// count of the marks of what was read: see markSeconds.
inline long long writtenAt(const std::filesystem::path& file) {
    std::error_code ec;
    const auto written = std::filesystem::last_write_time(file, ec);
    if (ec) return 0;
    return (long long)std::chrono::duration_cast<std::chrono::seconds>(systemTimeOf(written).time_since_epoch())
        .count();
}

// A file's time on disk as the marks of what was read keep it ("the older
// logs are read up to here": the blueprint library's history, the plugins'
// .logs); 0 when it cannot be read. Under Windows the file clock's own count
// from 1601, not Unix seconds, on purpose: the marks stored so far are in that
// count, and another would have every older log read again. Under Linux Unix
// seconds, because GCC's file clock counts from 2174 and puts every file
// below 0.
inline std::int64_t markSeconds(const std::filesystem::path& file) {
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(file, ec);
    if (ec) return 0;
#ifdef _WIN32
    return std::chrono::duration_cast<std::chrono::seconds>(t.time_since_epoch()).count();
#else
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::file_clock::to_sys(t).time_since_epoch())
        .count();
#endif
}

// A file's size and time as one text, which tells one version of it from
// another; "" where there is none
inline std::string versionOf(const std::filesystem::path& file) {
    std::error_code noSize, noTime;
    const auto size = std::filesystem::file_size(file, noSize);
    const auto time = std::filesystem::last_write_time(file, noTime);
    if (noSize || noTime) return std::string();
    return std::to_string(size) + " " + std::to_string((long long)time.time_since_epoch().count());
}

}  // namespace FileTimes
}  // namespace SCMiner
