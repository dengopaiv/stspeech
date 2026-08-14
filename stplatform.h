/*
 * stplatform.h - compiler shims for the Atari ST transcription.
 *
 * The files under 68k/ are a literal transcription of the original 68000
 * assembler, so they are written against the MSVC sized type names.  Those
 * names are kept as-is and made available everywhere else, rather than
 * rewriting the transcription and losing the line-by-line correspondence
 * with the disassemblies in original/.
 */

#ifndef ST_PLATFORM_H
#define ST_PLATFORM_H

#include <limits.h>

/*
 * __int8 and friends are MSVC keywords, which is why the sources can say
 * "unsigned __int8".  They therefore have to be macros rather than typedefs
 * to keep working elsewhere.  MSVC's plain __int8 is signed, so the build
 * forces a signed char on the compilers where that is not already true.
 */
#if !defined(_MSC_VER)

#define __int8  char
#define __int16 short
#define __int32 int
#define __int64 long long

#if CHAR_MIN == 0
#error "build with -fsigned-char: the 68000 transcription assumes signed char"
#endif

#endif /* !_MSC_VER */

/*
 * Spelt exactly as windows.h spells them, so a translation unit that pulls in
 * both still compiles.
 */
typedef unsigned char UINT8;
typedef signed char INT8;
typedef unsigned short UINT16;
typedef short INT16;
typedef unsigned int UINT32;
typedef int INT32;

#endif /* ST_PLATFORM_H */
