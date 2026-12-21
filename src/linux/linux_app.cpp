// bedrock - the app on Linux.
//
// The same Application the Windows build runs, on the Win32 shim (see
// include/Win32Shim.h and docs/linux-port.md): the window, the scan, the log
// reader, the updater's check. Reading the game's picture goes through
// LinuxCapture, which ScreenCapture stands in front of on this platform.
//
//   bedrock                    the window
//   bedrock --console          the console mode, no window
//   bedrock --screenshot <dir> every window photographed into <dir>, then quit
//   bedrock --selftest         the program's checks on itself
#include "AppPaths.h"
#include "Application.h"
#include "DevShots.h"
#include "DevSwitch.h"
#include "EmbeddedData.h"
#include "LinuxDesktop.h"
#include "LinuxWindows.h"
#include "SelfTest.h"
#include "Win32Shim.h"

#include <QApplication>
#include <QImage>

#include <clocale>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <unistd.h>
#include <xcb/xcb.h>

namespace {

// Whether an X server answers on DISPLAY - XWayland, on a Wayland desktop that
// starts it when the first X11 program connects. Qt gives up the whole
// program when its platform plugin cannot connect, so xcb is asked for only
// once this has.
bool xServerAnswers() {
    xcb_connection_t* c = xcb_connect(nullptr, nullptr);
    const bool ok = c && !xcb_connection_has_error(c);
    if (c) xcb_disconnect(c);
    return ok;
}

}  // namespace

int main(int argc, char** argv) {
    // Bedrock's windows speak X11 on a Wayland desktop too, through XWayland:
    // only there can the overlay stand where it was put and over a full-screen
    // game (LinuxWindows.h)
    const char* bedrockPlatform = std::getenv("BEDROCK_QT_PLATFORM");
    const char* qtPlatform = std::getenv("QT_QPA_PLATFORM");
    const char* wayland = std::getenv("WAYLAND_DISPLAY");
    std::string asked = SCMiner::LinuxWindows::qtPlatform(bedrockPlatform, qtPlatform, wayland, std::getenv("DISPLAY"));
    const bool ownChoice = SCMiner::LinuxWindows::ownChoice(bedrockPlatform, qtPlatform);
    if (!asked.empty() && ownChoice && !xServerAnswers()) asked.clear();
    if (!asked.empty()) setenv("QT_QPA_PLATFORM", asked.c_str(), 1);
    if (SCMiner::LinuxWindows::withoutXInput2(asked, wayland)) setenv("QT_XCB_NO_XI2", "1", 0);

    QApplication app(argc, argv);
    QApplication::setApplicationName("Bedrock");
    SCMiner::LinuxWindows::setNote(SCMiner::LinuxWindows::describe(QGuiApplication::platformName().toStdString(),
                                                                   asked, ownChoice, wayland && *wayland));
    std::cout << "[windows] " << SCMiner::LinuxWindows::note() << std::endl;
    // Qt sets the C library's locale from the environment on Unix, and with
    // it the decimal comma of a German or French system: atof("64.16") is 64
    // there, and every figure Bedrock reads, writes or parses (the panel's
    // instability and SCU, a crafted laser's per cent in loadout.txt, a
    // trade's amount) would lose what stands after its point. The numbers are
    // the C locale's; Qt's own formatting goes by QLocale and is not touched.
    std::setlocale(LC_NUMERIC, "C");

    // The working directory is the program's own folder, as on Windows, so
    // that tessdata/ and glyphs/ beside the binary are found by their
    // relative names
    {
        std::error_code ec;
        const std::filesystem::path self = std::filesystem::read_symlink("/proc/self/exe", ec);
        if (!ec && !self.empty()) std::filesystem::current_path(self.parent_path(), ec);
    }
    SCMiner::AppPaths::migrateFromProgramFolder();

    // The faces the layout was measured in, out of the program itself
    bedrock_shim::registerFonts();

    // The icon the exe carries as a resource on Windows
    {
        const unsigned char* data = nullptr;
        size_t size = 0;
        if (SCMiner::embeddedResource("APPICON", &data, &size)) {
            QImage icon;
            if (icon.loadFromData(data, (int)size)) bedrock_shim::setApplicationIcon(icon);
        }
    }

    bool console = false;
    bool selfTest = false;
    std::string shots;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--console") == 0) console = true;
        else if (std::strcmp(argv[i], "--selftest") == 0 || std::strcmp(argv[i], "--test") == 0) selfTest = true;
        else if (std::strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) shots = argv[++i];
        else if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            std::cout << "bedrock [--console] [--selftest] [--screenshot <dir>]" << std::endl;
            return 0;
        }
    }
    if (!shots.empty()) return runScreenshots(shots);
    if (selfTest) return runSelfTest();

    // A game on the Wayland desktop itself is read through the desktop's
    // screen-cast portal; the desktop's restore token stays with the
    // player's data. Once the desktop shares the game, the system-wide keys
    // go through it too: no X11 grab reaches a Wayland window.
    SCMiner::ScreenCapture::allowPortal(SCMiner::AppPaths::data() / "portal_token.txt",
                                        [] { bedrock_shim::startHotkeyPortal(); });
    // BEDROCK_HOTKEY_PORTAL=1: the keys through the portal at once, for a
    // test without a shared window (dev builds)
    if (const char* now = DEV_ENV("BEDROCK_HOTKEY_PORTAL"); now && *now == '1') bedrock_shim::startHotkeyPortal();
    // ...and where the player shares a whole monitor, Bedrock's own windows
    // on it are blacked out of the picture (LinuxDesktop.h)
    SCMiner::LinuxDesktop::install();

    SCMiner::Application bedrock;
    if (!bedrock.initialize()) {
        std::cerr << "Initialization failed." << std::endl;
        return 1;
    }
    if (console) bedrock.run();
    else bedrock.runWithGUI(nullptr);
    return 0;
}
