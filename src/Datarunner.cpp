// UEX Datarunner without a window and without the network (Datarunner.h): a
// screenshot folder's channel, the rows a picture makes, UEX's commodity and
// terminal for them, what stands in the way of Send, and what went.
#include "Datarunner.h"
#include "Lang.h"

#include "FileTimes.h"
#include "TextLineReader.h"
#include "TextTools.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>

namespace SCMiner {
namespace Datarunner {

namespace {

// Letters and figures only, upper case: what two spellings of a name share
std::string folded(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (std::isalnum(c)) out += static_cast<char>(std::toupper(c));
    }
    return out;
}

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// A row read whole: a name, the level, the stock and a price per SCU
bool complete(const Row& row) {
    return !folded(row.read).empty() && row.level >= 1 && row.level <= 7 && row.stock >= 0 && row.price >= 0 &&
           !row.perUnit && row.levelSure != Certainty::Missing && row.stockSure != Certainty::Missing &&
           row.priceSure != Certainty::Missing;
}

}  // namespace

std::filesystem::path screenshotsBeside(const std::filesystem::path& gameLog) {
    if (gameLog.empty()) return {};
    return gameLog.parent_path() / "ScreenShots";
}

std::string channelOf(const std::filesystem::path& screenshots) {
    // ...\StarCitizen\LIVE\ScreenShots: the folder the ScreenShots folder is in
    std::filesystem::path folder = screenshots;
    if (upper(folder.filename().string()) == "SCREENSHOTS") folder = folder.parent_path();
    const std::string name = upper(folder.filename().string());
    // the hotfix servers are LIVE's, their prices LIVE's too
    if (name == "LIVE" || name == "HOTFIX") return "LIVE";
    if (name == "PTU" || name == "EPTU" || name == "TECH-PREVIEW" || name == "TECHPREVIEW") return "PTU";
    return "";
}

bool boxesUexTakes(const std::string& sizes) {
    if (sizes.empty()) return false;
    size_t from = 0;
    while (from <= sizes.size()) {
        const size_t end = sizes.find(',', from);
        const std::string part = sizes.substr(from, end == std::string::npos ? std::string::npos : end - from);
        if (part != "1" && part != "2" && part != "4" && part != "8" && part != "16" && part != "24" && part != "32") {
            return false;
        }
        if (end == std::string::npos) break;
        from = end + 1;
    }
    return true;
}

namespace {

// A picture as one JPEG under UEX's 10 MB, the best quality that fits
std::vector<unsigned char> jpegForUex(const cv::Mat& bgr) {
    std::vector<unsigned char> jpeg;
    for (int quality : {85, 72, 58, 44}) {
        if (!cv::imencode(".jpg", bgr, jpeg, {cv::IMWRITE_JPEG_QUALITY, quality})) jpeg.clear();
        // base64 makes four of three; UEX takes up to 10 MB
        if (jpeg.empty() || jpeg.size() / 3 * 4 < 9u * 1024 * 1024) break;
    }
    return jpeg;
}

}  // namespace

std::vector<unsigned char> pictureForUex(cv::Mat frame) {
    if (frame.empty()) return {};
    if (frame.channels() == 4) cv::cvtColor(frame, frame, cv::COLOR_BGRA2BGR);
    if (frame.rows > 1080) {
        cv::resize(frame, frame, cv::Size((int)((long long)frame.cols * 1080 / frame.rows), 1080), 0, 0, cv::INTER_AREA);
    }
    return jpegForUex(frame);
}

namespace {

int rightOf(const cv::Rect& r) { return r.x + r.width; }

// The row of `look` that shows `row` whole, as the page has it: the same
// card (the commodity where both have UEX's, else the name), level, stock
// and price; null none
const Row* shownOn(const Shot& look, const Row& row) {
    for (const Row& other : look.rows) {
        if (!other.closed) continue;
        const bool same = row.commodity > 0 && other.commodity > 0 ? other.commodity == row.commodity
                                                                   : folded(other.read) == folded(row.read);
        if (same && other.level == row.level && other.stock == row.stock && other.price == row.price) return &other;
    }
    return nullptr;
}

}  // namespace

cv::Rect terminalOf(const cv::Size& look, const std::vector<cv::Rect>& cards) {
    const cv::Rect frame(0, 0, look.width, look.height);
    cv::Rect list;
    std::vector<int> widths;
    for (const cv::Rect& card : cards) {
        const cv::Rect in = card & frame;
        if (in.area() <= 0) continue;
        list = list.area() > 0 ? (list | in) : in;
        widths.push_back(in.width);
    }
    int x0 = 0, x1 = look.width;
    if (!widths.empty()) {
        // a card's width, as most of them have it - one read too wide (its
        // icon run into its name) does not count
        std::nth_element(widths.begin(), widths.begin() + widths.size() / 2, widths.end());
        const int w = widths[widths.size() / 2];
        x0 = (std::max)(0, list.x - w * 29 / 10);
        x1 = (std::min)(look.width, rightOf(list) + w * 2 / 5);
    }
    return cv::Rect(x0, 0, x1 - x0, look.height) & frame;
}

View viewOf(bool known, const std::vector<OverWindow>& above, const cv::Rect& cut) {
    if (!known || cut.area() <= 0) return View::Unknown;
    for (const OverWindow& window : above) {
        if (!window.visible || window.minimised || window.cloaked) continue;
        if ((window.rect & cut).area() > 0) return View::Covered;
    }
    return View::Clear;
}

Shot wholeRowsOf(const Shot& look) {
    Shot whole = look;
    whole.rows.clear();
    for (const Row& row : look.rows) {
        if (row.closed) whole.rows.push_back(row);
    }
    return whole;
}

Shot namedRowsOf(const Shot& look) {
    Shot named = look;
    named.rows.clear();
    for (const Row& row : look.rows) {
        if (row.commodity > 0) named.rows.push_back(row);
    }
    return named;
}

bool showsAll(const Shot& look, const Shot& page) {
    for (const Row& row : page.rows) {
        if (!shownOn(look, row)) return false;
    }
    return true;
}

bool takeLook(Shot* open, Shot& fresh, const Shot& look) {
    std::vector<cv::Rect> cards;
    for (const Row& row : look.rows) cards.push_back(row.whole);
    const cv::Rect cut = look.look.empty() ? cv::Rect() : terminalOf(look.look.size(), cards);
    // the look as it was, cut to the terminal - 1080 tall as UEX gets it
    std::vector<unsigned char> picture;
    if (cut.area() > 0) picture = pictureForUex(look.look(cut));
    fresh.look.release();
    if (open && !picture.empty() && showsAll(look, *open)) {
        // the page turns to the newer look, its rows where the look has them
        for (Row& row : open->rows) {
            const Row* there = shownOn(look, row);
            if (!there) continue;
            row.card = there->card;
            row.whole = there->whole;
            row.closed = true;
            if (!there->snippet.empty()) row.snippet = there->snippet;
        }
        for (Row& row : fresh.rows) open->rows.push_back(std::move(row));
        fresh.rows.clear();
        open->cut = cut;
        open->clear = look.clear;
        open->jpeg = std::move(picture);
        open->taken = look.taken;    // the page's date: its picture's
        open->width = look.width;
        open->height = look.height;
        open->matched = false;   // the new rows to UEX's commodities, and their box sizes
        return true;
    }
    fresh.cut = cut;
    fresh.jpeg = std::move(picture);
    return false;
}

Shot readPicture(const cv::Mat& bgr, TextLineReader& reader) {
    Shot shot;
    if (bgr.empty()) return shot;
    shot.width = bgr.cols;
    shot.height = bgr.rows;
    const CommodityScreen screen = readCommodityScreen(bgr, reader);
    if (screen.cards.empty()) return shot;
    shot.side = screen.side;
    shot.sideSure = screen.side != 0;
    for (const CommodityCard& card : screen.cards) {
        // a commodity listed twice alike - LOCAL MARKET VALUE has the
        // player's sellable cargo over all it buys - is one row
        const bool twice = std::any_of(shot.rows.begin(), shot.rows.end(), [&](const Row& other) {
            return folded(other.read) == folded(card.name) && other.stock == card.stock && other.price == card.price &&
                   other.level == (card.level >= 1 && card.level <= 7 ? card.level : -1);
        });
        if (twice && !folded(card.name).empty()) continue;
        Row row;
        row.read = card.name;
        row.level = card.level >= 1 && card.level <= 7 ? card.level : -1;
        row.stock = card.stock;
        row.price = card.price;
        row.perUnit = card.perUnit && !card.oneScuBox();
        row.oneScuBox = card.oneScuBox();
        row.levelSure = card.levelSure();
        row.stockSure = card.stockSure();
        row.priceSure = card.priceSure();
        row.card = card.card;
        row.whole = card.whole;
        row.closed = card.closed;
        // the card with a little of its ground around it, the level's bar
        // left of the name in it
        const int margin = (std::max)(3, card.card.height / 8);
        const cv::Rect piece = cv::Rect(card.card.x - 2 * margin, card.card.y - margin, card.card.width + 3 * margin,
                                        card.card.height + 2 * margin) &
                               cv::Rect(0, 0, bgr.cols, bgr.rows);
        if (piece.area() > 0) row.snippet = bgr(piece).clone();
        shot.rows.push_back(std::move(row));
    }
    // the very picture the rows were read off
    shot.jpeg = pictureForUex(bgr);
    return shot;
}

Shot readPicture(const std::filesystem::path& file, TextLineReader& reader, const cv::Mat& own) {
    const cv::Mat bgr = cv::imread(file.string(), cv::IMREAD_COLOR);
    // the game's picture black, or not to be read: Bedrock's own of the
    // moment instead, where it took one
    const bool black = blackPicture(bgr);
    const bool useOwn = !own.empty() && (bgr.empty() || black);
    Shot shot = readPicture(useOwn ? own : bgr, reader);
    shot.own = useOwn;
    shot.black = black && !useOwn;
    shot.file = file;
    shot.taken = FileTimes::writtenAt(file);
    shot.channel = channelOf(file.parent_path());
    return shot;
}

Shot steadyRowsOf(const Shot& look, const Shot& before) {
    Shot steady = look;
    steady.rows.clear();
    if (look.side != before.side || look.shop != before.shop) return steady;
    auto keyOf = [](const Row& row) {
        return folded(row.read) + ":" + std::to_string(row.level) + ":" + std::to_string(row.stock) + ":" +
               std::to_string(row.price);
    };
    for (const Row& row : look.rows) {
        if (!complete(row)) continue;
        const std::string key = keyOf(row);
        for (const Row& other : before.rows) {
            if (complete(other) && keyOf(other) == key) {
                steady.rows.push_back(row);
                break;
            }
        }
    }
    return steady;
}

Shot newRowsOf(const Shot& look, const std::vector<std::shared_ptr<Shot>>& shots, long long since) {
    Shot fresh = look;
    fresh.rows.clear();
    for (const Row& row : look.rows) {
        if (!complete(row)) continue;
        const std::string name = folded(row.read);
        bool seen = false;
        for (const Row& other : fresh.rows) {
            if (row.commodity > 0 && other.commodity > 0 ? other.commodity == row.commodity : folded(other.read) == name) {
                seen = true;
            }
        }
        for (const auto& shot : shots) {
            if (!shot || shot->shop != look.shop || shot->taken < since) continue;
            if (shot->side != look.side && shot->side != 0 && look.side != 0) continue;
            for (const Row& other : shot->rows) {
                if (row.commodity > 0 && other.commodity > 0 ? other.commodity == row.commodity
                                                             : folded(other.read) == name) {
                    seen = true;
                }
            }
        }
        if (!seen) fresh.rows.push_back(row);
    }
    return fresh;
}

bool listDone(const std::vector<std::pair<std::string, int>>& done, const std::string& shop, int side) {
    for (const auto& [doneShop, doneSide] : done) {
        if (doneShop == shop && (doneSide == side || side == 0 || doneSide == 0)) return true;
    }
    return false;
}

bool laterPictureOpen(const std::vector<std::shared_ptr<Shot>>& shots, const Shot& shot) {
    if (!shot.automatic) return false;
    for (const auto& other : shots) {
        if (!other || other.get() == &shot || !other->automatic || other->id <= shot.id) continue;
        if (other->shop == shot.shop && other->side == shot.side && other->state == Shot::State::Check) return true;
    }
    return false;
}

int listRows(const std::vector<std::shared_ptr<Shot>>& shots, const std::string& shop, int side, long long since) {
    int rows = 0;
    for (const auto& shot : shots) {
        if (shot && shot->automatic && shot->shop == shop && shot->side == side && shot->taken >= since) {
            rows += (int)shot->rows.size();
        }
    }
    return rows;
}

int listLength(const Shot& shot, const TradeBook::TerminalFill* fill) {
    if (!fill || shot.side != 1 || shot.shop.empty() || fill->shop != shot.shop) return 0;
    return (int)fill->boxes.size();
}

bool blackPicture(const cv::Mat& bgr) {
    if (bgr.empty()) return false;
    cv::Mat gray;
    if (bgr.channels() == 1) gray = bgr;
    else cv::cvtColor(bgr, gray, bgr.channels() == 4 ? cv::COLOR_BGRA2GRAY : cv::COLOR_BGR2GRAY);
    double low = 0, high = 0;
    cv::minMaxLoc(gray, &low, &high);
    // the game's black picture is nought throughout; a little room for a
    // JPEG's ringing
    return high <= 8;
}

int matchCommodity(const std::string& read, const std::vector<std::pair<std::string, int>>& names,
                   const std::vector<int>& listed, std::string& name, Certainty& sure) {
    name.clear();
    sure = Certainty::Missing;
    const std::string asked = uexRawName(read);
    const std::string key = folded(asked);
    if (key.empty()) return 0;
    for (const auto& [written, id] : names) {
        if (folded(written) == key) {
            name = written;
            sure = Certainty::Sure;
            return id;
        }
    }
    // with a slip or two: the one that comes so near, or the one of those
    // the log listed for the terminal
    std::vector<std::pair<std::string, int>> near;
    for (const auto& entry : names) {
        if (commodityNamed(asked, entry.first)) near.push_back(entry);
    }
    if (near.size() > 1) {
        std::vector<std::pair<std::string, int>> listedNear;
        for (const auto& entry : near) {
            if (std::find(listed.begin(), listed.end(), entry.second) != listed.end()) listedNear.push_back(entry);
        }
        near = listedNear;
    }
    if (near.size() != 1) return 0;
    name = near.front().first;
    sure = Certainty::Check;
    return near.front().second;
}

std::vector<std::pair<std::string, int>> nearestCommodities(const std::string& read,
                                                            const std::vector<std::pair<std::string, int>>& names,
                                                            size_t count) {
    // letters apart, the folded names compared; a name that begins with
    // what was read comes first among equals
    const std::string key = folded(read);
    std::vector<std::pair<int, size_t>> ranked;
    for (size_t i = 0; i < names.size(); i++) {
        const std::string other = folded(names[i].first);
        const bool begins = !key.empty() && other.rfind(key, 0) == 0;
        ranked.push_back({TextTools::editDistance(key, other) * 2 - (begins ? 1 : 0), i});
    }
    std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<std::pair<std::string, int>> out;
    for (size_t i = 0; i < ranked.size() && out.size() < count; i++) out.push_back(names[ranked[i].second]);
    return out;
}

void match(Shot& shot, const UexDirectory& directory, const TradeBook::TerminalFill* fill) {
    // the terminal: by the station the log named at it first (People's
    // Service Station Theta - UEX has no terminal by the Keeger Belt around
    // it), then by the place
    shot.terminals.clear();
    if (fill) {
        shot.shop = fill->shop;
        shot.place = !fill->station.empty() ? fill->station : fill->place;
        std::vector<int> ids;
        if (!fill->station.empty()) ids = directory.tradeTerminals(fill->shop, fill->station);
        if (ids.empty()) ids = directory.tradeTerminals(fill->shop, fill->place);
        for (int id : ids) {
            shot.terminals.push_back({id, directory.terminalName(id)});
        }
    }
    if (shot.terminals.size() == 1) shot.terminal = shot.terminals.front().first;
    // the commodities the log listed for it, UEX's ids for them, and their
    // cargo box sizes: a resource that reads as one of UEX's commodities.
    // The log lists what the terminal sells, nothing of LOCAL MARKET VALUE.
    std::vector<int> listed;
    std::vector<std::pair<int, std::string>> boxes;
    if (fill && shot.side != 2) {
        for (const auto& [resource, sizes] : fill->boxes) {
            int found = 0, count = 0;
            for (const auto& [written, id] : directory.commodityNames()) {
                if (!TradeBook::resourceIs(resource, written)) continue;
                found = id;
                count++;
            }
            if (count != 1) continue;
            listed.push_back(found);
            boxes.push_back({found, sizes});
        }
    }
    for (Row& row : shot.rows) {
        if (row.nameSure != Certainty::Sure || row.commodity == 0) {
            row.commodity = matchCommodity(row.read, directory.commodityNames(), listed, row.name, row.nameSure);
        }
        // the sizes of what the terminal sells, as the log listed them - all
        // of them sizes UEX takes, or none sent (UEX keeps what it has)
        row.boxes.clear();
        if (row.commodity == 0) continue;
        for (const auto& [id, sizes] : boxes) {
            if (id != row.commodity) continue;
            if (boxesUexTakes(sizes)) row.boxes = sizes;
            // the 1 SCU box read as picked, where the log lists none for it:
            // "Total: 1 SCU" misread, the price one box's after all
            if (row.oneScuBox && ("," + sizes + ",").find(",1,") == std::string::npos) {
                row.oneScuBox = false;
                row.perUnit = true;
                row.priceSure = Certainty::Missing;
            }
        }
    }
}

std::string sentKey(const Sent& sent) {
    return "price|" + std::to_string(sent.terminal) + "|" + std::to_string(sent.side) + "|" +
           std::to_string(sent.commodity) + "|" + std::to_string(sent.sent) + "|" + std::to_string(sent.taken);
}

bool readSentKey(const std::string& key, Sent& sent) {
    if (key.rfind("price|", 0) != 0) return false;
    long long parts[5] = {};
    size_t from = 6;
    for (int i = 0; i < 5; i++) {
        const size_t end = key.find('|', from);
        const std::string part = key.substr(from, end == std::string::npos ? std::string::npos : end - from);
        if (part.empty() || part.find_first_not_of("0123456789") != std::string::npos || part.size() > 15) return false;
        parts[i] = std::stoll(part);
        if ((end == std::string::npos) != (i == 4)) return false;
        from = end + 1;
    }
    sent.terminal = (int)parts[0];
    sent.side = (int)parts[1];
    sent.commodity = (int)parts[2];
    sent.sent = parts[3];
    sent.taken = parts[4];
    return sent.terminal > 0 && (sent.side == 1 || sent.side == 2) && sent.commodity > 0;
}

Hold holdOf(const Shot& shot, const Row& row, const std::vector<Sent>& sent, long long now, long long* seconds) {
    if (seconds) *seconds = 0;
    if (shot.terminal <= 0 || row.commodity <= 0 || shot.side == 0) return Hold::None;
    Hold hold = Hold::None;
    for (const Sent& s : sent) {
        if (s.terminal != shot.terminal || s.side != shot.side || s.commodity != row.commodity) continue;
        // the same moment at the terminal, off another picture (one scrolled
        // a little further): it went with that one
        const long long apart = s.taken > shot.taken ? s.taken - shot.taken : shot.taken - s.taken;
        if (shot.taken > 0 && s.taken > 0 && apart < COOLDOWN_SECONDS) return Hold::Sent;
        // ...or a later look, but UEX's five minutes since the last are not up
        if (now - s.sent < COOLDOWN_SECONDS) {
            hold = Hold::Wait;
            if (seconds) *seconds = (std::max)(*seconds, COOLDOWN_SECONDS - (now - s.sent));
        }
    }
    return hold;
}

std::vector<const Row*> rowsToSend(const Shot& shot, const std::vector<Sent>& sent, long long now) {
    std::vector<const Row*> out;
    for (const Row& row : shot.rows) {
        if (row.removed || holdOf(shot, row, sent, now) == Hold::Sent) continue;
        out.push_back(&row);
    }
    return out;
}

bool sameVisit(const Shot& a, const Shot& b) {
    if (a.channel != b.channel) return false;
    const long long apart = a.taken > b.taken ? a.taken - b.taken : b.taken - a.taken;
    if (a.taken <= 0 || b.taken <= 0 || apart > VISIT_SECONDS) return false;
    if (a.terminal > 0 && b.terminal > 0) return a.terminal == b.terminal;
    // a page not matched yet, a terminal not known: the game's shop
    if (a.shop.empty() || a.shop != b.shop) return false;
    return a.place.empty() || b.place.empty() || a.place == b.place;
}

std::vector<std::vector<size_t>> visitsOf(const std::vector<const Shot*>& shots) {
    std::vector<std::vector<size_t>> visits;
    for (size_t i = 0; i < shots.size(); i++) {
        if (!shots[i]) continue;
        bool joined = false;
        for (std::vector<size_t>& visit : visits) {
            joined = std::any_of(visit.begin(), visit.end(),
                                 [&](size_t j) { return sameVisit(*shots[i], *shots[j]); });
            if (joined) {
                visit.push_back(i);
                break;
            }
        }
        if (!joined) visits.push_back({i});
    }
    return visits;
}

std::vector<size_t> visitOf(const std::vector<const Shot*>& shots, size_t index) {
    for (const std::vector<size_t>& visit : visitsOf(shots)) {
        if (std::find(visit.begin(), visit.end(), index) != visit.end()) return visit;
    }
    return {};
}

VisitSend visitToSend(const std::vector<std::shared_ptr<Shot>>& shots, int shown, const std::vector<Sent>& sent,
                      long long now, const std::string& liveVersion, const std::string& ptuVersion) {
    VisitSend go;
    size_t at = shots.size();
    for (size_t i = 0; i < shots.size(); i++) {
        if (shots[i] && shots[i]->id == shown) at = i;
    }
    if (at == shots.size()) return go;
    for (size_t i : visitOf(shotsOf(shots), at)) {
        const Shot& shot = *shots[i];
        if (shot.state == Shot::State::Sending) return {};
        if (shot.state == Shot::State::Sent) continue;
        if (rowsToSend(shot, sent, now).empty()) {
            go.drop.push_back(shot.id);
            continue;
        }
        const std::string& version = shot.channel == "PTU" ? ptuVersion : liveVersion;
        if (!shot.matched || version.empty() || !whyNotSend(shot, sent, now).empty()) return {};
        go.send.push_back(shot.id);
    }
    if (go.send.empty()) return {};
    return go;
}

std::string whyNotSend(const Shot& shot, const std::vector<Sent>& sent, long long now) {
    if (shot.state == Shot::State::Sending) return TR_NOOP("Sending - Waiting for UEX");
    // ...but a report UEX stopped at a duplicate took only the rows before
    // it: the rows after it can still go, and rowsToSend leaves out the rest
    if (shot.state == Shot::State::Sent) return TR_NOOP("Sent - This picture's report is on UEX");
    if (shot.taken > 0 && now - shot.taken > OLDEST_SECONDS) return TR_NOOP("Picture older than 30 days - UEX takes reports up to 30 days old");
    if (shot.channel.empty()) return TR_NOOP("Game version not known - The picture is not in a LIVE or PTU folder");
    if (shot.terminal <= 0) return TR_NOOP("Terminal not known - Select the terminal the picture shows");
    if (shot.side != 1 && shot.side != 2) return TR_NOOP("List not known - Select BUY or SELL, as the picture shows");
    const std::vector<const Row*> rows = rowsToSend(shot, sent, now);
    if (rows.empty()) return TR_NOOP("Nothing to send - Every row is removed or already sent");
    // a picked cargo box: the price on the picture is one box's, which UEX
    // does not take - the row goes, or the picture is taken again (one unit
    // of the 1 SCU box is a SCU, and no perUnit: oneScuBox)
    for (const Row* row : rows) {
        if (row->perUnit) {
            const std::string& name = !row->name.empty() ? row->name : row->read;
            return englishNote(TR_NOOP("{0} shows a price per unit - Remove its row, or take the picture again with nothing selected"),
                           {name.empty() ? std::string(TR_NOOP("A row")) : name});
        }
    }
    int missing = 0, check = 0;
    long long wait = 0;
    for (const Row* row : rows) {
        const Certainty sure[] = {row->nameSure, row->levelSure, row->stockSure, row->priceSure};
        for (Certainty c : sure) {
            if (c == Certainty::Missing) missing++;
            else if (c == Certainty::Check) check++;
        }
        // a value not there at all, whatever its mark - and a cargo box's
        // price, which is no price per SCU
        if (row->commodity <= 0 || row->level < 1 || row->level > 7 || row->stock < 0 || row->price < 0 || row->perUnit) {
            missing++;
        }
        long long seconds = 0;
        if (holdOf(shot, *row, sent, now, &seconds) == Hold::Wait) wait = (std::max)(wait, seconds);
    }
    if (missing) return TR_NOOP("Values missing - Fill in the red fields or remove their rows");
    if (check) {
        return check == 1 ? std::string(TR_NOOP("1 value to check - Compare with the picture, then click Confirm"))
                          : englishNote(TR_NOOP("{0} values to check - Compare with the picture, then click Confirm"),
                                        {std::to_string(check)});
    }
    if (wait > 0) {
        const long long minutes = (wait + 59) / 60;
        return englishNote(TR_NOOP("Reported less than 5 minutes ago - Send in {0} min"), {std::to_string(minutes)});
    }
    return "";
}

namespace {

// A time as the note gives it, "2026-10-27 13:40:43", local or UTC
std::string clockOf(long long when, bool utc) {
    const std::time_t t = (std::time_t)when;
    std::tm tm{};
    if (utc) gmtime_s(&tm, &t);
    else localtime_s(&tm, &t);
    char text[32] = "";
    std::strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S", &tm);
    return text;
}

}  // namespace

std::string sentNote(const Shot& shot, const std::vector<Sent>& rows, const std::vector<std::string>& ids,
                     const std::string& terminalName, const std::string& gameVersion, long long sentAt, bool automatic) {
    std::string out = "UEX Datarunner report\n";
    out += "terminal: " + std::to_string(shot.terminal) + (terminalName.empty() ? "" : " " + terminalName) + "\n";
    out += std::string("list: ") + (shot.side == 1 ? "buy" : shot.side == 2 ? "sell" : "not known") + " (side " +
           std::to_string(shot.side) + ")\n";
    out += "game version: " + (gameVersion.empty() ? std::string("not known") : gameVersion) + "\n";
    out += std::string("sent: ") + (automatic ? "without a click" : "by a click") + "\n";
    if (shot.taken > 0) {
        out += "picture taken: " + clockOf(shot.taken, false) + " local, " + clockOf(shot.taken, true) + " UTC\n";
    }
    out += "report sent: " + clockOf(sentAt, false) + " local, " + clockOf(sentAt, true) + " UTC\n";
    out += "rows:\n";
    for (size_t i = 0; i < rows.size(); i++) {
        out += "  commodity " + std::to_string(rows[i].commodity);
        for (const Row& row : shot.rows) {
            if (row.removed || row.commodity != rows[i].commodity) continue;
            const char* words = commodityLevelWords(row.level);
            out += " " + (row.name.empty() ? row.read : row.name) + ": price " + std::to_string(row.price) +
                   " aUEC/SCU, stock " + std::to_string(row.stock) + " SCU, level " + std::to_string(row.level) +
                   (words && *words ? std::string(" (") + words + ")" : std::string());
            break;
        }
        // UEX's ids come in the rows' order
        if (ids.size() == rows.size()) out += ", report " + ids[i];
        out += "\n";
    }
    out += "reports on UEX:\n";
    for (const std::string& id : ids) out += "  " + id + "  https://uexcorp.space/data/info/id/" + id + "/\n";
    return out;
}

std::string reportBody(const Shot& shot, const std::vector<Sent>& sent, long long now, const std::string& gameVersion,
                       bool production) {
    std::vector<UexPriceRow> rows;
    for (const Row* row : rowsToSend(shot, sent, now)) {
        UexPriceRow r;
        r.commodity = row->commodity;
        r.price = row->price;
        r.stock = row->stock;
        r.level = row->level;
        r.boxes = shot.side == 1 ? row->boxes : std::string();
        rows.push_back(r);
    }
    const std::string picture = shot.jpeg.empty() ? std::string() : UexReports::base64(shot.jpeg.data(), shot.jpeg.size());
    // the picture's own time, where UEX still takes it
    const long long when = shot.taken > 0 && shot.taken <= now && now - shot.taken <= OLDEST_SECONDS ? shot.taken : 0;
    return UexReports::priceReport(shot.terminal, shot.side == 2, rows, when, gameVersion, picture, production);
}

bool pageFinal(const Shot& page, const std::vector<std::shared_ptr<Shot>>& shots, bool lookingEnded) {
    if (!page.automatic) return false;
    if (lookingEnded) return true;
    for (const auto& other : shots) {
        if (other && other.get() != &page && other->automatic && other->id > page.id && other->shop == page.shop &&
            other->side == page.side) {
            return true;
        }
    }
    return page.quietMs - page.grewMs >= QUIET_MS;
}

bool pageSure(const Shot& page, const std::vector<Sent>& sent, long long now, const std::string& gameVersion,
              bool accountFine) {
    // ...off a look nothing lay over where it is cut (viewOf)
    if (!page.automatic || !page.clear || !page.matched || gameVersion.empty() || !accountFine) return false;
    if (page.terminal <= 0 || (page.side != 1 && page.side != 2) || page.rows.empty()) return false;
    for (const Row& row : page.rows) {
        if (row.removed) continue;
        if (row.commodity <= 0 || row.perUnit || row.nameSure != Certainty::Sure || row.levelSure != Certainty::Sure ||
            row.stockSure != Certainty::Sure || row.priceSure != Certainty::Sure) {
            return false;
        }
    }
    return whyNotSend(page, sent, now).empty();
}

Answer answerOf(bool answered, int httpStatus, const std::string& status, const std::string& said, bool keyTrouble,
                const std::string& accountTrouble) {
    if (!answered || httpStatus >= 500 || httpStatus == 429 || status == "too_many_requests" ||
        status == "rate_limit_exceeded") {
        return Answer::None;
    }
    if (said.empty()) return Answer::Taken;
    if (status == "duplicated_report") return Answer::Duplicate;
    if (keyTrouble || !accountTrouble.empty()) return Answer::Account;
    if (status == "ptu_reports_not_allowed") return Answer::PtuClosed;
    return Answer::AboutPage;
}

bool AutoSend::allows(long long now) const {
    if (visit >= PER_VISIT) return false;
    const auto within = std::count_if(lastHour.begin(), lastHour.end(), [&](long long at) { return now - at < 3600; });
    return within < PER_HOUR;
}

void AutoSend::went(long long now) {
    visit++;
    lastHour.erase(std::remove_if(lastHour.begin(), lastHour.end(), [&](long long at) { return now - at >= 3600; }),
                   lastHour.end());
    lastHour.push_back(now);
}

void AutoSend::answered(Shot& page, Answer answer, long long now) {
    if (answer == Answer::PtuClosed) ptuClosedUntil = now + PTU_CLOSED_SECONDS;
    if (!page.autoLast) return;   // sent by the player's click: his to send again
    // once more without a click where UEX said nothing of the page itself
    const bool again =
        page.autoTries == 1 && (answer == Answer::None || answer == Answer::Account || answer == Answer::PtuClosed);
    page.autoAgainAt = !again ? 0 : now + (answer == Answer::PtuClosed ? PTU_CLOSED_SECONDS : AGAIN_SECONDS);
}

bool AutoSend::takeBack(Shot& page) {
    if (!page.automatic || !page.autoLast || page.state != Shot::State::Sending) return false;
    page.state = Shot::State::Check;
    page.autoLast = false;
    page.autoTries = (std::max)(0, page.autoTries - 1);
    page.autoAgainAt = 0;
    if (visit > 0) visit--;
    if (!lastHour.empty()) lastHour.pop_back();
    return true;
}

std::string autoSendLine(bool on) {
    return std::string("datarunner_auto=") + (on ? "1" : "0");
}

bool readAutoSendLine(const std::string& line, bool& on) {
    const std::string key = "datarunner_auto=";
    if (line.compare(0, key.size(), key) != 0) return false;
    std::string value = line.substr(key.size());
    while (!value.empty() && (value.back() == '\r' || value.back() == ' ')) value.pop_back();
    on = value == "1";
    return true;
}

int sendFinalPages(const std::vector<std::shared_ptr<Shot>>& shots, AutoSend& guard, const Round& round,
                   const std::function<bool(Shot&)>& send) {
    const long long now = round.now;
    // switched off: every page waits for the player's Send
    if (!guard.on) return 0;
    int gone = 0;
    const std::vector<std::shared_ptr<Shot>> pages = shots;   // `send` may change the list
    // ...and a newer page of a list may have left it already, on UEX
    std::vector<std::shared_ptr<Shot>> lists = pages;
    lists.insert(lists.end(), round.left.begin(), round.left.end());
    for (const auto& page : pages) {
        if (!guard.allows(now)) break;
        if (!page || !page->automatic) continue;
        // the first time, or once more after no answer or one that turned
        // every report down - never after UEX said something of the page
        const bool first = page->autoTries == 0 && page->state == Shot::State::Check;
        const bool again = page->autoTries == 1 && page->autoAgainAt > 0 && now >= page->autoAgainAt &&
                           (page->state == Shot::State::Failed || page->state == Shot::State::Refused);
        if (!first && !again) continue;
        if (page->channel == "PTU" && now < guard.ptuClosedUntil) continue;
        const std::string& version = page->channel == "PTU" ? round.ptuVersion : round.liveVersion;
        if (!pageFinal(*page, lists, round.lookingEnded) ||
            !pageSure(*page, round.sent, now, version, round.accountFine)) {
            continue;
        }
        if (!send(*page)) continue;
        page->autoTries++;
        page->autoLast = true;
        page->autoAgainAt = 0;
        guard.went(now);
        gone++;
    }
    return gone;
}

int sendFinalPages(const std::vector<std::shared_ptr<Shot>>& shots, AutoSend& guard, const std::vector<Sent>& sent,
                   long long now, bool lookingEnded, const std::string& liveVersion, const std::string& ptuVersion,
                   bool accountFine, const std::function<bool(Shot&)>& send,
                   const std::vector<std::shared_ptr<Shot>>& left) {
    return sendFinalPages(shots, guard, Round{sent, now, lookingEnded, liveVersion, ptuVersion, accountFine, left}, send);
}

int waitingForPlayer(const std::vector<std::shared_ptr<Shot>>& shots, const AutoSend& guard, const Round& round) {
    std::vector<std::shared_ptr<Shot>> lists = shots;
    lists.insert(lists.end(), round.left.begin(), round.left.end());
    int waiting = 0;
    for (const auto& shot : shots) {
        if (!shot) continue;
        if (shot->automatic) {
            // on its way to UEX by itself: sending or sent without a click
            if (shot->autoLast && (shot->state == Shot::State::Sending || shot->state == Shot::State::Sent)) continue;
            // ...or not sent yet: still being read, or sure - where it would
            // go by itself; switched off, a sure page waits for the player
            const std::string& version = shot->channel == "PTU" ? round.ptuVersion : round.liveVersion;
            if (shot->state == Shot::State::Check &&
                (!pageFinal(*shot, lists, round.lookingEnded) ||
                 (guard.on && pageSure(*shot, round.sent, round.now, version, round.accountFine)))) {
                continue;
            }
        }
        waiting++;
    }
    return waiting;
}

int waitingForPlayer(const std::vector<std::shared_ptr<Shot>>& shots, const AutoSend& guard,
                     const std::vector<Sent>& sent, long long now, bool lookingEnded, const std::string& liveVersion,
                     const std::string& ptuVersion, bool accountFine, const std::vector<std::shared_ptr<Shot>>& left) {
    return waitingForPlayer(shots, guard, Round{sent, now, lookingEnded, liveVersion, ptuVersion, accountFine, left});
}

bool leaveIfOnUex(std::vector<std::shared_ptr<Shot>>& shots, std::vector<std::shared_ptr<Shot>>& gone, int id,
                  Answer answer, const std::vector<Sent>& sent, long long now) {
    const auto it =
        std::find_if(shots.begin(), shots.end(), [&](const std::shared_ptr<Shot>& shot) { return shot && shot->id == id; });
    if (it == shots.end()) return false;
    const Shot& page = **it;
    // every row of it on UEX, by a click or without one: nothing left to go
    if ((answer != Answer::Taken && answer != Answer::Duplicate) || !rowsToSend(page, sent, now).empty()) {
        return false;
    }
    auto kept = std::make_shared<Shot>();
    kept->id = page.id;
    kept->automatic = page.automatic;
    kept->autoLast = page.autoLast;
    kept->state = page.state;
    kept->shop = page.shop;
    kept->side = page.side;
    kept->taken = page.taken;
    kept->rows = page.rows;
    for (Row& row : kept->rows) row.snippet.release();
    gone.erase(std::remove_if(gone.begin(), gone.end(),
                              [&](const std::shared_ptr<Shot>& old) { return !old || old->taken < now - 30 * 60; }),
               gone.end());
    gone.push_back(std::move(kept));
    shots.erase(it);
    return true;
}

}  // namespace Datarunner
}  // namespace SCMiner

// What lies over the game: Win32's z-order above its window. Here at the end,
// so that windows.h and its macros come after everything else.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>

bool SCMiner::Datarunner::windowsOver(void* game, std::vector<OverWindow>& above) {
    above.clear();
    HWND window = static_cast<HWND>(game);
    if (!window || !IsWindow(window)) return false;
    for (HWND w = GetWindow(window, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV)) {
        RECT r{};
        if (!GetWindowRect(w, &r)) continue;
        OverWindow over;
        over.rect = cv::Rect(r.left, r.top, r.right - r.left, r.bottom - r.top);
        over.visible = IsWindowVisible(w) != FALSE;
        over.minimised = IsIconic(w) != FALSE;
        DWORD cloaked = 0;
        over.cloaked = SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked != 0;
        above.push_back(over);
    }
    return true;
}
#else
bool SCMiner::Datarunner::windowsOver(void* game, std::vector<OverWindow>& above) {
    (void)game;
    above.clear();
    return false;
}
#endif
