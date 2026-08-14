cmake_minimum_required(VERSION 3.10)
project(stspeech C)

set(CMAKE_C_STANDARD 99)

add_executable(stspeech
    # front end: text -> phonemes -> speech list
    main.c
    speech.c
    textrules.c
    phonemes.c
    speechlist.c

    # audio
    render.c
    audio.c
)

target_include_directories(stspeech PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# The two originals disagree on a couple of pronunciation rules - soft G most
# audibly.  The default follows the Atari ST; turn this on to reproduce
# STSPEECH.EXE byte for byte instead.  See "The two originals disagree".
option(ST_MATCH_WIN32_BUILD
       "Match STSPEECH.EXE rather than the Atari ST original" OFF)

if(ST_MATCH_WIN32_BUILD)
    target_compile_definitions(stspeech PRIVATE ST_MATCH_WIN32_BUILD)
endif()

if(MSVC)
    target_compile_definitions(stspeech PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(stspeech PRIVATE winmm)
else()
    # The 68000 transcription assumes MSVC's signed plain char.
    target_compile_options(stspeech PRIVATE -fsigned-char)
    target_link_libraries(stspeech PRIVATE m)
endif()

if(UNIX AND NOT APPLE)
    # Play through ALSA when it is available, otherwise fall back to whatever
    # WAV player the system provides.
    find_path(ALSA_INCLUDE_DIR alsa/asoundlib.h)
    find_library(ALSA_LIBRARY asound)

    if(ALSA_INCLUDE_DIR AND ALSA_LIBRARY)
        target_compile_definitions(stspeech PRIVATE ST_USE_ALSA)
        target_include_directories(stspeech PRIVATE ${ALSA_INCLUDE_DIR})
        target_link_libraries(stspeech PRIVATE ${ALSA_LIBRARY})
    else()
        message(STATUS "ALSA not found - using an external WAV player")
    endif()
endif()
