// The kinds set by hand on the Wallet's changes (WalletKinds.h), and which
// changes the automatic labelling still names.
#include "WalletKinds.h"

#include "Wallet.h"

#include <filesystem>
#include <fstream>
#include <iterator>

namespace SCMiner {

namespace {

// How long after a change the log may still tell what made it: a shop's or a
// claim's line comes within seconds, a refinery order's bill once its terminal
// has been read (WalletService's labelling, every two seconds)
constexpr long long LABEL_WITHIN = 180;

}  // namespace

bool isHandKind(const std::string& what) {
    for (const char* kind : HAND_KINDS) {
        if (what == kind) return true;
    }
    return false;
}

bool kindByHand(const std::string& what) { return what.empty() || isHandKind(what); }

bool setKindByHand(Wallet& wallet, long long at, const std::string& kind) {
    if (!isHandKind(kind)) return false;
    for (const Wallet::Session& s : wallet.sessions()) {
        for (const Wallet::Change& c : s.changes) {
            if (c.at == at) return kindByHand(c.what) && wallet.labelInSession(at, kind);
        }
    }
    return false;
}

bool labelWanted(const std::string& what, long long at, long long now, bool starting, bool shipsNew) {
    if (what.empty()) return starting || now - at < LABEL_WITHIN;
    return shipsNew && what == "Insurance claim";
}

// An earlier session's label goes before the next session's S line - every line from a session's S line to the
// next belongs to it, and the wallet's split into channels moves them so - the file written anew through a copy
bool Wallet::labelInSession(long long at, const std::string& what) {
    if (what.empty() || what.find('\n') != std::string::npos || sessions_.empty()) return false;
    for (const Change& c : sessions_.back().changes) {
        if (c.at == at) return label(at, what);   // the open session's lines end the file
    }
    Change* change = nullptr;
    for (Session& s : sessions_) {
        for (Change& c : s.changes) {
            if (c.at == at) change = &c;
        }
    }
    if (change == nullptr || change->what == what) return false;
    change->what = what;
    const std::string line = "L " + std::to_string(at) + " " + what;
    std::string text;
    {
        std::ifstream in(file_, std::ios::binary);
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const size_t made = text.find("\nC " + std::to_string(at) + " ");
    const size_t next = made == std::string::npos ? std::string::npos : text.find("\nS ", made + 1);
    if (next == std::string::npos) {
        write(line);   // (no session after it in the file: its lines end the file)
        return true;
    }
    text.insert(next + 1, line + "\n");
    std::filesystem::path fresh = file_;
    fresh += ".new";
    {
        std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
        out << text;
        if (!out.flush()) return false;
    }
    std::error_code ec;
    std::filesystem::rename(fresh, file_, ec);
    return !ec;
}

}  // namespace SCMiner
