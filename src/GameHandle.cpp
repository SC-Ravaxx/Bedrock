// GameHandle (GameHandle.h): the last login's handle in the log followed,
// read from the log's start a step at a time and then as it grows.
#include "GameHandle.h"

#include "Crews.h"

#include <fstream>
#include <string_view>

namespace SCMiner {

namespace {

// Up to `most` bytes of `file` from byte `from`, cut after their last line
// break: a line the game is still writing waits for the next poll. A single
// line longer than `most` comes whole as it is, so it is passed over rather
// than read again for ever. False where the file cannot be opened.
bool linesFrom(const std::filesystem::path& file, std::uintmax_t from, std::uintmax_t most, std::string& out) {
    out.clear();
    std::ifstream in(file, std::ios::binary);
    if (!in.is_open()) return false;
    in.seekg((std::streamoff)from);
    out.resize((size_t)most);
    in.read(out.data(), (std::streamsize)most);
    out.resize((size_t)(in.gcount() > 0 ? in.gcount() : 0));
    const size_t last = out.rfind('\n');
    if (last != std::string::npos) out.resize(last + 1);
    else if (out.size() < most) out.clear();
    return true;
}

}  // namespace

void GameHandle::follow(const std::filesystem::path& log) {
    log_ = log;
    offset_ = 0;
    handle_.clear();
}

bool GameHandle::poll() {
    if (log_.empty()) return false;
    std::error_code ec;
    const std::uintmax_t size = std::filesystem::file_size(log_, ec);
    if (ec) return false;
    bool changed = false;
    if (size < offset_) {
        // the game started again: a new log under the old name, and no
        // login in it yet
        offset_ = 0;
        changed = !handle_.empty();
        handle_.clear();
    }
    if (size <= offset_) return changed;
    std::string data;
    if (!linesFrom(log_, offset_, STEP_BYTES, data) || data.empty()) return changed;
    offset_ += data.size();
    // each login line of the step, the last one standing
    static constexpr std::string_view MARK = "User Login Success - Handle[";
    for (size_t at = data.find(MARK); at != std::string::npos; at = data.find(MARK, at + MARK.size())) {
        const size_t begin = data.rfind('\n', at);
        const size_t from = begin == std::string::npos ? 0 : begin + 1;
        const size_t end = data.find('\n', at);
        const std::string handle = Crews::handleIn(std::string_view(data).substr(from, end - from));
        if (handle.empty() || handle == handle_) continue;
        handle_ = handle;
        changed = true;
    }
    return changed;
}

bool GameHandle::caughtUp() const {
    std::error_code ec;
    const std::uintmax_t size = log_.empty() ? 0 : std::filesystem::file_size(log_, ec);
    return !ec && offset_ >= size;
}

}  // namespace SCMiner
