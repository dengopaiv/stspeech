# Cross-compiles a Windows stspeech.exe from Linux/WSL with mingw-w64.
#
#   cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake \
#         -DCMAKE_BUILD_TYPE=Release -DSTSPEECH_BUNDLE_SDL2=ON
#   cmake --build build-win --parallel
#
# Defaults to the 32-bit toolchain, which is the one Debian and Ubuntu install
# as gcc-mingw-w64-i686; the resulting exe runs on 64-bit Windows too.  For a
# native 64-bit build install gcc-mingw-w64-x86-64 and pass
# -DMINGW_TARGET=x86_64-w64-mingw32.

set(CMAKE_SYSTEM_NAME Windows)

if(NOT MINGW_TARGET)
    set(MINGW_TARGET i686-w64-mingw32)
endif()

if(MINGW_TARGET MATCHES "^x86_64")
    set(CMAKE_SYSTEM_PROCESSOR AMD64)
else()
    set(CMAKE_SYSTEM_PROCESSOR x86)
endif()

set(CMAKE_C_COMPILER   ${MINGW_TARGET}-gcc)
set(CMAKE_CXX_COMPILER ${MINGW_TARGET}-g++)
set(CMAKE_RC_COMPILER  ${MINGW_TARGET}-windres)

set(CMAKE_FIND_ROOT_PATH /usr/${MINGW_TARGET})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Fold libgcc and the threading runtime into the exe, so it depends on nothing
# but the system DLLs Windows already has.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static -static-libgcc")
