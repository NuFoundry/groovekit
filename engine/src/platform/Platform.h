#pragma once

#include <string>

namespace gk::platform
{

/** This process's id, as engines register themselves and clients look them up. */
int processId();

/** Whether a process with this id is running. */
bool isProcessRunning (int pid);

/** Sets an environment variable for this process, or removes it (for the tests). */
void setEnvironment (const std::string& name, const std::string* value);

} // namespace gk::platform
