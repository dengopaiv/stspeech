/*
 * speech.c - the top level pipeline.
 *
 * txt2sp drives one line all the way from text to sound.  The stage order
 * matches SPEAK on the ST, and the passes are not interchangeable: dotrans
 * inserts entries the later passes expect, setlength has to run before
 * tweaklength can stretch anything, and so on.
 *
 * The "." command is an addition of this port; STSPEECH.EXE has no input
 * modes and simply speaks the character.
 */

#include "speech.h"

#include "audio.h"
#include "phonemes.h"
#include "render.h"
#include "speechlist.h"
#include "textrules.h"

#include <stdio.h>
#include <string.h>

/* Working phoneme list.  PPL_MAX entries are usable, plus room for the
 * terminator and the sentinel behind it. */
PPL Ppl[500];

int gSaveWav;

/* "." toggles between English text and raw phonemes. */
static int bEnglishMode = 1;

/* STSPEECH.EXE saves the rendered image before playing it, and plays it
 * whether or not there was anything to say. */
static void SaveAndPlay(void)
{
	if (gSaveWav)
		StWriteWav("Stspeech.wav");

	StPlayWav(StGetWav(), StGetWavSize());
}

void txt2sp(char *txt)
{
	/* Digits and punctuation expand into whole words, so leave room. */
	char pho[4096];

	if ((strlen(txt) == 2) && txt[0] == '.')
	{
		bEnglishMode = !bEnglishMode;
		puts(bEnglishMode ? "English text mode." : "Phoneme mode.");
		return;
	}

	if (bEnglishMode)
		convstring(txt, pho);
	else
		memcpy(pho, txt, strlen(txt) + 1);

	/*
	 * The ST abandons the whole line if a character has no phoneme or the
	 * buffer fills up.  STSPEECH.EXE still renders and plays the now empty
	 * list, which comes out as the usual tail of silence.
	 */
	if (convert(pho, Ppl) != 0)
	{
		static const SpeakBuff none = {0, 0, 0, 0, 0, 0, 0, 0, 0};

		StRenderList(&none, 1);
		SaveAndPlay();
		return;
	}

	dotrans(Ppl);
	setpitch(Ppl);
	add_extra(Ppl);
	setlength(Ppl);
	tweaklength(Ppl);

	BuildListSt(Ppl, Phoneme);

	SaveAndPlay();

	if (bEnglishMode)
		puts(pho);
}
