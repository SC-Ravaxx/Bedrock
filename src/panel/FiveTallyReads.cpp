// The reads of one 5.0 look for the tally (FiveTally.h): its rows' cuts as the steadier left them after its look
// (FiveSteadier::lastLook) - what the bench's log line carries, and all the tally sees - and, where the tally
// decides, the figure each read of the mass and the instability counts for by its row's own pixels; and the ore's
// name where the tally asks for it.

#include "PanelFive.h"

#include "ScanPanel.h"
#include "TextLineReader.h"

#include <algorithm>
#include <map>

namespace SCMiner {

namespace {

// The figure a line read of the mass or the instability (k) counts for where its row's pixels show its figure with
// one thin 1 more (fiveThinRow on the row cut by label, a 1 tried at every place; the Gatac Hyun's lettering): that
// figure; "?" where more than one place fits, or none and the row holds more bars than the read has 1s (163256's
// 171 kg read '17' over a stone's glint); empty where they show the read's own figure or cannot tell
std::string figureByPixels(const FiveLook& look, int k, const std::string& text) {
    if (k != FiveReads::MASS && k != FiveReads::INST) return std::string();
    const FiveThinAnswer answer = fiveThinAnswer(look, k, text);
    return answer.figure == "=" ? std::string() : answer.figure;
}

}  // namespace

FiveThinAnswer fiveThinAnswer(const FiveLook& look, int k, const std::string& text) {
    if (!panelHyun()) return {std::string(), "hyun"};
    const bool mass = k == FiveReads::MASS;
    const FiveFigure& row = mass ? look.mass : look.inst;
    const cv::Point2d end = fiveThinOneEnd(look, mass);
    std::string figure;
    if (row.labelRow.empty()) return {std::string(), "row"};
    if (end.x <= 0) return {std::string(), "end"};
    if (!fiveTallyFigure(k, text, figure)) return {std::string(), "form"};
    const FiveThinRow shows = fiveThinRow(row.labelRow, look.scale, end, mass);
    std::string shown, tried;
    for (size_t at = 0; at <= figure.size(); at++) {
        const std::string longer = figure.substr(0, at) + "1" + figure.substr(at);
        std::string whole;
        if (longer == tried || !fiveTallyFigure(k, longer, whole)) continue;
        tried = longer;
        if (!fiveThinOneIn(shows.seen, figure, longer)) continue;
        if (!shown.empty()) return {"?", ""};
        shown = longer;
    }
    if (!shown.empty()) return {shown, ""};
    if (shows.bars > (int)std::count(figure.begin(), figure.end(), '1')) return {"?", ""};
    if (shows.seen.empty()) return {std::string(), shows.why};
    return {"=", ""};
}

FiveReads fiveReadsOf(const FiveLook& look, bool byPixels) {
    FiveReads out;
    out.seen = look.seen;
    const FiveFigure* rows[FiveReads::ROWS] = {&look.mass, &look.res, &look.inst, &look.volume};
    for (size_t k = 0; k < (size_t)FiveReads::ROWS; k++) {
        const FiveFigure& f = *rows[k];
        FiveRowReads& r = out.rows[k];
        r.seen = f.seen;
        r.whole = f.whole;
        r.text = f.text;
        if (f.lineMean >= 0) r.line = {f.lineText, f.lineMean};
        if (f.labelMean >= 0) r.label = {f.labelText, f.labelMean};
        // (the tighter and the stretched cuts: the mass's, the resistance's and the instability's only)
        if (k < 3 && k < look.tight.size() && look.tight[k].mean >= 0)
            r.twice = {look.tight[k].text, look.tight[k].mean};
        if (k < 3 && look.third.size() == 6 && look.third[k * 2 + 1].mean >= 0)
            r.third = {look.third[k * 2 + 1].text, look.third[k * 2 + 1].mean};
        if (!byPixels) continue;
        std::map<std::string, std::string> asked;   // (a row's cuts mostly read one text: its pixels are asked once)
        for (FiveLineRead* read : {&r.line, &r.label, &r.twice, &r.third}) {
            if (read->certainty < 0) continue;
            auto known = asked.find(read->text);
            if (known == asked.end()) known = asked.emplace(read->text, figureByPixels(look, (int)k, read->text)).first;
            read->byPixels = known->second;
        }
    }
    return out;
}

void fiveReadOre(FiveReads& reads, const FiveLook& look, TextLineReader* lines) {
    if (look.ore.lineMean >= 0) {
        reads.ore = {look.ore.lineText, look.ore.lineMean};
        return;
    }
    if (!lines || !lines->ready() || look.ore.row.empty()) return;
    const TextLineReader::Line read = lines->read(look.ore.row);
    reads.ore = {read.text, (float)read.mean};
}

}  // namespace SCMiner
