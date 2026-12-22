// The whole-file read and write of WholeFile.h, written once for the core's
// readers and writers of their own files.
#include "WholeFile.h"

#include <fstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>
#pragma comment(lib, "crypt32.lib")
#endif

namespace SCMiner {
namespace WholeFile {

bool read(const std::filesystem::path& file, std::string& out) {
    // a folder in the file's place opens on Linux and throws at the first read
    std::error_code error;
    if (std::filesystem::is_directory(file, error)) return false;
    std::ifstream in(file, std::ios::binary);
    if (!in.is_open()) return false;
    std::string text;
    char buffer[1 << 15];
    while (in) {
        in.read(buffer, sizeof buffer);
        text.append(buffer, static_cast<std::size_t>(in.gcount()));
    }
    if (in.bad()) return false;
    out = std::move(text);
    return true;
}

bool readUpTo(const std::filesystem::path& file, std::size_t limit, std::string& out) {
    // the size first: a file far over the limit is not read at all
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error) || std::filesystem::file_size(file, error) > limit || error) {
        return false;
    }
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    std::string text;
    char buffer[1 << 15];
    // a piece past the limit at most, should the file grow while it is read
    while (in && text.size() <= limit) {
        in.read(buffer, sizeof buffer);
        text.append(buffer, static_cast<std::size_t>(in.gcount()));
    }
    if (in.bad() || text.size() > limit) return false;
    out = std::move(text);
    return true;
}

std::string readUpTo(const std::filesystem::path& file, std::size_t limit) {
    std::string text;
    readUpTo(file, limit, text);
    return text;
}

bool write(const std::filesystem::path& file, std::string_view text) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.close();
    return !out.fail();
}

bool replace(const std::filesystem::path& file, std::string_view text, bool ownerOnly) {
    std::filesystem::path fresh = file;
    fresh += ".new";
    std::error_code ec;
    if (!write(fresh, text)) {
        std::filesystem::remove(fresh, ec);
        return false;
    }
#ifndef _WIN32
    if (ownerOnly) {
        std::filesystem::permissions(fresh, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
                                     std::filesystem::perm_options::replace, ec);
    }
#else
    (void)ownerOnly;
#endif
    std::filesystem::rename(fresh, file, ec);
    return !ec;
}

std::string textMode(std::string_view text) {
#ifdef _WIN32
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c == '\n') out += '\r';
        out += c;
    }
    return out;
#else
    return std::string(text);
#endif
}

bool writeSealed(const std::filesystem::path& file, const std::string& secret) {
    std::string sealed;
#ifdef _WIN32
    DATA_BLOB in{(DWORD)secret.size(), (BYTE*)const_cast<char*>(secret.data())};
    DATA_BLOB out{};
    if (!CryptProtectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    sealed.assign((const char*)out.pbData, out.cbData);
    LocalFree(out.pbData);
#else
    sealed = secret;
#endif
    return replace(file, sealed, true);
}

std::string readSealed(const std::filesystem::path& file) {
    std::string sealed;
    if (!read(file, sealed) || sealed.empty()) return "";
#ifdef _WIN32
    DATA_BLOB in{(DWORD)sealed.size(), (BYTE*)sealed.data()};
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return "";
    std::string secret((const char*)out.pbData, out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return secret;
#else
    return sealed;
#endif
}

}  // namespace WholeFile
}  // namespace SCMiner
