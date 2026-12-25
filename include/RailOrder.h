#pragma once
// The rail's order as the player arranges it, by dragging: the tools (Scan,
// Refinery, ..., Notes) among themselves, the plugins among themselves; the
// foot (Plugins, Feedback, Settings, Datarunner) stays. Kept as keys -
// "scan", "wallet", "plugin:hauling" - in region_config.txt (railorder=).
// Not here: the drawing and the dragging (src/gui/RailDrag.cpp).
#include <string>
#include <vector>

namespace SCMiner {
namespace RailOrder {

// `present` in the order `saved` has them; what saved does not know - a
// plugin put in since - after them, in present's order
std::vector<std::string> arranged(const std::vector<std::string>& present, const std::vector<std::string>& saved);
// `list` with `key` taken out and put in at `to` (0 the first)
std::vector<std::string> moved(const std::vector<std::string>& list, const std::string& key, int to);
// The saved order with `group` (one group's keys, as now) in it: the
// group's keys where they stood, in their new order; the rest kept as was
std::vector<std::string> merged(const std::vector<std::string>& saved, const std::vector<std::string>& group);
// An order saved before `key` was on the rail: `key` put in right after
// `after`, where it stands by default; as it was if it has `key` already
// or lacks `after`
std::vector<std::string> added(const std::vector<std::string>& saved, const std::string& key, const std::string& after);
// A saved order with the tools put on the rail since it was saved, each
// where it stands on a rail never dragged
std::vector<std::string> upToDate(const std::vector<std::string>& saved);
// As the file has it: "scan,gear,plugin:hauling"; and back
std::string text(const std::vector<std::string>& order);
std::vector<std::string> parse(const std::string& text);

}  // namespace RailOrder
}  // namespace SCMiner
