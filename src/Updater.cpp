#include "Updater.h"

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <QByteArray>
#include <QCryptographicHash>
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <vector>

#include "AppPaths.h"
#include "resource.h"

#ifdef _WIN32
#pragma comment(lib, "bcrypt.lib")
#endif

namespace SCMiner {
namespace {

using https_detail::fetch;
using https_detail::trim;
#ifdef _WIN32
using https_detail::wide;
#endif

// A URL's host, in lower case: "the-forsaken.org" of
// "https://the-forsaken.org/bedrock/bedrock-latest.txt"
std::string hostOf(const std::string& url) {
    const size_t scheme = url.find("://");
    if (scheme == std::string::npos) return "";
    const size_t from = scheme + 3, to = url.find_first_of("/:?#", from);
    std::string host = url.substr(from, to == std::string::npos ? std::string::npos : to - from);
    for (char& c : host) c = (char)std::tolower((unsigned char)c);
    return host;
}

#ifdef _WIN32
std::string sha256Of(const std::string& bytes) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return {};
    unsigned char digest[32] = {};
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::string out;
    if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
        if (BCryptHashData(hash, (PUCHAR)bytes.data(), (ULONG)bytes.size(), 0) == 0 &&
            BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0) {
            char hex[65] = {};
            for (int i = 0; i < 32; i++) std::snprintf(hex + i * 2, 3, "%02x", digest[i]);
            out.assign(hex, 64);
        }
        BCryptDestroyHash(hash);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    return out;
}

#else  // Linux: on QCryptographicHash

std::string sha256Of(const std::string& bytes) {
    const QByteArray digest = QCryptographicHash::hash(
        QByteArray::fromRawData(bytes.data(), (qsizetype)bytes.size()), QCryptographicHash::Sha256);
    return digest.toHex().toStdString();
}

#endif  // _WIN32

std::vector<int> partsOf(const std::string& version) {
    std::vector<int> out;
    std::string digits;
    for (char c : version + ".") {
        if (c >= '0' && c <= '9') {
            digits += c;
        } else if (c == '.') {
            out.push_back(digits.empty() ? 0 : std::atoi(digits.c_str()));
            digits.clear();
        } else {
            break;      // "4.9.0-beta" compares as 4.9.0
        }
    }
    return out;
}

}  // namespace

bool Updater::isNewer(const std::string& candidate, const std::string& current) {
    const std::vector<int> a = partsOf(candidate), b = partsOf(current);
    for (size_t i = 0; i < (std::max)(a.size(), b.size()); i++) {
        const int x = i < a.size() ? a[i] : 0;
        const int y = i < b.size() ? b[i] : 0;
        if (x != y) return x > y;
    }
    return false;
}

bool Updater::parseManifest(const std::string& text, Release& out) {
    out = Release{};
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        const std::string clean = trim(line);
        if (clean.empty() || clean[0] == '#') continue;
        const size_t eq = clean.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(clean.substr(0, eq));
        const std::string value = trim(clean.substr(eq + 1));
        if (key == "version") out.version = value;
        else if (key == "notes") out.notes = value;
#ifdef _WIN32
        else if (key == "url") out.url = value;
        else if (key == "sha256") out.sha256 = value;
#else
        // The Linux package has keys of its own in the same file; the Windows
        // build never sees them and this build never sees the zip's
        else if (key == "url_linux") out.url = value;
        else if (key == "sha256_linux") out.sha256 = value;
#endif
    }
    if (out.version.empty() || partsOf(out.version).empty()) return false;
    if (out.url.rfind("https://", 0) != 0) return false;
    // No hash, no update: it is the only thing standing between a truncated
    // download and an unpacked one.
    if (out.sha256.size() != 64) return false;
    for (char c : out.sha256) {
        if (!isxdigit((unsigned char)c)) return false;
    }
    return true;
}

Updater::~Updater() {
    join();
}

void Updater::join() {
    if (worker_.joinable()) worker_.join();
}

void Updater::configure(const std::string& manifestUrl, bool enabled) {
    url_ = manifestUrl;
    // A build nobody has pointed anywhere yet must not go looking. The
    // placeholder in resource.h says OWNER/REPO and is not a real address.
    enabled_ = enabled && url_.rfind("https://", 0) == 0 &&
               url_.find("OWNER/REPO") == std::string::npos;
}

bool Updater::validInstallId(const std::string& id) {
    if (id.size() != 32) return false;
    for (char c : id) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

std::string Updater::installId(const std::string& file) {
    {
        std::ifstream in(file);
        std::string kept;
        if (in && std::getline(in, kept)) {
            while (!kept.empty() && (kept.back() == '\r' || kept.back() == ' ')) kept.pop_back();
            if (validInstallId(kept)) return kept;
        }
    }
    // random_device is the system's own source on both: rand_s on Windows,
    // /dev/urandom on Linux
    std::random_device random;
    static const char* const HEX = "0123456789abcdef";
    std::string id;
    for (int word = 0; word < 4; word++) {
        const unsigned int value = random();
        for (int nibble = 0; nibble < 8; nibble++) id += HEX[(value >> (nibble * 4)) & 15];
    }
    std::ofstream out(file, std::ios::trunc);
    out << id << "\n";
    return out ? id : std::string();
}

std::vector<std::string> Updater::installHeader(const std::string& id) {
    if (id.empty()) return {};
    return {"X-Bedrock-Install: " + id};
}

std::vector<std::string> Updater::installHeader() const { return installHeader(installId_); }

Updater::Release Updater::latest() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return latest_;
}

std::string Updater::couldNotSay() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return error_;
}

void Updater::setError(const std::string& why) {
    std::lock_guard<std::mutex> lock(mutex_);
    error_ = why;
}

void Updater::checkInBackground() {
    if (!enabled_ || state_ == State::Checking || state_ == State::Downloading) return;
    join();
    state_ = State::Checking;
    worker_ = std::thread([this] {
        std::string body, why;
        if (!fetch(url_, body, why, nullptr, 256 * 1024, installHeader())) {
            setError(why);
            state_ = State::Failed;
            return;
        }
        Release found;
        if (!parseManifest(body, found)) {
            setError("Invalid version file");
            state_ = State::Failed;
            return;
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            latest_ = found;
        }
        state_ = isNewer(found.version, BEDROCK_VERSION) ? State::Available : State::UpToDate;
    });
}

void Updater::downloadInBackground() {
    if (state_ != State::Available) return;
    join();
    percent_ = 0;
    state_ = State::Downloading;
    worker_ = std::thread([this] {
        const Release release = latest();
        std::string body, why;
        // the install's number only where the update lies beside the
        // version file - not to GitHub or wherever else url= points
        const bool beside = hostOf(release.url) == hostOf(url_);
        if (!fetch(release.url, body, why, &percent_, 64ll * 1024 * 1024,
                   beside ? installHeader() : std::vector<std::string>())) {
            setError(why);
            state_ = State::Failed;
            return;
        }
        std::string digest = sha256Of(body);
        std::transform(digest.begin(), digest.end(), digest.begin(), ::tolower);
        std::string want = release.sha256;
        std::transform(want.begin(), want.end(), want.begin(), ::tolower);
        if (digest.empty() || digest != want) {
            // Not unpacked, not kept: what arrived is not what was promised
            setError("Checksum mismatch - Nothing was unpacked");
            state_ = State::Failed;
            return;
        }
        std::error_code ec;
        const std::filesystem::path folder = AppPaths::data() / "update";
        std::filesystem::create_directories(folder, ec);
#ifdef _WIN32
        const std::filesystem::path zip = folder / ("Bedrock_" + release.version + ".zip");
#else
        const std::filesystem::path zip = folder / ("Bedrock-" + release.version + "-x86_64.AppImage");
#endif
        std::ofstream out(zip, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            setError("Cannot write to " + folder.string());
            state_ = State::Failed;
            return;
        }
        out.write(body.data(), (std::streamsize)body.size());
        out.close();
        zipPath_ = zip.string();
        state_ = State::Ready;
    });
}

// Windows' own tools by their full path. A tasklist, find, ping, xcopy or
// powershell that comes earlier on the PATH is another program - Git's Unix
// tools put a find there that never finds the pid, and the copying would
// begin while Bedrock is still running. Only the builtins of cmd itself
// (set, if, for, mkdir, rmdir, del, start) go by name.
std::string Updater::applyScript(const std::string& program, const std::string& zip,
                                 const std::string& staging, unsigned long pid) {
    const std::string id = std::to_string(pid);
    std::string s;
    s += "@echo off\r\n";
    s += "setlocal\r\n";
    s += "set \"PROG=" + program + "\"\r\n";
    s += "set \"ZIP=" + zip + "\"\r\n";
    s += "set \"STAGE=" + staging + "\"\r\n";
    s += ":: Windows' own tools, whatever else the PATH holds\r\n";
    s += "set \"SYS=%SystemRoot%\\System32\"\r\n";
    s += ":: wait for Bedrock to close - it cannot overwrite itself\r\n";
    s += "set /a tries=0\r\n";
    s += ":wait\r\n";
    s += "\"%SYS%\\tasklist.exe\" /fi \"PID eq " + id + "\" | \"%SYS%\\find.exe\" \"" + id +
         "\" >nul || goto gone\r\n";
    s += "\"%SYS%\\ping.exe\" -n 2 127.0.0.1 >nul\r\n";
    s += "set /a tries+=1\r\n";
    s += "if %tries% lss 30 goto wait\r\n";
    s += "echo Bedrock is still running - nothing was changed.\r\n";
    s += "exit /b 1\r\n";
    s += ":gone\r\n";
    s += "mkdir \"%STAGE%\" 2>nul\r\n";
    s += ":: NOT tar: the one that ships with Windows takes C:... for a remote\r\n";
    s += ":: host name, and this build of it will not read a zip at all.\r\n";
    s += ":: Expand-Archive is on every Windows 10 and later.\r\n";
    s += "\"%SYS%\\WindowsPowerShell\\v1.0\\powershell.exe\" -NoProfile -ExecutionPolicy Bypass -Command "
         "\"Expand-Archive -LiteralPath '%ZIP%' -DestinationPath '%STAGE%' -Force\" || "
         "(echo could not unpack & exit /b 1)\r\n";
    s += ":: a hand-out zip holds one folder; step into it when it does\r\n";
    s += "for /d %%D in (\"%STAGE%\\*\") do if exist \"%%D\\Bedrock.exe\" set \"STAGE=%%D\"\r\n";
    s += "if not exist \"%STAGE%\\Bedrock.exe\" (echo no Bedrock.exe in the package & exit /b 1)\r\n";
    s += "\"%SYS%\\xcopy.exe\" \"%STAGE%\\*\" \"%PROG%\\\" /e /y /i >nul || (echo could not copy & exit /b 1)\r\n";
    s += "rmdir /s /q \"%STAGE%\" 2>nul\r\n";
    s += "del /q \"%ZIP%\" 2>nul\r\n";
    s += "start \"\" \"%PROG%\\Bedrock.exe\"\r\n";
    return s;
}

#ifndef _WIN32
// The hand-over on Linux: the AppImage is one file, and a running one may
// be written over - the kernel keeps the old inode for us. The new one is
// put beside it, made executable, moved into place, and started; only then
// does this one quit. Run from a plain binary rather than an AppImage
// ($APPIMAGE unset) there is nothing to replace, and the download is kept.
bool Updater::apply() {
    if (state_ != State::Ready || zipPath_.empty()) return false;
    join();
    const char* self = std::getenv("APPIMAGE");
    if (!self || !*self) {
        setError("Not running as an AppImage - New package saved to " + zipPath_);
        return false;
    }
    std::error_code ec;
    const std::filesystem::path target(self);
    const std::filesystem::path fresh = target.parent_path() / (target.filename().string() + ".new");
    std::filesystem::copy_file(zipPath_, fresh, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        setError("Cannot write next to " + target.string() + ": " + ec.message());
        return false;
    }
    std::filesystem::permissions(fresh, std::filesystem::perms::owner_exec | std::filesystem::perms::group_exec |
                                            std::filesystem::perms::others_exec,
                                 std::filesystem::perm_options::add, ec);
    std::filesystem::rename(fresh, target, ec);
    if (ec) {
        setError("Cannot replace " + target.string() + ": " + ec.message());
        std::filesystem::remove(fresh, ec);
        return false;
    }
    std::filesystem::remove(zipPath_, ec);
    // The new one, detached, so it outlives this process
    const std::string command = "nohup \"" + target.string() + "\" >/dev/null 2>&1 &";
    if (std::system(command.c_str()) != 0) {
        setError("New version did not start - Installed at " + target.string());
        return false;
    }
    return true;
}
#else
bool Updater::apply() {
    if (state_ != State::Ready || zipPath_.empty()) return false;
    join();
    std::error_code ec;
    const std::filesystem::path folder = AppPaths::data() / "update";
    const std::filesystem::path script = folder / "apply.cmd";
    const std::filesystem::path staging = folder / "staging";
    std::filesystem::remove_all(staging, ec);

    // The script, not the app, does the replacing: Windows will not let a
    // running exe be written over, so this waits for us to be gone first.
    // It only ever touches the PROGRAM folder - the player's things are
    // somewhere else entirely, which is the whole reason this is safe.
    std::ofstream out(script, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    out << applyScript(AppPaths::program().string(), zipPath_, staging.string(), GetCurrentProcessId());
    out.close();

    // cmd.exe out of the system folder as well, with /d (no AutoRun from
    // the registry) and /s, which takes off the outer pair of quotes and
    // leaves the script's own path whole, whatever characters it holds
    wchar_t systemDir[MAX_PATH] = {};
    const UINT length = GetSystemDirectoryW(systemDir, MAX_PATH);
    const std::wstring shell =
        (length > 0 && length < MAX_PATH) ? std::wstring(systemDir) + L"\\cmd.exe" : std::wstring(L"cmd.exe");
    const std::wstring cmd = L"\"" + shell + L"\" /d /s /c \"\"" + wide(script.string()) + L"\"\"";
    std::vector<wchar_t> buffer(cmd.begin(), cmd.end());
    buffer.push_back(L'\0');
    STARTUPINFOW si = {sizeof(si)};
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                        nullptr, &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
#endif  // _WIN32

}  // namespace SCMiner
