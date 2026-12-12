// The reads of one 5.0 look for the tally (FiveTally.h): its rows' cuts as the steadier left them after its look
// (FiveSteadier::lastLook) - what the bench's log line carries, and all the tally sees.

#include "PanelFive.h"

namespace SCMiner {

FiveReads fiveReadsOf(const FiveLook& look) {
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
    }
    return out;
}

}  // namespace SCMiner
