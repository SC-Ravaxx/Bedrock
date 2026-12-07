#pragma once
// The label under the game's signal marker (MarkerLabel.h) in region_config.txt:
// marker_label=1 on, 0 off, and a file without the line on - the label is on
// until it is switched off (Settings > Overlay's box, Windows only). Written
// and read by the app (Application.cpp), defined in SettingsService.cpp.

#include <string>

namespace SCMiner {
namespace LabelSetting {

constexpr bool DEFAULT_ON = true;   // no line in the file

std::string configLine(bool on);
// True where `line` is the label's; `on` is then what it says - a number, 0
// off and any other on, as the file has always had it; no number leaves it
// as it was
bool readConfigLine(const std::string& line, bool& on);

}  // namespace LabelSetting
}  // namespace SCMiner
