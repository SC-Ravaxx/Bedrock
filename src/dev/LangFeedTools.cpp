// --langfeed <index file or url> <data folder> <code>: the app's look at the
// server's language files (LangFeed.h) once, into a data folder of the
// caller's, its console lines printed. Paths in full: Bedrock works from the
// exe's folder.
#include "DevCommands.h"

#include "AppPaths.h"
#include "LangFeed.h"

#include <iostream>

#ifdef BEDROCK_DEV_TOOLS
int runLangFeed(const std::string& index, const std::string& dataFolder, const std::string& code) {
    namespace LangFeed = SCMiner::LangFeed;
    const LangFeed::Outcome out =
        LangFeed::look(index, code, dataFolder, SCMiner::AppPaths::program(), LangFeed::trustedKeys(),
                       LangFeed::overWeb());
    for (const std::string& line : out.lines) std::cout << line << std::endl;
    return 0;
}
#endif
