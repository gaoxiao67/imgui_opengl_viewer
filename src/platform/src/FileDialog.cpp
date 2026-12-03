#include "viewer/platform/FileDialog.h"

#if defined(_WIN32)
#include <windows.h>
#include <commdlg.h>

#include <array>
#include <cwchar>
#include <sstream>
#include <stdexcept>
#include <string>
#endif

namespace viewer::platform {

std::vector<std::filesystem::path> pickSceneFiles(
    void* ownerWindow,
    const std::filesystem::path& initialDirectory) {
#if defined(_WIN32)
    std::array<wchar_t, 65536> fileBuffer{};
    constexpr wchar_t filter[] =
        L"Scene files (*.svg;*.txt)\0*.svg;*.txt\0SVG files (*.svg)\0*.svg\0"
        L"Triangle text files (*.txt)\0*.txt\0\0";
    const std::wstring initialPath = initialDirectory.wstring();

    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = static_cast<HWND>(ownerWindow);
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = fileBuffer.data();
    dialog.nMaxFile = static_cast<DWORD>(fileBuffer.size());
    dialog.lpstrTitle = L"Open SVG or triangle TXT files";
    dialog.lpstrInitialDir = initialPath.empty() ? nullptr : initialPath.c_str();
    dialog.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST |
                   OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&dialog) == FALSE) {
        const DWORD error = CommDlgExtendedError();
        if (error == 0) {
            return {};
        }
        std::ostringstream message;
        message << "File dialog failed with Windows error 0x" << std::hex << error;
        throw std::runtime_error(message.str());
    }

    std::vector<std::filesystem::path> paths;
    const wchar_t* cursor = fileBuffer.data();
    const std::filesystem::path firstEntry(cursor);
    cursor += std::wcslen(cursor) + 1;
    if (*cursor == L'\0') {
        paths.push_back(firstEntry);
        return paths;
    }

    const std::filesystem::path directory = firstEntry;
    while (*cursor != L'\0') {
        paths.push_back(directory / std::filesystem::path(cursor));
        cursor += std::wcslen(cursor) + 1;
    }
    return paths;
#else
    (void)ownerWindow;
    (void)initialDirectory;
    return {};
#endif
}

}  // namespace viewer::platform
