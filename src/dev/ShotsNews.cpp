// Shots of the news window: its pages, the thank-you page and every page of
// the tour.
#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "DevSwitch.h"
#include "AppPaths.h"
#include "MinerGUI.h"
#include "SignatureAnalyzer.h"
#include "MiningHardware.h"
#include "RefineryData.h"
#include "CraftingData.h"
#include "UexPrices.h"
#include "UexMarket.h"
#include "WhereToBuy.h"
#include "Datarunner.h"
#include "TextLineReader.h"
#include "PluginHost.h"
#include "GameFiles.h"
#include "resource.h"
#include <ctime>
#include <memory>

#include <Windows.h>
#include <opencv2/opencv.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <dwmapi.h>
#include "ShotRun.h"

namespace SCMiner::dev_detail {

void ShotRun::shootNews() {
    // The news window, painted straight into the bitmap like the other
    // windows of its own: its 2.5 page, then the 2.0 page behind the tab
    gui.showNewsForShot();
    pump();
    if (gui.newsHandle()) shoot(gui.newsHandle(), "news.png", true);
    gui.newsPageForShot(1);
    pump();
    if (gui.newsHandle()) shoot(gui.newsHandle(), "news_2_0.png", true);
    gui.hideNewsForShot();
    pump();
    // ...and 2.6.7's thank-you: the same window, one page of its own
    gui.showThanksForShot();
    pump();
    if (gui.newsHandle()) shoot(gui.newsHandle(), "news_thanks.png", true);
    gui.hideNewsForShot();
    pump();
    // ...and 3.0's tour: the same window, every page of it
    gui.showTourForShot();
    for (int page = 0; page < SCMiner::MinerGUI::TOUR_PAGES; page++) {
        gui.tourPageForShot(page);
        pump();
        if (gui.newsHandle()) shoot(gui.newsHandle(), "tour_" + std::to_string(page + 1) + ".png", true);
    }
    gui.hideNewsForShot();
    pump();
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
