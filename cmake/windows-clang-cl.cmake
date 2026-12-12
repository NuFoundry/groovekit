# Compiles the Windows version on another system, to catch compile errors before CI does:
# clang-cl with the Windows SDK and C run-time unpacked by xwin (https://github.com/Jake-Shadle/xwin).
#
# See "Checking the Windows build on a Mac" in docs/development.md. What it builds isn't shipped:
# releases are built with MSVC on Windows.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

if(NOT DEFINED ENV{XWIN_DIR})
    message(FATAL_ERROR "Set XWIN_DIR to the folder xwin unpacked the Windows SDK and C run-time into")
endif()
file(TO_CMAKE_PATH "$ENV{XWIN_DIR}" XWIN_DIR)

find_program(GK_CLANG_CL clang-cl HINTS /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin REQUIRED)
get_filename_component(GK_LLVM_BIN "${GK_CLANG_CL}" DIRECTORY)

set(CMAKE_C_COMPILER "${GK_CLANG_CL}")
set(CMAKE_CXX_COMPILER "${GK_CLANG_CL}")
set(CMAKE_C_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_AR "${GK_LLVM_BIN}/llvm-lib")
set(CMAKE_RC_COMPILER "${GK_LLVM_BIN}/llvm-rc")
set(CMAKE_MT "${GK_LLVM_BIN}/llvm-mt")
find_program(GK_LLD_LINK lld-link HINTS "${GK_LLVM_BIN}" /opt/homebrew/opt/lld/bin /usr/local/opt/lld/bin)
if(GK_LLD_LINK)
    set(CMAKE_LINKER "${GK_LLD_LINK}")
else()
    # Enough to configure and to compile every source file.
    set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
endif()

set(gk_includes "")
foreach(dir crt/include sdk/include/ucrt sdk/include/um sdk/include/shared sdk/include/winrt sdk/include/cppwinrt)
    string(APPEND gk_includes " /imsvc \"${XWIN_DIR}/${dir}\"")
endforeach()
set(CMAKE_C_FLAGS_INIT "${gk_includes}")
# (Templates are checked when they're used, as MSVC does: JUCE has one that is never used.)
set(CMAKE_CXX_FLAGS_INIT "${gk_includes} -fdelayed-template-parsing")
set(CMAKE_RC_FLAGS_INIT "/I \"${XWIN_DIR}/sdk/include/um\" /I \"${XWIN_DIR}/sdk/include/shared\" /I \"${XWIN_DIR}/sdk/include/ucrt\" /I \"${XWIN_DIR}/crt/include\"")

set(gk_libs "/libpath:\"${XWIN_DIR}/crt/lib/x86_64\" /libpath:\"${XWIN_DIR}/sdk/lib/um/x86_64\" /libpath:\"${XWIN_DIR}/sdk/lib/ucrt/x86_64\"")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${gk_libs}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${gk_libs}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${gk_libs}")

# xwin leaves out the debug C run-time, which CMake's own checks would otherwise link to.
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
