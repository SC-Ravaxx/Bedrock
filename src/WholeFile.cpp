// The whole-file read and write of WholeFile.h, written once for the core's
// readers and writers of their own files.
#include "WholeFile.h"

#include <fstream>
#include <iterator>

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

bool replace(const std::filesystem::path& file, std::string_view text) {
    std::filesystem::path fresh = file;
    fresh += ".new";
    std::error_code ec;
    if (!write(fresh, text)) {
        std::filesystem::remove(fresh, ec);
        return false;
    }
    std::filesystem::rename(fresh, file, ec);
    return !ec;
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
    std::filesystem::path fresh = file;
    fresh += ".new";
    {
        std::ofstream written(fresh, std::ios::binary | std::ios::trunc);
        if (!written.is_open()) return false;
        written.write(sealed.data(), (std::streamsize)sealed.size());
        if (!written) return false;
    }
    std::error_code ec;
#ifndef _WIN32
    // the owner alone may read it
    std::filesystem::permissions(fresh, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
                                 std::filesystem::perm_options::replace, ec);
#endif
    std::filesystem::rename(fresh, file, ec);
    return !ec;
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
