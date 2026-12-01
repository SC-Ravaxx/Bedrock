// The Community page of the main window: Bedrock's Discord, the crews
// looking for others to play with (Crews.h) and, under its own tab, the
// Feedback page (FeedbackPage.cpp).
#include "GuiInternal.h"

namespace SCMiner {

void MinerGUI::setCrewHandle(const std::string& handle) {
    if (handle == crewHandle_) return;
    crewHandle_ = handle;
}

void MinerGUI::crewsAnswered(const Crews::List& list, Crews::Outcome outcome) {
    crewsOutcome_ = outcome;
    if (outcome == Crews::Outcome::Done && list.read) {
        crews_.clear();
        // a crew reported this session stays off the list
        for (const Crews::Crew& crew : list.crews) {
            if (!crewsReported_.count(crew.id)) crews_.push_back(crew);
        }
        crewsRead_ = true;
        crewsClock_ = list.generated;
        crewsAt_ = std::chrono::steady_clock::now();
    }
}

void MinerGUI::crewAnswered(const std::string& what, Crews::Outcome outcome, const std::string& id, long long ends) {
    using O = Crews::Outcome;
    if (what == "report") {
        // taken off the list at once - gone or not, it is not shown again
        if (outcome == O::Done || outcome == O::Gone) {
            crewsReported_.insert(id);
            crews_.erase(std::remove_if(crews_.begin(), crews_.end(), [&](const Crews::Crew& c) { return c.id == id; }),
                         crews_.end());
        }
        return;
    }
    ownCrewOutcome_ = outcome;
    if (what == "post" && outcome == O::Done) {
        ownCrewId_ = id;
        ownCrewEnds_ = ends;
    } else if ((what == "alive" || what == "extend") && id == ownCrewId_) {
        if (outcome == O::Done && ends > 0) ownCrewEnds_ = ends;
        else if (outcome == O::Gone || outcome == O::NotYours) ownCrewId_.clear();
    } else if (what == "remove" && id == ownCrewId_) {
        if (outcome == O::Done || outcome == O::Gone || outcome == O::NotYours) ownCrewId_.clear();
    }
}

}  // namespace SCMiner
