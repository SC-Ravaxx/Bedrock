#include "Updater.h"

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#else
#include <QByteArray>
#include <QCryptographicHash>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>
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
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
#endif

namespace SCMiner {
namespace {

#ifdef _WIN32
std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out((size_t)(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
    return out;
}
#endif

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}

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
// The handles of one request and the headers it sends, the handles closed
// in the reverse order they were opened, whichever of them came to be
struct WinHttp {
    HINTERNET session = nullptr, connect = nullptr, request = nullptr;
    std::wstring extra;   // the headers, each ended by \r\n
    WinHttp() = default;
    WinHttp(const WinHttp&) = delete;
    WinHttp& operator=(const WinHttp&) = delete;
    ~WinHttp() {
        if (request) WinHttpCloseHandle(request);
        if (connect) WinHttpCloseHandle(connect);
        if (session) WinHttpCloseHandle(session);
    }
};

// One request made ready, GET and POST alike. Everything is refused unless
// it is https: an updater that would take its instructions over plain http
// is not an updater, it is a way in. 8 s to resolve and to connect,
// `sendMs` for one send, 30 s for the answer; `unpack` asks for the answer
// packed (gzip, deflate) and has WinHTTP unpack it. False, and `why`, where
// no request came of it.
bool openRequest(const std::string& url, const wchar_t* verb, const std::vector<std::string>& headers, int sendMs,
                 bool unpack, WinHttp& h, std::string& why) {
    if (url.rfind("https://", 0) != 0) {
        why = "Only https is accepted: " + url;
        return false;
    }
    const std::wstring wurl = wide(url);
    URL_COMPONENTS parts = {};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256] = {}, path[2048] = {};
    parts.lpszHostName = host;
    parts.dwHostNameLength = (DWORD)(sizeof(host) / sizeof(host[0]));
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = (DWORD)(sizeof(path) / sizeof(path[0]));
    if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &parts)) {
        why = "Invalid URL";
        return false;
    }

    // "Bedrock/2.0.3 (Windows)": the version and the platform, and that is
    // all the User-Agent says - the Linux build says (Linux)
    h.session = WinHttpOpen(L"Bedrock/" BEDROCK_VERSION_W L" (Windows)", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h.session) {
        why = "No network session";
        return false;
    }
    WinHttpSetTimeouts(h.session, 8000, 8000, sendMs, 30000);
    h.connect = WinHttpConnect(h.session, host, parts.nPort, 0);
    h.request = h.connect ? WinHttpOpenRequest(h.connect, verb, path, nullptr, WINHTTP_NO_REFERER,
                                               WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                          : nullptr;
    if (!h.request) {
        if (why.empty()) why = "Server unreachable";
        return false;
    }
    for (const std::string& header : headers) h.extra += wide(header) + L"\r\n";
    if (unpack) {
        DWORD decompression = WINHTTP_DECOMPRESSION_FLAG_ALL;
        WinHttpSetOption(h.request, WINHTTP_OPTION_DECOMPRESSION, &decompression, sizeof(decompression));
    }
    return true;
}

// The headers out, with the length of the payload that follows them
bool sendHeaders(const WinHttp& h, DWORD payloadLength) {
    return WinHttpSendRequest(h.request, h.extra.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : h.extra.c_str(),
                              h.extra.empty() ? 0 : (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, payloadLength, 0);
}

DWORD statusOf(HINTERNET request) {
    DWORD status = 0, size = sizeof(status);
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &size, WINHTTP_NO_HEADER_INDEX);
    return status;
}

// The answer's body in pieces of 64 KiB, `percent` told after each of how
// much of `total` is in (where both are given). False, and `why`, once it
// grows past `cap`; what came so far stays in `body`.
bool readBody(HINTERNET request, std::string& body, std::int64_t cap, std::atomic<int>* percent, std::int64_t total,
              std::string& why) {
    std::vector<char> chunk(64 * 1024);
    DWORD read = 0;
    while (WinHttpReadData(request, chunk.data(), (DWORD)chunk.size(), &read) && read) {
        body.append(chunk.data(), read);
        if ((std::int64_t)body.size() > cap) {
            why = "Response too large";
            return false;
        }
        if (percent && total > 0) {
            percent->store((int)((std::int64_t)body.size() * 100 / total));
        }
    }
    return true;
}

// One GET, following redirects (a GitHub release download always redirects
// to its storage host), https only (openRequest). `headers` go along as
// they stand; `unpack` asks for the answer packed (gzip, deflate) and has
// WinHTTP unpack it - not for the update's zip, whose percentage is counted
// against the Content-Length of the bytes as they come.
bool fetch(const std::string& url, std::string& body, std::string& why,
           std::atomic<int>* percent = nullptr, std::int64_t cap = 64ll * 1024 * 1024,
           const std::vector<std::string>& headers = {}, bool unpack = false) {
    body.clear();
    WinHttp h;
    // Not forever: a hanging check must never hold the app up
    if (!openRequest(url, L"GET", headers, 15000, unpack, h, why)) return false;
    if (!sendHeaders(h, 0) || !WinHttpReceiveResponse(h.request, nullptr)) {
        if (why.empty()) why = "Server unreachable";
        return false;
    }
    const DWORD status = statusOf(h.request);
    if (status != 200) {
        why = "Server responded " + std::to_string(status);
        return false;
    }
    std::int64_t total = 0;
    DWORD len = 0, size = sizeof(len);
    if (WinHttpQueryHeaders(h.request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &len, &size, WINHTTP_NO_HEADER_INDEX)) {
        total = len;
    }
    if (!readBody(h.request, body, cap, percent, total, why)) return false;
    if (body.empty()) {
        why = "Empty server response";
        return false;
    }
    return true;
}

// The payload goes out in pieces of this size, each in a WinHttpWriteData of
// its own: WinHTTP's send timeout holds for one send, and the whole payload
// handed to WinHttpSendRequest would have to be out within it - a 32 MB debug
// zip in 30 s takes 8.9 Mbit/s, more than many a player's upload. A piece in
// 30 s takes 70 kbit/s; a slow line only takes longer.
constexpr DWORD POST_PIECE = 256 * 1024;

// One POST, and its answer whatever its status. https only, as above.
bool exchange(const std::string& url, const std::vector<std::string>& headers, const std::string& payload,
              HttpAnswer& answer, std::int64_t cap,
              const std::function<void(std::int64_t, std::int64_t)>& progress) {
    answer = HttpAnswer{};
    if (payload.size() >= 0xFFFFFFFFull) {   // WinHTTP counts a request's length in 32 bits
        answer.why = "Request too large";
        return false;
    }
    WinHttp h;
    // half a minute for each piece of the payload, and for the answer
    if (!openRequest(url, L"POST", headers, 30000, true, h, answer.why)) return false;
    // the headers with the payload's whole length, then the payload itself
    bool out = sendHeaders(h, (DWORD)payload.size());
    for (size_t sent = 0; out && sent < payload.size();) {
        const DWORD piece = (DWORD)(std::min)(payload.size() - sent, (size_t)POST_PIECE);
        DWORD written = 0;
        out = WinHttpWriteData(h.request, payload.data() + sent, piece, &written) && written > 0;
        sent += written;
        if (out && progress) progress((std::int64_t)sent, (std::int64_t)payload.size());
    }
    if (!out || !WinHttpReceiveResponse(h.request, nullptr)) {
        answer.why = "Server unreachable";
        return false;
    }
    answer.status = (int)statusOf(h.request);
    readBody(h.request, answer.body, cap, nullptr, 0, answer.why);
    return true;
}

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

#else  // Linux: the same two, on Qt Network and QCryptographicHash

// A request for `url`: the User-Agent "Bedrock/2.0.3 (Linux)" - the version
// and the platform, nothing else - `headers` ("Name: value") one by one, and
// a transfer timeout of 30 s
QNetworkRequest requestFor(const std::string& url, const std::vector<std::string>& headers) {
    QNetworkRequest request{QUrl(QString::fromStdString(url))};
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Bedrock/" BEDROCK_VERSION " (Linux)"));
    for (const std::string& header : headers) {
        const size_t colon = header.find(':');
        if (colon == std::string::npos) continue;
        request.setRawHeader(QByteArray::fromStdString(trim(header.substr(0, colon))),
                             QByteArray::fromStdString(trim(header.substr(colon + 1))));
    }
    request.setTransferTimeout(30000);
    return request;
}

// One GET, following redirects, https only - the same rule as above. Run
// on the updater's own thread with an event loop of its own; Qt adopts the
// thread the moment it is asked. Qt asks for a packed answer and unpacks it
// by itself, so `unpack` has nothing left to do here.
bool fetch(const std::string& url, std::string& body, std::string& why,
           std::atomic<int>* percent = nullptr, std::int64_t cap = 64ll * 1024 * 1024,
           const std::vector<std::string>& headers = {}, bool unpack = false) {
    (void)unpack;
    body.clear();
    if (url.rfind("https://", 0) != 0) {
        why = "Only https is accepted: " + url;
        return false;
    }
    QNetworkAccessManager manager;
    manager.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    const QNetworkRequest request = requestFor(url, headers);
    QEventLoop loop;
    QNetworkReply* reply = manager.get(request);
    bool ok = false;
    QObject::connect(reply, &QNetworkReply::downloadProgress, [&](qint64 got, qint64 total) {
        if (percent && total > 0) percent->store((int)(got * 100 / total));
        if (got > cap) {
            why = "Response too large";
            reply->abort();
        }
    });
    QObject::connect(reply, &QNetworkReply::finished, [&] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError) {
            if (why.empty()) why = "Server unreachable: " + reply->errorString().toStdString();
        } else if (status != 200) {
            why = "Server responded " + std::to_string(status);
        } else {
            const QByteArray bytes = reply->readAll();
            if (bytes.isEmpty()) {
                why = "Empty server response";
            } else {
                body.assign(bytes.constData(), (size_t)bytes.size());
                ok = true;
            }
        }
        loop.quit();
    });
    loop.exec();
    reply->deleteLater();
    return ok;
}

// One POST, and its answer whatever its status - the same rules as above.
// Qt sends the payload in pieces of its own and tells of each through
// uploadProgress; its transfer timeout counts from the last of them, so a
// slow line only takes longer.
bool exchange(const std::string& url, const std::vector<std::string>& headers, const std::string& payload,
              HttpAnswer& answer, std::int64_t cap,
              const std::function<void(std::int64_t, std::int64_t)>& progress) {
    answer = HttpAnswer{};
    if (url.rfind("https://", 0) != 0) {
        answer.why = "Only https is accepted: " + url;
        return false;
    }
    QNetworkAccessManager manager;
    manager.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    const QNetworkRequest request = requestFor(url, headers);
    QEventLoop loop;
    QNetworkReply* reply = manager.post(request, QByteArray(payload.data(), (qsizetype)payload.size()));
    bool answered = false;
    if (progress) {
        QObject::connect(reply, &QNetworkReply::uploadProgress, [&](qint64 sent, qint64 total) {
            if (total > 0) progress((std::int64_t)sent, (std::int64_t)total);
        });
    }
    QObject::connect(reply, &QNetworkReply::finished, [&] {
        const QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        if (status.isValid()) {
            answered = true;
            answer.status = status.toInt();
            const QByteArray bytes = reply->readAll();
            answer.body.assign(bytes.constData(), (size_t)(std::min)((std::int64_t)bytes.size(), cap));
        } else {
            answer.why = "Server unreachable: " + reply->errorString().toStdString();
        }
        loop.quit();
    });
    loop.exec();
    reply->deleteLater();
    return answered;
}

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

bool httpsGet(const std::string& url, const std::vector<std::string>& headers, std::string& body,
              std::string& why, std::int64_t cap) {
    return fetch(url, body, why, nullptr, cap, headers, true);
}

bool httpsPost(const std::string& url, const std::vector<std::string>& headers, const std::string& payload,
               HttpAnswer& answer, std::int64_t cap, std::function<void(std::int64_t sent, std::int64_t total)> progress) {
    return exchange(url, headers, payload, answer, cap, progress);
}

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
