#include "Application.h"

#include <cstdlib>
#include <exception>
#include <iostream>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {

int runViewer(int argc, char** argv) {
    try {
        viewer::app::Application application;
        return application.run(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << "Fatal error: " << error.what() << '\n';
#if defined(_WIN32)
        OutputDebugStringA("Fatal error: ");
        OutputDebugStringA(error.what());
        OutputDebugStringA("\n");
#endif
        return 1;
    }
}

}  // namespace

#if defined(_WIN32)
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return runViewer(__argc, __argv);
}
#else
int main(int argc, char** argv) {
    return runViewer(argc, argv);
}
#endif
