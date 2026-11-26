#pragma once
// Bedrock's one HTTP client: a GET and a POST over https, the same for the
// update check, UEX, plugins, the refinery service, rock shares and
// Feedback. Nothing here knows any of them.

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace SCMiner {

// One GET over https, made the way the update check makes its own: plain
// http refused, redirects followed, the User-Agent saying the version and
// the platform and nothing else. `headers` go along as they stand
// ("Authorization: Bearer ..."); a packed answer comes out unpacked. False,
// and `why`, for anything but a 200 with a body, and for an answer bigger
// than `cap`. It waits for the answer: never on the UI thread.
bool httpsGet(const std::string& url, const std::vector<std::string>& headers, std::string& body,
              std::string& why, std::int64_t cap = 16ll * 1024 * 1024);

// What a POST came back with: the status and the body whatever the status -
// an API says in its body why it refused, and that is what the player is told
struct HttpAnswer {
    int status = 0;      // 0 where nothing came back
    std::string body;
    std::string why;     // what went wrong on the way, where something did
};
// One POST over https, by the same rules as httpsGet; `payload` goes as it
// stands (headers say what it is) - on Windows in pieces of 256 KiB, each
// with a send timeout of its own - and `progress`, where given, is told on
// the calling thread how much of it is out: after each piece, on Linux as
// often as Qt reports. True when an answer came, whatever its status. It
// waits for the answer: never on the UI thread.
bool httpsPost(const std::string& url, const std::vector<std::string>& headers, const std::string& payload,
               HttpAnswer& answer, std::int64_t cap = 1024 * 1024,
               std::function<void(std::int64_t sent, std::int64_t total)> progress = nullptr);

// For the updater alone (Updater.cpp): its GET, which can count a download's
// percentage and leave it packed - httpsGet is this with unpacking on - and
// the two text helpers it shares with the client
namespace https_detail {
bool fetch(const std::string& url, std::string& body, std::string& why,
           std::atomic<int>* percent = nullptr, std::int64_t cap = 64ll * 1024 * 1024,
           const std::vector<std::string>& headers = {}, bool unpack = false);
// `s` without the bytes from 0 to space at its ends (every control byte goes)
std::string trim(const std::string& s);
#ifdef _WIN32
// UTF-8 to UTF-16, for the Windows calls
std::wstring wide(const std::string& s);
#endif
}  // namespace https_detail

}  // namespace SCMiner
