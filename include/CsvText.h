// A field of the CSV files Bedrock writes (rock_scans.csv, rock_readings.csv,
// the session's lines and the panel benches'): one rule for a text that may
// hold a comma. The numbers and the order of a line are each writer's own.
#pragma once

#include <string>

namespace SCMiner {

// A text as one quoted field: a quote inside made an apostrophe rather than
// escaped, so any spreadsheet opens it, and a line break a space, so the row
// stays one line
inline std::string csvQuoted(std::string text) {
    for (char& c : text) {
        if (c == '"') c = '\'';
        if (c == '\n' || c == '\r') c = ' ';
    }
    return "\"" + text + "\"";
}

}  // namespace SCMiner
