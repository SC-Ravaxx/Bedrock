// The self-test's shared helpers (SelfTestSupport.h): check(), which prints one
// check's line, testPicture(), a picture beside the build or out of the exe, and
// what the areas set up and put back around their checks. No checks of their own.
#include "SelfTestSupport.h"

namespace selftest_detail {

bool check(bool condition, const std::string& label) {
    std::cout << (condition ? "  [PASS] " : "  [FAIL] ") << label << std::endl;
    return condition;
}

// A test picture: beside the build where there is one, out of the exe where
// not. A release folder has no tests/ beside it, and the checks that read
// these pictures must run there too: that folder is what a player gets.
cv::Mat besideBuild(const std::string& underTests) {
    for (const char* up : {"", "../", "../../", "../../../"}) {
        // asked first: imread says so loudly about every file that is not there
        const std::string path = std::string(up) + "tests/" + underTests;
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) continue;
        cv::Mat beside = cv::imread(path, cv::IMREAD_COLOR);
        if (!beside.empty()) return beside;
    }
    return cv::Mat();
}

cv::Mat testPicture(const std::string& underTests, const wchar_t* resource) {
    cv::Mat beside = besideBuild(underTests);
    if (!beside.empty()) return beside;
    // ...and out of the program itself otherwise, on both platforms alike
    const unsigned char* bytes = nullptr;
    size_t size = 0;
    std::string name;
    for (const wchar_t* c = resource; *c; c++) name += (char)*c;   // the names are plain ASCII
    if (!SCMiner::embeddedResource(name, &bytes, &size) || !bytes || size == 0) return cv::Mat();
    return cv::imdecode(cv::Mat(1, (int)size, CV_8UC1, const_cast<unsigned char*>(bytes)), cv::IMREAD_COLOR);
}

cv::Mat onBlackScreen(const cv::Mat& cut, int x, int y, cv::Size screen) {
    cv::Mat black(screen, CV_8UC3, cv::Scalar(0, 0, 0));
    if (!cut.empty()) cut.copyTo(black(cv::Rect(x, y, cut.cols, cut.rows)));
    return black;
}

const SCMiner::MiningLaser* laserNamed(const char* name) {
    for (int i = 0; i < SCMiner::MINING_LASER_COUNT; i++) {
        if (std::string(SCMiner::MINING_LASERS[i].name) == name) return &SCMiner::MINING_LASERS[i];
    }
    return nullptr;
}

const SCMiner::MiningModule* moduleNamed(const char* name) {
    for (int i = 0; i < SCMiner::MINING_MODULE_COUNT; i++) {
        if (std::string(SCMiner::MINING_MODULES[i].name) == name) return &SCMiner::MINING_MODULES[i];
    }
    return nullptr;
}

int blueprintRow(const char* name) {
    for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
        if (std::string_view(SCMiner::CRAFT_BLUEPRINTS[b].name) == name) return b;
    }
    return -1;
}

std::string notInTables(std::initializer_list<const char*> ids) {
    std::string missing;
    for (const char* id : ids) {
        if (SCMiner::laserById(id) || SCMiner::moduleById(id) || SCMiner::gadgetById(id) || SCMiner::shipById(id)) {
            continue;
        }
        missing += (missing.empty() ? "" : ", ") + std::string(id);
    }
    return missing;
}

namespace gamelog {

std::string at(const char* day, const char* time) {
    return std::string("<") + day + "T" + time + ".000Z> ";
}

std::string receivedBlueprint(const char* name) {
    return std::string("[Notice] <SHUDEvent_OnNotification> Added notification \"Received Blueprint: ") + name +
           ": \" [3] to queue. New queue size: 1";
}

std::string objectiveMarker(const std::string& mission, const std::string& generator, const std::string& contract,
                            const char* definitionId, const char* tail) {
    return "[Notice] <CLocalMissionPhaseMarker::CreateMarker> Creating objective marker: missionId [" + mission +
           "], generator name [" + generator + "], contract [" + contract + "], contractDefinitionId[" +
           definitionId + "], " + tail;
}

std::string contractNote(const char* kind, const std::string& title, const std::string& mission) {
    return std::string("[Notice] <SHUDEvent_OnNotification> Added notification \"Contract ") + kind + ":  " + title +
           ": \" [3] to queue. New queue size: 1, MissionId: [" + mission +
           "], ObjectiveId: [] [Team_CoreGameplayFeatures][Missions][Comms]";
}

void feed(SCMiner::GameState& state, const std::string& line) {
    SCMiner::GameState::Event event;
    if (SCMiner::GameState::parse(line, &event)) state.apply(event);
}

}  // namespace gamelog

void writeFile(const std::filesystem::path& file, const std::string& bytes) {
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), (std::streamsize)bytes.size());
}

std::string readFile(const std::filesystem::path& file) {
    // a folder opens as a file on Linux and throws at the first read
    std::error_code ec;
    if (std::filesystem::is_directory(file, ec)) return std::string();
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

namespace {
const std::string TEMP_PREFIX = "bedrock_selftest_";
}

std::filesystem::path tempFolderBase(const std::filesystem::path& temp, const std::error_code& error) {
    if (!error && !temp.empty()) return temp;
    std::error_code ec;
    return std::filesystem::absolute(TEMP_PREFIX + "tmp", ec);
}

long long localSeconds(int year, int month, int day, int hour, int minute, int second) {
    std::tm t{};
    t.tm_year = year - 1900;
    t.tm_mon = month - 1;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_min = minute;
    t.tm_sec = second;
    t.tm_isdst = -1;
    return (long long)std::mktime(&t);
}

int readBackConfig(const std::filesystem::path& file, const std::vector<std::string>& lines,
                   const std::function<bool(const std::string&, bool&)>& read, bool& on) {
    {
        std::ofstream out(file, std::ios::trunc);
        for (const std::string& line : lines) out << line << std::endl;
    }
    int taken = 0;
    std::ifstream in(file);
    for (std::string line; std::getline(in, line);) taken += read(line, on) ? 1 : 0;
    return taken;
}

TwoChannels twoChannels(const std::filesystem::path& root) {
    const std::filesystem::path live = root / "LIVE", ptu = root / "PTU";
    std::error_code ec;
    std::filesystem::create_directories(live / "Bin64", ec);
    std::filesystem::create_directories(ptu / "Bin64", ec);
    const TwoChannels made{live / "Game.log", ptu / "Game.log", live / "Bin64" / "StarCitizen.exe",
                           ptu / "Bin64" / "StarCitizen.exe"};
    writeFile(made.liveLog, "<LIVE>\n");
    writeFile(made.ptuLog, "<PTU>\n");
    return made;
}

TempFolder::TempFolder(const std::string& name) {
    std::error_code ec;
    const std::filesystem::path temp = std::filesystem::temp_directory_path(ec);
    path_ = tempFolderBase(temp, ec) / (name.rfind(TEMP_PREFIX, 0) == 0 ? name : TEMP_PREFIX + name);
    std::filesystem::remove_all(path_, ec);
}

const std::filesystem::path& TempFolder::made() const {
    std::error_code ec;
    std::filesystem::create_directories(path_, ec);
    return path_;
}

TempFolder::~TempFolder() {
    std::error_code ec;
    std::filesystem::remove_all(path_, ec);
}

PanelSwitches::PanelSwitches() : hyun_(SCMiner::panelHyun()), toneMapped_(SCMiner::panelToneMapped()) {}

PanelSwitches::~PanelSwitches() {
    SCMiner::setPanelHyun(hyun_);
    SCMiner::setPanelToneMapped(toneMapped_);
}

DataFolder::DataFolder(const std::filesystem::path& folder) { SCMiner::AppPaths::useDataFolder(folder); }

DataFolder::~DataFolder() { SCMiner::AppPaths::useDataFolder({}); }

FitsGeneration::FitsGeneration(int generation) : before_(SCMiner::fitsGeneration()) {
    SCMiner::setFitsGeneration(generation);
}

FitsGeneration::~FitsGeneration() { SCMiner::setFitsGeneration(before_); }

#ifdef _WIN32
GdiplusRun::GdiplusRun() {
    Gdiplus::GdiplusStartupInput input;
    started = Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok;
}

GdiplusRun::~GdiplusRun() {
    if (started) Gdiplus::GdiplusShutdown(token);
}
#endif

}  // namespace selftest_detail
