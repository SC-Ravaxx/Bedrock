// The game's telemetry option in a channel's attributes.xml: read, and written
// with a backup of the channel's files first; the passphrase the game keeps
// there, read.
#include "GameTelemetry.h"
#include "Lang.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <string_view>
#include <system_error>

namespace SCMiner {
namespace GameTelemetry {

namespace fs = std::filesystem;

namespace {

// The <Attr .../> of `name`: where it begins and where it ends
bool element(const std::string& xml, const std::string& name, size_t& begin, size_t& end) {
    const std::string key = "<Attr name=\"" + name + "\"";
    const size_t at = xml.find(key);
    if (at == std::string::npos) return false;
    const size_t close = xml.find("/>", at);
    if (close == std::string::npos) return false;
    begin = at;
    end = close + 2;
    return true;
}

// ...and its value: where it begins in the text and how long it is
bool valueAt(const std::string& xml, const std::string& name, size_t& from, size_t& length) {
    size_t begin = 0, end = 0;
    if (!element(xml, name, begin, end)) return false;
    const size_t v = xml.find(" value=\"", begin);
    if (v == std::string::npos || v > end) return false;
    from = v + 8;
    const size_t quote = xml.find('"', from);
    if (quote == std::string::npos || quote > end) return false;
    length = quote - from;
    return true;
}

// An attribute's value as text: XML's five escapes undone; false where it
// has another
bool unescaped(const std::string& value, std::string& text) {
    static const std::pair<std::string_view, char> ESCAPES[] = {
        {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
    text.clear();
    for (size_t i = 0; i < value.size();) {
        if (value[i] != '&') {
            text += value[i++];
            continue;
        }
        const auto* e = std::find_if(std::begin(ESCAPES), std::end(ESCAPES),
                                     [&](const auto& x) { return value.compare(i, x.first.size(), x.first) == 0; });
        if (e == std::end(ESCAPES)) return false;
        text += e->second;
        i += e->first.size();
    }
    return true;
}

}  // namespace

bool sendable(const std::string& passphrase) {
    return !passphrase.empty() && passphrase.size() <= PASSPHRASE_MOST && passphrase.front() != ' ' &&
           passphrase.back() != ' ' &&
           std::all_of(passphrase.begin(), passphrase.end(), [](char c) { return c >= 0x20 && c <= 0x7E; });
}

bool valueOf(const std::string& xml, const std::string& name, std::string& value) {
    size_t from = 0, length = 0;
    if (!valueAt(xml, name, from, length)) return false;
    value = xml.substr(from, length);
    return true;
}

std::string passphraseIn(const std::string& xml) {
    std::string value, text;
    return valueOf(xml, PASSPHRASE, value) && unescaped(value, text) && sendable(text) ? text : std::string();
}

std::string passphraseToSend(const std::string& game, const std::string& typed, bool turnedDown,
                             const std::string& turnedDownWith) {
    return sendable(typed) && turnedDown && turnedDownWith == game ? typed : game;
}

std::string withValue(const std::string& xml, const std::string& name, const std::string& value) {
    const size_t root = xml.find("<Attributes");
    const size_t close = xml.rfind("</Attributes>");
    if (root == std::string::npos || close == std::string::npos || close < root) return std::string();
    size_t from = 0, length = 0;
    if (valueAt(xml, name, from, length)) return xml.substr(0, from) + value + xml.substr(from + length);
    const std::string eol = xml.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    const std::string line = " <Attr name=\"" + name + "\" value=\"" + value + "\"/>" + eol;
    // before the first attribute whose name comes after it, at its line's start
    size_t at = xml.find("<Attr name=\"", root);
    size_t insert = std::string::npos;
    while (at != std::string::npos && at < close) {
        const size_t nameAt = at + 12;
        const size_t quote = xml.find('"', nameAt);
        if (quote == std::string::npos) break;
        if (xml.compare(nameAt, quote - nameAt, name) > 0) {
            insert = at;
            break;
        }
        at = xml.find("<Attr name=\"", quote);
    }
    // ...or after the last, before the closing tag
    if (insert == std::string::npos) insert = close;
    const size_t lineStart = xml.rfind('\n', insert);
    insert = lineStart == std::string::npos || lineStart < root ? insert : lineStart + 1;
    return xml.substr(0, insert) + line + xml.substr(insert);
}

bool exeHasOption(const fs::path& exe, size_t piece) {
    std::ifstream in(exe, std::ios::binary);
    if (!in) return false;
    const std::string mark = EXE_MARK;
    const std::boyer_moore_searcher<std::string::const_iterator> searcher(mark.begin(), mark.end());
    // in pieces, each with the end of the one before it, so the mark is
    // found across a seam
    piece = (std::max)(piece, mark.size());
    std::string buffer;
    std::string tail;
    std::vector<char> chunk(piece);
    while (in) {
        in.read(chunk.data(), (std::streamsize)chunk.size());
        const std::streamsize got = in.gcount();
        if (got <= 0) break;
        buffer.assign(tail);
        buffer.append(chunk.data(), (size_t)got);
        if (std::search(buffer.cbegin(), buffer.cend(), searcher) != buffer.cend()) return true;
        tail = buffer.size() >= mark.size() ? buffer.substr(buffer.size() - (mark.size() - 1)) : buffer;
    }
    return false;
}

std::vector<Channel> look(const fs::path& gameFolder, Cache& cache) {
    std::vector<Channel> out;
    for (const GameFiles::Channel& c : GameFiles::channels(gameFolder)) {
        const fs::path exe = c.folder / "Bin64" / "StarCitizen.exe";
        std::error_code ec;
        const auto size = fs::file_size(exe, ec);
        if (ec) continue;   // no game in it
        const auto time = fs::last_write_time(exe, ec);
        const std::string stamp =
            std::to_string(size) + ":" + std::to_string(ec ? 0 : (long long)time.time_since_epoch().count());
        const std::string key = GameFiles::textOf(exe);
        auto found = cache.exes.find(key);
        if (found == cache.exes.end() || found->second.first != stamp) {
            found = cache.exes.insert_or_assign(key, std::make_pair(stamp, exeHasOption(exe))).first;
        }
        Channel channel;
        channel.name = c.name;
        channel.hasOption = found->second.second;
        const GameFiles::Set files = GameFiles::read(c.user());
        const auto settings = files.find(SETTINGS_FILE);
        std::string value;
        if (settings != files.end()) {
            channel.on = valueOf(settings->second.data, OPTION, value) && value == "1";
            channel.external = valueOf(settings->second.data, ACCESS, value) && !value.empty() && value != "0";
        }
        out.push_back(channel);
    }
    return out;
}

bool apply(const GameFiles::Channel& channel, bool on, const fs::path& backupRoot, bool gameRunning, std::string& why) {
    // the game writes the file itself, over what was put in
    if (gameRunning) {
        why = TR_NOOP("Star Citizen is running");
        return false;
    }
    const GameFiles::Set files = GameFiles::read(channel.user());
    const auto settings = files.find(SETTINGS_FILE);
    if (settings == files.end()) {
        why = TR_NOOP("no settings file");
        return false;
    }
    const std::string& was = settings->second.data;
    const std::string now = withValue(was, OPTION, on ? "1" : "0");
    if (now.empty()) {
        why = TR_NOOP("not the game's settings file");
        return false;
    }
    if (now == was) return true;
    // the channel's files as they are, first: SC Blackbox lists the backup
    // and puts the settings back from it
    GameFiles::Backup info;
    info.reason = "change";
    info.summary = on ? "Before Bedrock turned Game Telemetry on" : "Before Bedrock turned Game Telemetry off";
    info.detail = info.summary;
    if (GameFiles::writeBackup(backupRoot, channel.name, channel.user(), files, info, why).empty()) return false;
    return GameFiles::write(channel.user(), {{SETTINGS_FILE, now}}, why) >= 0;
}

std::string passphrase(const GameFiles::Channel& channel) {
    GameFiles::File settings;
    return GameFiles::readOne(channel.user(), SETTINGS_FILE, settings) ? passphraseIn(settings.data) : std::string();
}

}  // namespace GameTelemetry
}  // namespace SCMiner
