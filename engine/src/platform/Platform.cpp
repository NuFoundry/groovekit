#include "Platform.h"

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <stdlib.h>
#else
 #include <cerrno>
 #include <signal.h>
 #include <stdlib.h>
 #include <unistd.h>
#endif

namespace gk::platform
{

int processId()
{
   #if defined (_WIN32)
    return static_cast<int> (GetCurrentProcessId());
   #else
    return static_cast<int> (getpid());
   #endif
}

bool isProcessRunning (int pid)
{
   #if defined (_WIN32)
    auto* process = OpenProcess (PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD> (pid));

    if (process == nullptr)
        return GetLastError() == ERROR_ACCESS_DENIED;   // there, but another user's

    DWORD code = 0;
    const bool running = GetExitCodeProcess (process, &code) != 0 && code == STILL_ACTIVE;
    CloseHandle (process);
    return running;
   #else
    // Signal 0 checks without sending anything; only "no such process" means it's gone.
    return kill (pid, 0) == 0 || errno != ESRCH;
   #endif
}

void setEnvironment (const std::string& name, const std::string* value)
{
   #if defined (_WIN32)
    _putenv_s (name.c_str(), value != nullptr ? value->c_str() : "");
   #else
    if (value != nullptr)
        setenv (name.c_str(), value->c_str(), 1);
    else
        unsetenv (name.c_str());
   #endif
}

} // namespace gk::platform
