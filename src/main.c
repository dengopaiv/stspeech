/*
 * main.c - command line front end.
 *
 * Reads a line at a time from stdin and says it.  "q" on its own quits.
 */

#include "audio.h"
#include "speech.h"
#include "version.h"

#include <stdio.h>
#include <string.h>

static const char *kBanner = "MC68000/AY-3-8910 SPEECH SYNTHERSIZER V:2.0\n"
                             "Copyright 1986 A.D.BEVERIDGE & M.N.DAY\n"
                             "ALL RIGHTS RESERVED.\n";

static const char *kAbout = "Atari Speech Synthesizer " ST_VERSION "\n"
                            "Synthesizer by A.D.Beveridge & M.N.Day\n\n";

static const char *kUsage = " [Arguments] \n"
                            "Arguments:\n"
                            " -V        Show some additional Information\n"
                            " -H        Help\n"
                            " -W        Save output File STSPEECH.WAV\n\n";

int main(int argc, char *argv[])
{
	char buf[256];
	char *ret;
	int i;

	for (i = 1; i < argc; i++)
	{
		if (argv[i][0] != '-')
			continue;

		switch (argv[i][1])
		{
			case 'V':
			case 'v':
				fputs(kAbout, stdout);
				break;

			case 'H':
			case 'h':
				printf("Usage: %s %s", argv[0], kUsage);
				break;

			case 'W':
			case 'w':
				gSaveWav = 1;
				break;
		}
	}

	puts(kBanner);

	while ((ret = fgets(buf, sizeof(buf) - 1, stdin)) != NULL)
	{
		if (strlen(buf) == 2 && buf[0] == 'q')
			break;

		txt2sp(buf);
	}

	StAudioShutdown();

	return 0;
}
