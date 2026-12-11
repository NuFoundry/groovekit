// Window ordering where there's no AppKit. On Windows a plugin's window is a top-level window of
// the engine's own, which the window manager lets a background process show, raise and hide.

#include "WindowOrder.h"

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif

namespace gk
{

#if defined (_WIN32)

namespace
{
    /** The top-level window holding a native view (an HWND). */
    HWND windowOf (void* nativeView)
    {
        auto* view = static_cast<HWND> (nativeView);
        return view != nullptr ? GetAncestor (view, GA_ROOT) : nullptr;
    }
}

void runAsAccessory() {}

void prepareForSpaces (void*) {}

void orderFrontRegardless (void* nativeView)
{
    if (auto* window = windowOf (nativeView))
    {
        // Shown and raised over every app's windows without taking the keyboard from the UI. A
        // background process can't raise a window for good, so it's made topmost and let go again.
        ShowWindow (window, SW_SHOWNOACTIVATE);
        SetWindowPos (window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SetWindowPos (window, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

void orderOut (void* nativeView)
{
    if (auto* window = windowOf (nativeView))
        ShowWindow (window, SW_HIDE);
}

int orderedIndex (void* nativeView)
{
    auto* window = windowOf (nativeView);

    if (window == nullptr || ! IsWindowVisible (window))
        return -1;

    // The engine's visible top-level windows above this one, front to back.
    DWORD process = 0;
    GetWindowThreadProcessId (window, &process);
    int index = 0;

    for (auto* above = GetWindow (window, GW_HWNDPREV); above != nullptr; above = GetWindow (above, GW_HWNDPREV))
    {
        DWORD owner = 0;
        GetWindowThreadProcessId (above, &owner);

        if (owner == process && IsWindowVisible (above) && GetWindow (above, GW_OWNER) == nullptr)
            ++index;
    }

    return index;
}

#else

void runAsAccessory() {}
void prepareForSpaces (void*) {}
void orderFrontRegardless (void*) {}
void orderOut (void*) {}
int orderedIndex (void*) { return -1; }

#endif

} // namespace gk
