// The whole-file read and write of WholeFile.h, written once for the core's
// readers and writers of their own files.
#include "WholeFile.h"

#include <fstream>
#include <iterator>

namespace SCMiner {
namespace WholeFile {

bool read(const std::filesystem::path& file, std::string& out) {
    std::ifstream in(file, std::ios::binary);
    if (!in.is_open()) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

std::string readUpTo(const std::filesystem::path& file, std::size_t limit) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    std::string text;
    char buffer[1 << 15];
    while (in && text.size() <= limit) {
        in.read(buffer, sizeof buffer);
        text.append(buffer, static_cast<std::size_t>(in.gcount()));
    }
    return text.size() > limit ? std::string() : text;
}

bool write(const std::filesystem::path& file, std::string_view text) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    return !out.fail();
}

}  // namespace WholeFile
}  // namespace SCMiner
