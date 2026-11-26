#pragma once
// What Plugins.cpp and PluginHost.cpp share, each defined once in Plugins.cpp:
// a path as a plugin's files are named, the files that make a plugin, and the
// clock of bedrock.now and the timers. Internal: not for the rest of the app.
#include <filesystem>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace SCMiner::Plugins::detail {

// A path in generic UTF-8, '/' between folders: "data/things.json"
std::string pathText(const std::filesystem::path& p);
// The files of a plugin's folder, by their path in it, sorted by it:
// plugin.sig is not one. The signature hashes these and a package carries
// these, so the two cannot disagree. `ec` set when the folder cannot be read.
std::vector<std::pair<std::string, std::filesystem::path>> pluginFiles(const std::filesystem::path& folder,
                                                                       std::error_code& ec);
// Unix milliseconds now
long long nowUnixMs();

}  // namespace SCMiner::Plugins::detail
