// The Wallet's changes as a CSV file (WalletCsv.h).
#include "WalletCsv.h"

#include "WalletLog.h"

#include <algorithm>
#include <cstdio>

namespace SCMiner {

std::tm localClock(long long at) {
    const std::time_t t = (std::time_t)at;
    std::tm out{};
    localtime_s(&out, &t);
    return out;
}

std::string csvField(const std::string& text) {
    if (text.find_first_of(",\"\r\n") == std::string::npos) return text;
    std::string out = "\"";
    for (char c : text) {
        if (c == '"') out += '"';
        out += c;
    }
    return out + "\"";
}

std::string walletCsv(const std::vector<Wallet::Session>& sessions, CsvClock clock) {
    std::vector<const Wallet::Change*> changes;
    for (const Wallet::Session& s : sessions) {
        for (const Wallet::Change& c : s.changes) changes.push_back(&c);
    }
    std::stable_sort(changes.begin(), changes.end(),
                     [](const Wallet::Change* a, const Wallet::Change* b) { return a->at < b->at; });
    std::string out = "\xEF\xBB\xBF" "Date,Time,Change,Balance,Kind,What\r\n";
    for (const Wallet::Change* c : changes) {
        const std::tm at = clock(c->at);
        char when[72];   // (six ints at their widest, as GCC's format check counts)
        std::snprintf(when, sizeof when, "%04d-%02d-%02d,%02d:%02d:%02d", at.tm_year + 1900, at.tm_mon + 1, at.tm_mday,
                      at.tm_hour, at.tm_min, at.tm_sec);
        out += std::string(when) + "," + std::to_string(c->delta) + "," + std::to_string(c->balance) + "," +
               csvField(walletKindOf(c->what)) + "," + csvField(c->what) + "\r\n";
    }
    return out;
}

}  // namespace SCMiner
