// The marker label's diary file and the rectangle text both window threads
// write (MarkerLabelFiles.h) - moved out of MarkerLabelWindow.cpp unchanged.
#include "MarkerLabelFiles.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include "AppPaths.h"

namespace SCMiner {
namespace MarkerLabelFiles {

std::string rectText(const cv::Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.width) + "x" +
           std::to_string(r.height);
}

#ifdef BEDROCK_DEV_TOOLS
void writeDiary(const std::string& line) {
    static bool begun = false;
    std::error_code ec;
    const std::filesystem::path folder = AppPaths::data() / "debug";
    std::filesystem::create_directories(folder, ec);
    std::ofstream out(folder / "marker_label.txt", begun ? std::ios::app : std::ios::trunc);
    if (!out) return;
    if (!begun) {
        begun = true;
        out << "The marker label's diary: a line each time its state changes (dev builds only)\n";
    }
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char stamp[32];
    std::snprintf(stamp, sizeof(stamp), "%02d:%02d:%02d.%03d", local.tm_hour, local.tm_min, local.tm_sec,
                  static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch())
                                       .count() % 1000));
    out << stamp << " " << line << "\n";
}

std::string writeDiaryPictures(int n, const cv::Mat& seen, const cv::Mat& plate, const cv::Rect& ink) {
    std::error_code ec;
    const std::filesystem::path folder = AppPaths::data() / "debug" / "marker_label";
    std::filesystem::create_directories(folder, ec);
    const std::string k = std::to_string(n % DIARY_PICTURES);
    cv::Mat big;
    cv::resize(plate, big, cv::Size(), 3.0, 3.0, cv::INTER_NEAREST);
    cv::rectangle(big, cv::Rect(ink.x * 3, ink.y * 3, ink.width * 3, ink.height * 3), cv::Scalar(0, 255, 0), 1);
    const bool done = cv::imwrite((folder / ("seen_" + k + ".png")).string(), seen) &&
                      cv::imwrite((folder / ("plate_" + k + ".png")).string(), big);
    return done ? "debug/marker_label/seen_" + k + ".png, plate_" + k + ".png" : "pictures not written";
}
#endif

}  // namespace MarkerLabelFiles
}  // namespace SCMiner
