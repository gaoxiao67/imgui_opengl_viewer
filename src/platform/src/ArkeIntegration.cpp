#include "viewer/platform/ArkeIntegration.h"

#include "ArkeProtocol.h"
#include "viewer/core/PathText.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <stdexcept>
#include <string>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#include <cstdlib>
#endif

namespace viewer::platform {
namespace {

using Json = nlohmann::json;

[[nodiscard]] Json parseReply(std::string_view text) {
    Json reply = Json::parse(text);
    if (!reply.is_object() || reply.value("v", 0) != 1) {
        throw std::runtime_error("Unsupported Arke reply.");
    }
    if (const auto error = reply.find("error"); error != reply.end()) {
        throw std::runtime_error(error->value("message", std::string("Unknown Arke error.")));
    }
    return reply;
}

[[nodiscard]] const Json* activeChild(const Json& parent, const char* key) {
    const auto children = parent.find(key);
    if (children == parent.end() || !children->is_array()) {
        return nullptr;
    }
    const auto child = std::find_if(children->begin(), children->end(), [](const Json& item) {
        return item.is_object() && item.value("active", false);
    });
    return child != children->end() ? &*child : nullptr;
}

#if defined(_WIN32)
constexpr wchar_t kArkeWindowClass[] = L"ArkeWindow";
constexpr wchar_t kReplyWindowClass[] = L"ImguiOpenGLViewer.ArkeReply";
constexpr ULONG_PTR kArkeMessage = 0x454B5241;
constexpr DWORD kMaxReplyBytes = 16 * 1024 * 1024;

struct ArkeReply {
    std::string text;
};

LRESULT CALLBACK replyWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    } else if (message == WM_COPYDATA) {
        auto* reply = reinterpret_cast<ArkeReply*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        const auto* data = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
        if (reply && reply->text.empty() && data && data->dwData == kArkeMessage &&
            data->lpData && data->cbData > 0 && data->cbData <= kMaxReplyBytes) {
            try {
                reply->text.assign(static_cast<const char*>(data->lpData), data->cbData);
                return TRUE;
            } catch (...) {
                return FALSE;
            }
        }
        return FALSE;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

[[nodiscard]] std::string askArke(HWND arke, std::string request) {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    static const ATOM windowClass = [instance] {
        WNDCLASSW wc{};
        wc.lpfnWndProc = replyWindowProc;
        wc.hInstance = instance;
        wc.lpszClassName = kReplyWindowClass;
        return RegisterClassW(&wc);
    }();
    if (!windowClass) {
        throw std::runtime_error("Could not register the Arke reply receiver.");
    }
    ArkeReply reply;
    const HWND receiver = CreateWindowExW(0, kReplyWindowClass, L"", 0, 0, 0, 0, 0,
                                         HWND_MESSAGE, nullptr, instance, &reply);
    if (!receiver) {
        throw std::runtime_error("Could not create the Arke reply receiver.");
    }
    COPYDATASTRUCT data{kArkeMessage, static_cast<DWORD>(request.size()), request.data()};
    DWORD_PTR accepted = 0;
    // Allow re-entry: Arke sends its reply before returning from this call.
    const auto delivered = SendMessageTimeoutW(
        arke, WM_COPYDATA, reinterpret_cast<WPARAM>(receiver), reinterpret_cast<LPARAM>(&data),
        SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT, 1000, &accepted);
    DestroyWindow(receiver);
    if (!delivered || !accepted || reply.text.empty()) {
        throw std::runtime_error(
            "Arke did not reply. Check its version and run both apps at the same privilege level.");
    }
    return reply.text;
}

void launchArke(const std::filesystem::path& directory) {
    const wchar_t* localAppData = _wgetenv(L"LOCALAPPDATA");
    const std::filesystem::path exe = localAppData
        ? std::filesystem::path(localAppData) / L"Programs" / L"Arke" / L"arke.exe"
        : std::filesystem::path{};
    std::error_code error;
    if (!std::filesystem::is_regular_file(exe, error)) {
        throw std::runtime_error("Arke was not found in its default install directory. Open Arke manually first.");
    }

    // The final dot keeps a drive-root argument from ending in an escaped quote.
    const std::wstring argument = L"\"" + (directory / L".").wstring() + L"\"";
    const auto result = ShellExecuteW(nullptr, L"open", exe.c_str(), argument.c_str(),
                                      exe.parent_path().c_str(), SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32) {
        throw std::runtime_error("Could not start Arke.");
    }
}
#endif

}  // namespace

std::vector<std::filesystem::path> detail::parseArkeSelection(std::string_view text) {
    const Json reply = parseReply(text);
    const Json* window = activeChild(reply, "windows");
    const Json* tab = window ? activeChild(*window, "tabs") : nullptr;
    const Json* pane = tab ? activeChild(*tab, "panes") : nullptr;
    if (!pane) {
        return {};
    }
    const auto selection = pane->find("selection");
    if (selection == pane->end() || !selection->is_array()) {
        return {};
    }
    std::vector<std::filesystem::path> paths;
    for (const Json& entry : *selection) {
        if (!entry.is_string()) {
            continue;
        }
        const auto& name = entry.get_ref<const std::string&>();
        if (name.find("://") != std::string::npos || name.find('\0') != std::string::npos) {
            continue;
        }
        auto path = core::pathFromUtf8(name);
        std::string extension = core::pathToUtf8(path.extension());
        for (char& ch : extension) {
            if (ch >= 'A' && ch <= 'Z') {
                ch = static_cast<char>(ch - 'A' + 'a');
            }
        }
        if (path.is_absolute() && (extension == ".svg" || extension == ".txt")) {
            paths.push_back(std::move(path));
        }
    }
    return paths;
}

void openDirectoryInArke(const std::filesystem::path& directory) {
#if defined(_WIN32)
    if (const HWND arke = FindWindowW(kArkeWindowClass, nullptr)) {
        const Json request = {{"v", 1}, {"cmd", "open"}, {"path", core::pathToUtf8(directory)}};
        if (!parseReply(askArke(arke, request.dump())).value("ok", false)) {
            throw std::runtime_error("Arke did not accept the folder.");
        }
    } else {
        launchArke(directory);
    }
#else
    (void)directory;
    throw std::runtime_error("Arke integration is only available on Windows.");
#endif
}

std::vector<std::filesystem::path> selectedArkeSceneFiles() {
#if defined(_WIN32)
    const HWND arke = FindWindowW(kArkeWindowClass, nullptr);
    if (!arke) {
        throw std::runtime_error("Open a folder in Arke and select SVG or TXT files first.");
    }
    auto paths = detail::parseArkeSelection(askArke(arke, R"({"v":1,"cmd":"state"})"));
    std::erase_if(paths, [](const std::filesystem::path& path) {
        std::error_code error;
        return std::filesystem::is_directory(path, error);
    });
    return paths;
#else
    throw std::runtime_error("Arke integration is only available on Windows.");
#endif
}

}  // namespace viewer::platform
