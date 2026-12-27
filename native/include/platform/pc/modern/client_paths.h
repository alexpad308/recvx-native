#pragma once
#include <windows.h>
#include <filesystem>
#include <system_error>

namespace recvx::paths {
inline std::filesystem::path executable_dir() {
    wchar_t path[32768];
    const DWORD n = GetModuleFileNameW(nullptr, path, 32768);
    if (!n || n >= 32768)
        throw std::system_error(GetLastError(), std::system_category(), "Cannot locate executable");
    return std::filesystem::path(path).parent_path();
}

// A packaged client must never borrow missing files from a parent checkout.
inline std::filesystem::path asset(const std::filesystem::path &relative) {
    auto root = executable_dir();
#ifdef RECVX_DISTRIBUTION
    std::error_code ec;
    const auto file = root / relative;
    return std::filesystem::is_regular_file(file, ec) ? file : std::filesystem::path{};
#else
    const auto tree = *relative.begin();
    for (unsigned depth = 0; depth < 10 && !root.empty(); ++depth) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(root / relative, ec)) return root / relative;
        if (tree == L"movies") {
            const auto movie = root / L"movies/release" / relative.lexically_relative(L"movies/hd");
            if (std::filesystem::is_regular_file(movie, ec)) return movie;
        }
        const auto installed = root / L"source/runtime" / relative;
        if (std::filesystem::is_regular_file(installed, ec)) return installed;
        if (tree == L"fonts") {
            for (const auto &native : {root / L"native", root / L"source/private/native"}) {
                const auto font = native / L"resources" / relative;
                if (std::filesystem::is_regular_file(font, ec)) return font;
            }
        }
        if (root == root.parent_path()) break;
        root = root.parent_path();
    }
    return {};
#endif
}
}
