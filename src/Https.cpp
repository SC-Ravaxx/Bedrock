// Bedrock's one HTTP client: httpsGet and httpsPost of Https.h, on WinHTTP
// under Windows and on Qt Network under Linux, and the updater's own GET
// (https_detail::fetch). What is fetched, and why, is the callers' business.
#include "Https.h"
#include "Lang.h"

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#else
#include <QByteArray>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>
#endif

#include <algorithm>
#include <vector>

#include "resource.h"

#ifdef _WIN32
#pragma comment(lib, "winhttp.lib")
#endif

namespace SCMiner {
namespace https_detail {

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

}  // namespace https_detail

namespace {

using https_detail::trim;
#ifdef _WIN32
using https_detail::wide;
#endif

// What every request is held to: an answer over plain http could come from
// anybody. False, and `why`, for any other url.
bool httpsOnly(const std::string& url, std::string& why) {
    if (url.rfind("https://", 0) == 0) return true;
    why = englishNote(TR_NOOP("Only https is accepted: {0}"), {url});
    return false;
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
    if (!httpsOnly(url, why)) return false;
    const std::wstring wurl = wide(url);
    URL_COMPONENTS parts = {};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256] = {}, path[2048] = {};
    parts.lpszHostName = host;
    parts.dwHostNameLength = (DWORD)(sizeof(host) / sizeof(host[0]));
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = (DWORD)(sizeof(path) / sizeof(path[0]));
    if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &parts)) {
        why = TR_NOOP("Invalid URL");
        return false;
    }

    // "Bedrock/2.0.3 (Windows)": the version and the platform, and that is
    // all the User-Agent says - the Linux build says (Linux)
    h.session = WinHttpOpen(L"Bedrock/" BEDROCK_VERSION_W L" (Windows)", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h.session) {
        why = TR_NOOP("No network session");
        return false;
    }
    WinHttpSetTimeouts(h.session, 8000, 8000, sendMs, 30000);
    h.connect = WinHttpConnect(h.session, host, parts.nPort, 0);
    h.request = h.connect ? WinHttpOpenRequest(h.connect, verb, path, nullptr, WINHTTP_NO_REFERER,
                                               WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                          : nullptr;
    if (!h.request) {
        if (why.empty()) why = TR_NOOP("Server unreachable");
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
            why = TR_NOOP("Response too large");
            return false;
        }
        if (percent && total > 0) {
            percent->store((int)((std::int64_t)body.size() * 100 / total));
        }
    }
    return true;
}

}  // namespace

namespace https_detail {

// One GET, following redirects (a GitHub release download always redirects
// to its storage host), https only (openRequest). `headers` go along as
// they stand; `unpack` asks for the answer packed (gzip, deflate) and has
// WinHTTP unpack it - not for the update's zip, whose percentage is counted
// against the Content-Length of the bytes as they come.
bool fetch(const std::string& url, std::string& body, std::string& why,
           std::atomic<int>* percent, std::int64_t cap,
           const std::vector<std::string>& headers, bool unpack) {
    body.clear();
    WinHttp h;
    // Not forever: a hanging check must never hold the app up
    if (!openRequest(url, L"GET", headers, 15000, unpack, h, why)) return false;
    if (!sendHeaders(h, 0) || !WinHttpReceiveResponse(h.request, nullptr)) {
        if (why.empty()) why = TR_NOOP("Server unreachable");
        return false;
    }
    const DWORD status = statusOf(h.request);
    if (status != 200) {
        why = englishNote(TR_NOOP("Server responded {0}"), {std::to_string(status)});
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
        why = TR_NOOP("Empty server response");
        return false;
    }
    return true;
}

}  // namespace https_detail

namespace {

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
        answer.why = TR_NOOP("Request too large");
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
        answer.why = TR_NOOP("Server unreachable");
        return false;
    }
    answer.status = (int)statusOf(h.request);
    readBody(h.request, answer.body, cap, nullptr, 0, answer.why);
    return true;
}

#else  // Linux: the same two, on Qt Network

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

}  // namespace

namespace https_detail {

// One GET, following redirects, https only - the same rule as above. Run
// on the updater's own thread with an event loop of its own; Qt adopts the
// thread the moment it is asked. Qt asks for a packed answer and unpacks it
// by itself, so `unpack` has nothing left to do here.
bool fetch(const std::string& url, std::string& body, std::string& why,
           std::atomic<int>* percent, std::int64_t cap,
           const std::vector<std::string>& headers, bool unpack) {
    (void)unpack;
    body.clear();
    if (!httpsOnly(url, why)) return false;
    QNetworkAccessManager manager;
    manager.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    const QNetworkRequest request = requestFor(url, headers);
    QEventLoop loop;
    QNetworkReply* reply = manager.get(request);
    bool ok = false;
    QObject::connect(reply, &QNetworkReply::downloadProgress, [&](qint64 got, qint64 total) {
        if (percent && total > 0) percent->store((int)(got * 100 / total));
        if (got > cap) {
            why = TR_NOOP("Response too large");
            reply->abort();
        }
    });
    QObject::connect(reply, &QNetworkReply::finished, [&] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError) {
            if (why.empty()) why = englishNote(TR_NOOP("Server unreachable: {0}"), {reply->errorString().toStdString()});
        } else if (status != 200) {
            why = englishNote(TR_NOOP("Server responded {0}"), {std::to_string(status)});
        } else {
            const QByteArray bytes = reply->readAll();
            if (bytes.isEmpty()) {
                why = TR_NOOP("Empty server response");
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

}  // namespace https_detail

namespace {

// One POST, and its answer whatever its status - the same rules as above.
// Qt sends the payload in pieces of its own and tells of each through
// uploadProgress; its transfer timeout counts from the last of them, so a
// slow line only takes longer.
bool exchange(const std::string& url, const std::vector<std::string>& headers, const std::string& payload,
              HttpAnswer& answer, std::int64_t cap,
              const std::function<void(std::int64_t, std::int64_t)>& progress) {
    answer = HttpAnswer{};
    if (!httpsOnly(url, answer.why)) return false;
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
            answer.why = englishNote(TR_NOOP("Server unreachable: {0}"), {reply->errorString().toStdString()});
        }
        loop.quit();
    });
    loop.exec();
    reply->deleteLater();
    return answered;
}

#endif  // _WIN32

}  // namespace

bool httpsGet(const std::string& url, const std::vector<std::string>& headers, std::string& body,
              std::string& why, std::int64_t cap) {
    return https_detail::fetch(url, body, why, nullptr, cap, headers, true);
}

bool httpsPost(const std::string& url, const std::vector<std::string>& headers, const std::string& payload,
               HttpAnswer& answer, std::int64_t cap, std::function<void(std::int64_t sent, std::int64_t total)> progress) {
    return exchange(url, headers, payload, answer, cap, progress);
}

}  // namespace SCMiner
