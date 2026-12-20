cmake_minimum_required(VERSION 3.16)

# The version lives in src/version.h and nowhere else; the release workflow
# reads the same define.  Only the numeric part goes to project(), which will
# not accept a pre-release suffix.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/version.h" ST_VERSION_HEADER)
string(REGEX MATCH "#[ \t]*define[ \t]+ST_VERSION[ \t]+\"([^\"]+)\""
       ST_VERSION_MATCH "${ST_VERSION_HEADER}")
set(STSPEECH_VERSION "${CMAKE_MATCH_1}")

if(NOT STSPEECH_VERSION)
    message(FATAL_ERROR "no ST_VERSION define found in src/version.h")
endif()

string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" STSPEECH_VERSION_NUMERIC
       "${STSPEECH_VERSION}")

if(NOT STSPEECH_VERSION_NUMERIC)
    message(FATAL_ERROR
            "ST_VERSION \"${STSPEECH_VERSION}\" in src/version.h is not "
            "MAJOR.MINOR.PATCH")
endif()

project(stspeech VERSION ${STSPEECH_VERSION_NUMERIC} LANGUAGES C)

message(STATUS "stspeech ${STSPEECH_VERSION}")

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# The two originals disagree on a couple of pronunciation rules - soft G most
# audibly.  The default follows the Atari ST; turn this on to reproduce
# STSPEECH.EXE byte for byte instead.  See "The two originals disagree".
option(ST_MATCH_WIN32_BUILD
       "Match STSPEECH.EXE rather than the Atari ST original" OFF)

# Which oscillator the renderer runs.  ON uses the Atari ST's own wave table,
# lifted from STSPEECH.TOS; OFF uses stspeech.exe's runtime sin() table, which
# is sample exact against STSPEECH.EXE.  See "Two oscillators" in the README.
option(ST_SINE_LUT
       "Use the Atari ST's wave table rather than stspeech.exe's sin() table" ON)

# Build SDL2 from source and link it statically rather than using whatever is
# installed.  This is what the release workflow does, so that the binaries it
# publishes do not need SDL2 present on the machine that runs them.
option(STSPEECH_BUNDLE_SDL2
       "Download and statically link SDL2 instead of using the system one" OFF)

set(SDL2_RELEASE 2.32.10)
set(SDL2_SHA256 5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165)

# ------------------------------------------------------------------
# SDL2
# ------------------------------------------------------------------

set(ST_SDL2_TARGET "")

if(NOT STSPEECH_BUNDLE_SDL2)
    find_package(SDL2 CONFIG QUIET)

    if(TARGET SDL2::SDL2)
        set(ST_SDL2_TARGET SDL2::SDL2)
    elseif(TARGET SDL2::SDL2-static)
        set(ST_SDL2_TARGET SDL2::SDL2-static)
    elseif(SDL2_FOUND)
        # An older config package that only sets the variables.
        add_library(stspeech_sdl2 INTERFACE)
        target_include_directories(stspeech_sdl2 INTERFACE ${SDL2_INCLUDE_DIRS})
        target_link_libraries(stspeech_sdl2 INTERFACE ${SDL2_LIBRARIES})
        set(ST_SDL2_TARGET stspeech_sdl2)
    else()
        find_package(PkgConfig QUIET)

        if(PKG_CONFIG_FOUND)
            pkg_check_modules(SDL2PC QUIET IMPORTED_TARGET sdl2)

            if(TARGET PkgConfig::SDL2PC)
                set(ST_SDL2_TARGET PkgConfig::SDL2PC)
            endif()
        endif()
    endif()

    if(ST_SDL2_TARGET)
        message(STATUS "Using the system SDL2 (${ST_SDL2_TARGET})")
    else()
        message(STATUS "No system SDL2 found - building it from source")
    endif()
endif()

if(NOT ST_SDL2_TARGET)
    include(FetchContent)

    # Audio, threads and timers are all this needs; the rest of SDL is just
    # build time.
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_STATIC_PIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_UNINSTALL ON CACHE BOOL "" FORCE)
    set(SDL_VIDEO OFF CACHE BOOL "" FORCE)
    set(SDL_RENDER OFF CACHE BOOL "" FORCE)
    set(SDL_JOYSTICK OFF CACHE BOOL "" FORCE)
    set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
    set(SDL_HIDAPI OFF CACHE BOOL "" FORCE)
    set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
    set(SDL_POWER OFF CACHE BOOL "" FORCE)
    set(SDL_LOCALE OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(SDL2
        URL https://github.com/libsdl-org/SDL/releases/download/release-${SDL2_RELEASE}/SDL2-${SDL2_RELEASE}.tar.gz
        URL_HASH SHA256=${SDL2_SHA256})

    FetchContent_MakeAvailable(SDL2)

    set(ST_SDL2_TARGET SDL2::SDL2-static)
endif()

# ------------------------------------------------------------------
# stspeech
# ------------------------------------------------------------------

add_executable(stspeech
    # front end: text -> phonemes -> speech list
    src/main.c
    src/speech.c
    src/textrules.c
    src/phonemes.c
    src/speechlist.c

    # audio
    src/render.c
    src/audio.c
)

target_include_directories(stspeech PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(stspeech PRIVATE ${ST_SDL2_TARGET})

if(ST_MATCH_WIN32_BUILD)
    target_compile_definitions(stspeech PRIVATE ST_MATCH_WIN32_BUILD)
endif()

target_compile_definitions(stspeech PRIVATE ST_SINE_LUT=$<BOOL:${ST_SINE_LUT}>)

if(MSVC)
    target_compile_definitions(stspeech PRIVATE _CRT_SECURE_NO_WARNINGS)

    # Statically linked SDL2 pulls in the C runtime, so match it.
    if(STSPEECH_BUNDLE_SDL2 OR TARGET SDL2::SDL2-static)
        set_property(TARGET stspeech PROPERTY
                     MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
else()
    # The 68000 transcription assumes MSVC's signed plain char.
    target_compile_options(stspeech PRIVATE -fsigned-char)

    #
    # render.c is only sample exact if a double behaves like a double.  On
    # 32-bit x86 the x87 registers are 80 bits wide, and GCC's default for a
    # -std=gnu* dialect is -fexcess-precision=fast, which lets it keep the
    # oscillator phase in a register at extended precision instead of rounding
    # it at every step.  That drifts from what the original computes and comes
    # out as the odd sample off by one.
    #
    # Asking for ISO C semantics costs nothing anywhere else: on x86-64, ARM
    # and any other SSE/NEON target there is no excess precision to discard
    # and the generated code is identical.
    #
    include(CheckCCompilerFlag)
    check_c_compiler_flag(-fexcess-precision=standard ST_HAVE_EXCESS_PRECISION)

    if(ST_HAVE_EXCESS_PRECISION)
        target_compile_options(stspeech PRIVATE -fexcess-precision=standard)
    endif()

    target_link_libraries(stspeech PRIVATE m)
endif()

install(TARGETS stspeech RUNTIME DESTINATION .)

# ------------------------------------------------------------------
# stspeech_api: the engine as a shared library, for nvda/ and the checks
# ------------------------------------------------------------------
#
# The same pipeline as the program above minus main.c, speech.c and the SDL
# playback, plus src/stspeech_api.c in front of it.  No SDL: the caller
# plays the audio.  See src/stspeech_api.h and docs/nvda-and-gui.md.
#
# It honours ST_MATCH_WIN32_BUILD and ST_SINE_LUT exactly as the program
# does, so a library and a program built from one configuration say every
# line the same way - tools/test_api.py checks that byte for byte.
option(STSPEECH_BUILD_API
       "Build the stspeech_api shared library used by the NVDA add-on" ON)

if(STSPEECH_BUILD_API)
    add_library(stspeech_api SHARED
        src/stspeech_api.c
        src/stspeech_numbers.c
        src/textrules.c
        src/phonemes.c
        src/speechlist.c
        src/render.c
    )

    target_include_directories(stspeech_api PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

    # The library is new code, so it gets the house standard; the engine
    # sources it compiles are C99 and build unchanged as C17.
    set_target_properties(stspeech_api PROPERTIES
        C_STANDARD 17
        C_STANDARD_REQUIRED ON
        C_VISIBILITY_PRESET hidden
        PREFIX "")

    if(ST_MATCH_WIN32_BUILD)
        target_compile_definitions(stspeech_api PRIVATE ST_MATCH_WIN32_BUILD)
    endif()

    # STSPEECH_API_BUILD exports the functions; only the library defines it.
    target_compile_definitions(stspeech_api PRIVATE
        STSPEECH_API_BUILD
        ST_SINE_LUT=$<BOOL:${ST_SINE_LUT}>)

    if(MSVC)
        target_compile_definitions(stspeech_api PRIVATE _CRT_SECURE_NO_WARNINGS)

        # The C runtime goes inside the DLL, so neither NVDA nor Python has
        # to supply a matching one.
        set_property(TARGET stspeech_api PROPERTY
                     MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    else()
        target_compile_options(stspeech_api PRIVATE -fsigned-char)

        if(ST_HAVE_EXCESS_PRECISION)
            target_compile_options(stspeech_api PRIVATE -fexcess-precision=standard)
        endif()

        target_link_libraries(stspeech_api PRIVATE m)
    endif()

    install(TARGETS stspeech_api RUNTIME DESTINATION . LIBRARY DESTINATION .)
endif()

# ------------------------------------------------------------------
# stspeech_gui: the Windows GUI, gui-native/
# ------------------------------------------------------------------
#
# One executable with the engine compiled in, the C runtime linked
# statically and no other files: it runs on a bare Windows.  64-bit only, on
# purpose - no 32-bit build of it is wanted - and only with MSVC, the one
# compiler it has been tested with.  It is C++ because it is a Win32
# GUI; the engine it links is the same C as everywhere else.
if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    option(STSPEECH_BUILD_GUI "Build the native Windows GUI" ON)
else()
    set(STSPEECH_BUILD_GUI OFF)
endif()

if(STSPEECH_BUILD_GUI)
    enable_language(CXX)
    enable_language(RC)

    add_executable(stspeech_gui WIN32
        gui-native/stspeech_gui.cpp
        gui-native/stspeech_gui.rc
        gui-native/stspeech_gui.manifest
        src/stspeech_api.c
        src/stspeech_numbers.c
        src/textrules.c
        src/phonemes.c
        src/speechlist.c
        src/render.c
    )

    target_include_directories(stspeech_gui PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/gui-native)

    set_target_properties(stspeech_gui PROPERTIES
        C_STANDARD 17
        C_STANDARD_REQUIRED ON
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON)

    target_compile_definitions(stspeech_gui PRIVATE
        UNICODE _UNICODE
        ST_SINE_LUT=$<BOOL:${ST_SINE_LUT}>)

    if(ST_MATCH_WIN32_BUILD)
        target_compile_definitions(stspeech_gui PRIVATE ST_MATCH_WIN32_BUILD)
    endif()

    target_link_libraries(stspeech_gui PRIVATE
        user32 gdi32 comctl32 comdlg32 winmm normaliz shell32)

    target_compile_definitions(stspeech_gui PRIVATE _CRT_SECURE_NO_WARNINGS)
    # On the file, not the target: the Visual Studio generator would give the
    # C sources the same flags.
    set_source_files_properties(gui-native/stspeech_gui.cpp PROPERTIES
        COMPILE_OPTIONS "/W4;/EHsc;/utf-8")
    set_property(TARGET stspeech_gui PROPERTY
                 MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

    install(TARGETS stspeech_gui RUNTIME DESTINATION .)
endif()
