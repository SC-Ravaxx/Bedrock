// The self-test of the app's own shared helpers (src/app, app_detail): the
// small rules more than one of its files goes by, each pinned with the cases
// where the copies it replaced differed. Not the services themselves - those
// are checked through what they read and write, in the other files here.
#include "SelfTestSupport.h"
#include "../app/AppInternal.h"

namespace selftest_detail {

void checkAppServices(bool& allPassed) {
    namespace App = SCMiner::app_detail;
    // ---- local time as text: one timeStamp for now and for a given moment ----
    {
        std::tm local{};
        local.tm_year = 2026 - 1900;
        local.tm_mon = 10;
        local.tm_mday = 26;
        local.tm_hour = 7;
        local.tm_min = 5;
        local.tm_sec = 9;
        local.tm_isdst = -1;
        const std::time_t when = std::mktime(&local);
        // the scan log's and the console's clock, a keep_ folder's name,
        // rock_scans.csv's moment, a Datarunner note's minute
        allPassed &= check(App::timeStamp("%H:%M:%S", when) == "07:05:09" &&
                               App::timeStamp("%Y%m%d_%H%M%S", when) == "20261126_070509" &&
                               App::timeStamp("%Y-%m-%d %H:%M:%S", when) == "2026-11-26 07:05:09" &&
                               App::timeStamp("%H:%M", when) == "07:05" && App::timeStamp("", when).empty() &&
                               App::timeStamp("%Y").size() == 4,
                           "App: timeStamp writes the moment it is given in local time, in the format asked, "
                           "and now where it is given none");
    }
    // ---- a screen rectangle as the capture takes it ----
    {
        const SCMiner::CaptureRegion left = App::regionOf(cv::Rect(-2560, -40, 1920, 1080));
        allPassed &= check(left.x == -2560 && left.y == -40 && left.width == 1920 && left.height == 1080,
                           "App: regionOf hands the capture a screen rectangle as it is, left of and above the "
                           "primary monitor too");
    }
    // ---- another rock by its mass: a quarter off the held one ----
    {
        using SCMiner::RockScans::massFarOff;
        allPassed &= check(!massFarOff(1000, 1250) && massFarOff(1000, 1251) && !massFarOff(1000, 750) &&
                               massFarOff(1000, 749) && !massFarOff(1000, 1000) && !massFarOff(0, 0) &&
                               massFarOff(4000, 2999) && !massFarOff(4000, 3000),
                           "App: a mass more than a quarter off the held one is another rock, a quarter "
                           "exactly is not - measured from the held mass, either way");
    }
}

}  // namespace selftest_detail
