// A file read or written whole as one string, the plain way, for the files
// Bedrock keeps itself and the game's text files it reads at rest. Not for
// the game's files while it may hold them open: GameFiles' readShared reads
// with Windows' share flags and a limit of its own.
#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace SCMiner {
namespace WholeFile {

// Every byte of the file into `out`; false, and `out` as it was, where the
// file does not open
bool read(const std::filesystem::path& file, std::string& out);

// Every byte of a file of at most `limit` bytes; "" where it does not open
// or is longer
std::string readUpTo(const std::filesystem::path& file, std::size_t limit);

// `text` as the whole file; false where it does not open or a byte of it is
// not written - the flush at the close included, where a full disk shows
bool write(const std::filesystem::path& file, std::string_view text);
// ...written beside it first and then put in its place: a reader never meets
// it half written, and where it cannot be written the file stays as it was.
// `ownerOnly`: under Linux its owner's alone to read before it is in place
bool replace(const std::filesystem::path& file, std::string_view text, bool ownerOnly = false);

// The bytes a stream opened without std::ios::binary writes for `text`: each
// \n as \r\n under Windows, as it is under Linux. For the files Bedrock has
// always written in that mode, so that their bytes stay.
std::string textMode(std::string_view text);

// A secret as the whole file, sealed to the Windows account with DPAPI
// (under Linux as it is, the file readable by its owner alone), put in
// place as replace() does: a file half written is never read.
bool writeSealed(const std::filesystem::path& file, const std::string& secret);
// ...read back and opened; "" where there is none, or it does not open
std::string readSealed(const std::filesystem::path& file);

}  // namespace WholeFile
}  // namespace SCMiner
