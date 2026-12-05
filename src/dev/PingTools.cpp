// --pingwav <file.wav>: the bytes of the ping for a target ore (TargetPing.h)
// written to a file, to be measured there. Nothing here plays. With no file
// named it says so and ends - main.cpp sends the option here either way.
#ifdef BEDROCK_DEV_TOOLS

#include "DevCommands.h"

#include "TargetPing.h"

#include <fstream>
#include <iostream>

int runPingWav(const std::string& file) {
    if (file.empty() || file[0] == '-') {
        std::cout << "--pingwav <file.wav>: no file named, nothing written" << std::endl;
        return 2;
    }
    const std::vector<unsigned char>& bytes = SCMiner::TargetPing::wav();
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), (std::streamsize)bytes.size());
    out.close();
    if (!out) {
        std::cout << "--pingwav: could not write " << file << std::endl;
        return 1;
    }
    std::cout << "--pingwav: " << bytes.size() << " bytes in " << file << std::endl;
    return 0;
}

#endif  // BEDROCK_DEV_TOOLS
