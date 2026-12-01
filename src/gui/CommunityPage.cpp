// The Community page of the main window: Bedrock's Discord, the crews
// looking for others to play with (Crews.h) and, under its own tab, the
// Feedback page (FeedbackPage.cpp).
#include "GuiInternal.h"

namespace SCMiner {

void MinerGUI::setCrewHandle(const std::string& handle) {
    if (handle == crewHandle_) return;
    crewHandle_ = handle;
}

}  // namespace SCMiner
