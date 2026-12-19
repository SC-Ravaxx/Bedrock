// What pays (WalletActivity.h): the T lines of the time by activity, the
// activity of a moment, the goods on board first in first out, and a period's
// money split by activity from the wallet's labels, with the rows of each.
#include "WalletActivity.h"

#include "LoadoutReader.h"
#include "MiningData.h"
#include "WalletLog.h"
#include "WalletPeriods.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <sstream>
#include <utility>

namespace SCMiner {

namespace {

const std::string DOT = " \xC2\xB7 ";

// SCU below this is none: what is left of a buy after sales of a fraction
constexpr double SCU_NONE = 1e-6;

bool startsWith(const std::string& s, const std::string& head) { return s.compare(0, head.size(), head) == 0; }

bool endsWith(const std::string& s, const std::string& tail) {
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

// What a label says after its first " · " (a claim's ship); "" none
std::string afterDot(const std::string& what) {
    const size_t dot = what.find(DOT);
    return dot == std::string::npos ? std::string() : what.substr(dot + DOT.size());
}

// "Sold 35 SCU Quantainium": a sale or a buy, its SCU, its commodity
bool dealOf(const std::string& part, WalletDeal& out) {
    std::string rest;
    if (startsWith(part, "Sold ")) {
        out.sold = true;
        rest = part.substr(5);
    } else if (startsWith(part, "Bought ")) {
        out.sold = false;
        rest = part.substr(7);
    } else {
        return false;
    }
    const size_t scu = rest.find(" SCU ");
    if (scu == std::string::npos || scu == 0) return false;
    std::string figure = rest.substr(0, scu);
    if (figure.find_first_not_of("0123456789.,") != std::string::npos) return false;
    figure.erase(std::remove(figure.begin(), figure.end(), ','), figure.end());
    out.scu = std::strtod(figure.c_str(), nullptr);
    out.commodity = rest.substr(scu + 5);
    return out.scu > 0 && !out.commodity.empty();
}

// Where a part of a change's money goes on the card
enum class Part { OreSold, Order, Cost, Contract, Sold, Bought, Earned, Spent };
constexpr int PARTS = 8;

struct Piece {
    WalletActivity activity;
    Part part;
    std::string name, detail;
    double scu;
    long long aUec;
};

Piece otherPiece(const std::string& kind, long long aUec) {
    return {WalletActivity::Other, aUec > 0 ? Part::Earned : Part::Spent, kind, "", 0.0, aUec};
}

// A change's money by activity: its deals at a terminal (their money split
// by their SCU, a sale's SCU taken from goods bought Trading, the rest ore
// mined or Other), else by what made it. The pieces add up to its delta.
std::vector<Piece> piecesOf(const Wallet::Change& c, const WalletGoods& goods) {
    std::vector<Piece> out;
    const std::vector<WalletDeal> deals = walletDeals(c.what);
    if (!deals.empty()) {
        double all = 0.0;
        for (const WalletDeal& d : deals) all += d.scu;
        const auto taken = goods.taken.find(c.at);
        long long left = c.delta;
        for (size_t k = 0; k < deals.size(); k++) {
            const WalletDeal& d = deals[k];
            const long long share =
                k + 1 == deals.size() ? left : (long long)std::llround((double)c.delta * d.scu / all);
            left -= share;
            if (!d.sold) {
                out.push_back({WalletActivity::Trading, Part::Bought, d.commodity, "", d.scu, share});
                continue;
            }
            const double bought = taken != goods.taken.end() && k < taken->second.size() ? taken->second[k] : 0.0;
            const long long traded = (long long)std::llround((double)share * bought / d.scu);
            if (bought > SCU_NONE) out.push_back({WalletActivity::Trading, Part::Sold, d.commodity, "", bought, traded});
            if (d.scu - bought <= SCU_NONE) continue;
            if (minedOre(d.commodity)) {
                out.push_back({WalletActivity::Mining, Part::OreSold, d.commodity, "", d.scu - bought, share - traded});
            } else {
                out.push_back(otherPiece(walletKindOf(c.what), share - traded));
            }
        }
        return out;
    }
    const std::string kind = walletKindOf(c.what);
    if (kind == "Contracts") {
        const std::string title = startsWith(c.what, "Contract: ") ? c.what.substr(10) : c.what;
        const bool order = gatheringOrder(c.what);
        out.push_back({order ? WalletActivity::Mining : WalletActivity::Contracts, order ? Part::Order : Part::Contract,
                       title, "", 0.0, c.delta});
    } else if (kind == "Refinery" || kind == "Mining gear") {
        out.push_back({WalletActivity::Mining, Part::Cost, kind, "", 0.0, c.delta});
    } else if (kind == "Insurance claims" && shipMines(afterDot(c.what))) {
        // "Insurance claim · Argo MOLE": a ship that mines
        out.push_back({WalletActivity::Mining, Part::Cost, "Insurance claim", afterDot(c.what), 0.0, c.delta});
    } else {
        out.push_back(otherPiece(kind, c.delta));
    }
    return out;
}

}  // namespace

const char* activityWord(WalletActivity activity) {
    switch (activity) {
        case WalletActivity::Mining: return "mining";
        case WalletActivity::Contracts: return "contracts";
        case WalletActivity::Trading: return "trading";
        case WalletActivity::Other: break;
    }
    return "other";
}

std::string spanLine(const Wallet::Span& span) {
    return "T " + std::to_string(span.from) + " " + std::to_string(span.to) + " " + activityWord(span.activity) +
           (span.ship.empty() ? std::string() : " " + span.ship);
}

bool spanOfLine(const std::string& line, Wallet::Span& out) {
    std::istringstream words(line);
    char kind = 0;
    std::string word;
    if (!(words >> kind >> out.from >> out.to >> word) || kind != 'T' || out.to < out.from) return false;
    bool known = false;
    for (int a = 0; a < WALLET_ACTIVITIES; a++) {
        if (word != activityWord((WalletActivity)a)) continue;
        out.activity = (WalletActivity)a;
        known = true;
    }
    out.ship.clear();
    std::getline(words >> std::ws, out.ship);
    return known;
}

void addSpan(std::vector<Wallet::Span>& spans, const Wallet::Span& span) {
    if (!spans.empty()) {
        Wallet::Span& last = spans.back();
        if (last.activity == span.activity && last.ship == span.ship && span.from >= last.from && span.from <= last.to) {
            last.to = (std::max)(last.to, span.to);
            return;
        }
    }
    spans.push_back(span);
}

void Wallet::loadSpan(const std::string& line) {
    Span span;
    if (sessions_.empty() || !spanOfLine(line, span)) return;
    addSpan(sessions_.back().spans, span);
    spanWritten_ = sessions_.back().spans.back().to;
}

void Wallet::doing(long long now, WalletActivity activity, const std::string& ship) {
    if (sessions_.empty()) return;
    Session& s = sessions_.back();
    const std::string kept = activity == WalletActivity::Mining ? ship : std::string();
    if (!s.spans.empty()) {
        Span& last = s.spans.back();
        if (last.activity == activity && last.ship == kept) {
            last.to = (std::max)(last.to, now);
            return;
        }
        writeSpan();   // (it ended: the file has it whole)
    }
    // every second of the session in one span: from its start, or where the
    // last one ended
    Span span;
    span.from = s.spans.empty() ? s.from : s.spans.back().to;
    span.to = (std::max)(span.from, now);
    span.activity = activity;
    span.ship = kept;
    s.spans.push_back(span);
    spanWritten_ = 0;
}

void Wallet::writeSpan() {
    if (sessions_.empty() || sessions_.back().spans.empty()) return;
    const Span& last = sessions_.back().spans.back();
    if (last.to <= last.from || last.to == spanWritten_) return;
    write(spanLine(last));
    spanWritten_ = last.to;
}

bool shipMines(const std::string& ship) { return !ship.empty() && panelsWanted(ship, true); }

WalletActivity activityNow(bool pilot, int turret, const std::string& ship, bool contractRunning, bool goodsOnBoard) {
    if ((pilot || turret >= 0) && shipMines(ship)) return WalletActivity::Mining;
    if (goodsOnBoard) return WalletActivity::Trading;
    if (contractRunning) return WalletActivity::Contracts;
    return WalletActivity::Other;
}

std::vector<WalletDeal> walletDeals(const std::string& what) {
    const std::string head = what.substr(0, what.find(DOT));
    std::vector<WalletDeal> deals;
    for (size_t from = 0;;) {
        const size_t comma = head.find(", ", from);
        WalletDeal deal;
        if (!dealOf(head.substr(from, comma == std::string::npos ? std::string::npos : comma - from), deal)) return {};
        deals.push_back(deal);
        if (comma == std::string::npos) return deals;
        from = comma + 2;
    }
}

bool minedOre(const std::string& commodity) {
    std::string ore = commodity;
    for (const char* form : {" (Raw)", " (Ore)"}) {
        if (endsWith(ore, form)) ore.erase(ore.size() - std::string(form).size());
    }
    if (ore == "Aluminum") ore = "Aluminium";   // (the terminals' spelling, the signatures')
    for (const MineralSignature& m : MINERAL_SIGNATURES) {
        if (m.name == ore) return true;
    }
    return std::find(ROC_MINERALS.begin(), ROC_MINERALS.end(), ore) != ROC_MINERALS.end();
}

bool gatheringOrder(const std::string& what) {
    return startsWith(what, "Contract: ") && what.find("Purchase Order: Ship Mined Ore") != std::string::npos;
}

WalletGoods walletGoods(const std::vector<Wallet::Session>& sessions, long long now) {
    WalletGoods out;
    struct Lot {
        double scu;          // still on board
        long long boughtAt;  // the clock of play at the buy
    };
    std::map<std::string, std::deque<Lot>> board;
    const auto expire = [&board](long long played) {
        for (auto& entry : board) {
            std::deque<Lot>& lots = entry.second;
            while (!lots.empty() && played - lots.front().boughtAt >= GOODS_ON_BOARD_S) lots.pop_front();
        }
    };
    // the clock of play: the sessions before, and the time into this one
    long long before = 0;
    for (const Wallet::Session& s : sessions) {
        for (const Wallet::Change& c : s.changes) {
            const long long played = before + (std::max)(0LL, c.at - s.from);
            expire(played);
            if (walletKindOf(c.what) == "Insurance claims") {
                board.clear();   // (the goods went with a ship)
                continue;
            }
            const std::vector<WalletDeal> deals = walletDeals(c.what);
            std::vector<double> taken(deals.size(), 0.0);
            bool sale = false;
            for (size_t k = 0; k < deals.size(); k++) {
                std::deque<Lot>& lots = board[deals[k].commodity];
                if (!deals[k].sold) {
                    lots.push_back({deals[k].scu, played});
                    continue;
                }
                sale = true;
                double left = deals[k].scu;
                while (left > SCU_NONE && !lots.empty()) {
                    const double take = (std::min)(left, lots.front().scu);
                    lots.front().scu -= take;
                    left -= take;
                    if (lots.front().scu <= SCU_NONE) lots.pop_front();
                }
                taken[k] = deals[k].scu - left;
            }
            if (sale) out.taken[c.at] = std::move(taken);
        }
        before += (std::max)(0LL, s.to - s.from);
    }
    if (!sessions.empty()) {
        // (now in the last session: its time into it)
        const Wallet::Session& last = sessions.back();
        expire(before - (std::max)(0LL, last.to - last.from) + (std::max)(0LL, now - last.from));
    }
    for (const auto& entry : board) out.onBoard |= !entry.second.empty();
    return out;
}

ActivitySums activitySums(const std::vector<const Wallet::Session*>& sessions, const WalletGoods& goods) {
    ActivitySums out;
    std::map<std::pair<std::string, std::string>, ActivityRow> parts[PARTS];
    std::map<std::string, ActivityRow> ships;
    for (const Wallet::Session* s : sessions) {
        const bool timed = !s->spans.empty();
        out.timed |= timed;
        for (const Wallet::Span& span : s->spans) {
            const long long seconds = (std::max)(0LL, span.to - span.from);
            out.seconds[(int)span.activity] += seconds;
            if (span.activity != WalletActivity::Mining) continue;
            ActivityRow& ship = ships[span.ship];
            ship.name = span.ship;
            ship.seconds += seconds;
        }
        for (const Wallet::Change& c : s->changes) {
            for (const Piece& p : piecesOf(c, goods)) {
                out.aUec[(int)p.activity] += p.aUec;
                if (timed) out.timedAuec[(int)p.activity] += p.aUec;
                ActivityRow& row = parts[(int)p.part][{p.name, p.detail}];
                row.name = p.name;
                row.detail = p.detail;
                row.scu += p.scu;
                row.count++;
                row.aUec += p.aUec;
            }
        }
    }
    const auto most = [](const ActivityRow& a, const ActivityRow& b) { return std::llabs(a.aUec) > std::llabs(b.aUec); };
    const auto listed = [&](Part part) {
        std::vector<ActivityRow> rows;
        for (const auto& entry : parts[(int)part]) rows.push_back(entry.second);
        std::stable_sort(rows.begin(), rows.end(), most);
        return rows;
    };
    out.oreSold = listed(Part::OreSold);
    out.orders = listed(Part::Order);
    out.costs = listed(Part::Cost);
    out.contracts = listed(Part::Contract);
    out.sold = listed(Part::Sold);
    out.bought = listed(Part::Bought);
    out.earned = listed(Part::Earned);
    out.spent = listed(Part::Spent);
    for (const auto& entry : ships) out.ships.push_back(entry.second);
    std::stable_sort(out.ships.begin(), out.ships.end(),
                     [](const ActivityRow& a, const ActivityRow& b) { return a.seconds > b.seconds; });
    return out;
}

bool activityAnHour(const ActivitySums& sums, WalletActivity activity, long long& perHour) {
    const long long seconds = sums.seconds[(int)activity];
    if (seconds <= 0) return false;
    perHour = aUecAnHour(sums.timedAuec[(int)activity], seconds);
    return true;
}

}  // namespace SCMiner
