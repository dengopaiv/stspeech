/*
 * stspeech_gui.cpp - the STSPEECH GUI: plain Win32, no Python, one file.
 *
 * Type English (or phonemes), hear the 1986 Atari ST synthesiser say it, see
 * the phonemes it used, and save the audio.  The engine is Ben Baker's C port
 * in src/, compiled in and reached through src/stspeech_api.h; at 100% in
 * every setting it speaks a line exactly as `stspeech -W` does.
 *
 * This is the native GUI of the author's TechnoBeach project
 * (gui-native/stspeech_gui.cpp there) brought over to this engine, with the
 * controls of the wxPython GUI it replaces (archive/python-gui/).  What is
 * different from TechnoBeach's, and why, is in docs/nvda-and-gui.md
 * section 4; in short:
 *
 *   - the window is a real dialog (stspeech_gui.rc), so Tab, the Alt keys,
 *     the default button and putting the focus back after Alt+Tab are
 *     Windows' own and not imitated in a window procedure;
 *   - Speak is never disabled while it speaks.  Disabling the button that has
 *     the focus leaves a keyboard user with the focus nowhere;
 *   - speech can be stopped.
 *
 * Accessibility is the first requirement: standard controls only, each edit
 * straight after its label, every action in the menu with a shortcut key, and
 * messages in the status bar (NVDA+End reads it) unless something failed in a
 * way that must not be missed.
 *
 * Everything runs on the one thread.  The engine is not reentrant, and it
 * renders about two thousand times faster than it speaks, so there is nothing
 * a second thread would buy.
 *
 * Written in 2026 by dengopaiv; MIT, as LICENSE.  The synthesiser is
 * A.D. Beveridge and M.N. Day's (1986); the C port is Ben Baker's.
 */

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>

#include <commctrl.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <shellapi.h> /* CommandLineToArgvW */

#include <cstdint>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#include "resource.h"
#include "stspeech_api.h"

static const wchar_t kTitle[] = L"STSPEECH";
static const wchar_t kDefaultText[] =
    L"Hello, I am the Atari S T speech synthesiser.";

static const UINT_PTR kTimerDone = 1;

/* Each setting is a percentage of the original: 100 is the original. */
struct Setting
{
	int edit, spin;
	const wchar_t *name;
	int lo, hi;
	int id; /* ST_SET_* */
};

static const Setting kSettings[] = {
    {IDC_RATE, IDC_RATE_SPIN, L"Rate", 25, 400, ST_SET_RATE},
    {IDC_PITCH, IDC_PITCH_SPIN, L"Pitch", 50, 200, ST_SET_PITCH},
    {IDC_INFLECTION, IDC_INFLECTION_SPIN, L"Inflection", 0, 200,
     ST_SET_INFLECTION},
    {IDC_VOLUME, IDC_VOLUME_SPIN, L"Volume", 0, 100, ST_SET_VOLUME},
};

static HWND g_dlg, g_status;
static StApi *g_engine;

/* What PlaySound is reading.  It plays straight out of this memory, so it
 * may only be touched after StopPlayback. */
static std::vector<unsigned char> g_playing;
static ULONGLONG g_playEnds; /* GetTickCount64 time, 0 when idle */

/* ------------------------------------------------------------------ */
/* Text                                                                */
/* ------------------------------------------------------------------ */

static std::wstring GetText(int id)
{
	HWND w = GetDlgItem(g_dlg, id);
	std::wstring s((size_t)GetWindowTextLengthW(w) + 1, L'\0');

	s.resize((size_t)GetWindowTextW(w, &s[0], (int)s.size()));
	return s;
}

static std::wstring Trim(const std::wstring &s)
{
	size_t a = 0, b = s.size();

	while (a < b && iswspace(s[a]))
		a++;
	while (b > a && iswspace(s[b - 1]))
		b--;
	return s.substr(a, b - a);
}

/*
 * The engine reads 7-bit ASCII.  Accented letters lose their accent, curly
 * quotes and dashes become plain ones, anything else becomes a blank so that
 * the words on either side stay apart.  The same mapping as encode() in
 * python/stspeech_api.py, which tools/test_gui_native.py holds it to.
 */
static std::string ToEngineText(const std::wstring &s)
{
	std::string out;

	for (size_t i = 0; i < s.size(); i++)
	{
		wchar_t c = s[i];
		int units = 1;
		wchar_t norm[64];
		bool any = false;

		if (c < 128)
		{
			out += (char)c;
			continue;
		}
		if (IS_HIGH_SURROGATE(c) && i + 1 < s.size() &&
		    IS_LOW_SURROGATE(s[i + 1]))
			units = 2;

		int n = NormalizeString(NormalizationKD, &s[i], units, norm, 64);
		for (int k = 0; k < n; k++)
			if (norm[k] < 128)
			{
				out += (char)norm[k];
				any = true;
			}
		i += (size_t)units - 1;

		if (any)
			continue;
		if (wcschr(L"\u2018\u2019\u201B\u2032", c))
			out += '\'';
		else if (wcschr(L"\u201C\u201D\u201F\u2033", c))
			out += '"';
		else if (wcschr(L"\u2013\u2014\u2212", c))
			out += '-';
		else
			out += ' ';
	}
	return out;
}

/* Runs one of the library's snprintf-like conversions. */
static std::string Convert(int (*fn)(const char *, char *, int),
                           const std::string &text)
{
	int n = fn(text.c_str(), nullptr, 0);

	if (n <= 0)
		return std::string();

	std::string out((size_t)n + 1, '\0');
	fn(text.c_str(), &out[0], n + 1);
	out.resize((size_t)n);
	return out;
}

static std::wstring Widen(const std::string &s)
{
	return std::wstring(s.begin(), s.end()); /* ASCII by construction */
}

/* ------------------------------------------------------------------ */
/* Audio                                                               */
/* ------------------------------------------------------------------ */

struct Job
{
	std::string text; /* what the engine gets: ASCII, numbers expanded */
	bool phonemes = false;
	int percent[ST_SET_COUNT] = {100, 100, 100, 100};
};

static std::string Prepare(const std::wstring &text, bool phonemes,
                           bool numbers)
{
	std::string s = ToEngineText(text);

	if (numbers && !phonemes)
		s = Convert(st_api_expand_numbers, s);
	return s;
}

/* A complete WAV image: 44100Hz, 16 bit, mono.  Empty if nothing came out. */
static std::vector<unsigned char> Render(const Job &job)
{
	std::vector<unsigned char> wav(44);
	short block[4096];
	int n, index;

	for (int i = 0; i < ST_SET_COUNT; i++)
		st_api_set(g_engine, i, job.percent[i] / 100.0);

	st_api_cancel(g_engine);
	if (job.phonemes)
		st_api_phonemes(g_engine, job.text.c_str());
	else
		st_api_text(g_engine, job.text.c_str());

	while ((n = st_api_render(g_engine, block, 4096, &index)) > 0 ||
	       index >= 0)
	{
		const unsigned char *b = (const unsigned char *)block;
		wav.insert(wav.end(), b, b + (size_t)n * 2);
	}

	if (wav.size() == 44)
		return std::vector<unsigned char>();

	const uint32_t rate = (uint32_t)st_api_sample_rate();
	const uint32_t data = (uint32_t)(wav.size() - 44);
	const uint32_t riff = data + 36, fmt = 16, bytes = rate * 2;
	const uint16_t pcm = 1, mono = 1, align = 2, bits = 16;
	unsigned char *h = wav.data();

	memcpy(h, "RIFF", 4);
	memcpy(h + 4, &riff, 4);
	memcpy(h + 8, "WAVEfmt ", 8);
	memcpy(h + 16, &fmt, 4);
	memcpy(h + 20, &pcm, 2);
	memcpy(h + 22, &mono, 2);
	memcpy(h + 24, &rate, 4);
	memcpy(h + 28, &bytes, 4);
	memcpy(h + 32, &align, 2);
	memcpy(h + 34, &bits, 2);
	memcpy(h + 36, "data", 4);
	memcpy(h + 40, &data, 4);
	return wav;
}

static bool WriteFileAll(const wchar_t *path,
                         const std::vector<unsigned char> &data)
{
	HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
	                       FILE_ATTRIBUTE_NORMAL, nullptr);
	DWORD written = 0;
	BOOL ok;

	if (f == INVALID_HANDLE_VALUE)
		return false;
	ok = WriteFile(f, data.data(), (DWORD)data.size(), &written, nullptr);
	ok = CloseHandle(f) && ok;
	return ok && written == data.size();
}

/* Returns whether anything was still being spoken. */
static bool StopPlayback()
{
	bool was = g_playEnds && GetTickCount64() < g_playEnds;

	PlaySoundW(nullptr, nullptr, 0); /* returns once the memory is free */
	KillTimer(g_dlg, kTimerDone);
	g_playing.clear();
	g_playEnds = 0;
	return was;
}

/* ------------------------------------------------------------------ */
/* The window                                                          */
/* ------------------------------------------------------------------ */

static void Status(const std::wstring &s)
{
	SendMessageW(g_status, SB_SETTEXTW, 0, (LPARAM)s.c_str());
}

static void Error(const wchar_t *s)
{
	MessageBoxW(g_dlg, s, kTitle, MB_OK | MB_ICONERROR);
}

static bool Checked(int id)
{
	return IsDlgButtonChecked(g_dlg, id) == BST_CHECKED;
}

/* The text label names the text box, and keeps its Alt+T either way. */
static void UpdateTextLabel()
{
	SetDlgItemTextW(g_dlg, IDC_TEXT_LABEL,
	                Checked(IDC_PHONEME_INPUT)
	                    ? L"&Text to speak, as phonemes:"
	                    : L"&Text to speak:");
}

static void ResetSettings()
{
	for (const Setting &s : kSettings)
		SendDlgItemMessageW(g_dlg, s.spin, UDM_SETPOS32, 0, 100);
}

/*
 * Reads the window into a job.  A number typed outside its range is brought
 * back inside it, in the box as well, and `note` says so: silently speaking
 * something other than what the box shows would be worse.
 */
static bool ReadJob(Job &job, std::wstring &note)
{
	std::wstring text = Trim(GetText(IDC_TEXT));

	if (text.empty())
	{
		Status(L"There is nothing to speak: the text box is empty.");
		MessageBeep(MB_ICONWARNING);
		return false;
	}

	job.phonemes = Checked(IDC_PHONEME_INPUT);
	job.text = Prepare(text, job.phonemes, Checked(IDC_NUMBERS));

	for (const Setting &s : kSettings)
	{
		BOOL ok = FALSE;
		int typed = (int)GetDlgItemInt(g_dlg, s.edit, &ok, FALSE);
		int v = !ok ? 100 : typed < s.lo ? s.lo : typed > s.hi ? s.hi : typed;

		if (!ok || v != typed)
		{
			SendDlgItemMessageW(g_dlg, s.spin, UDM_SETPOS32, 0, v);
			SetDlgItemInt(g_dlg, s.edit, (UINT)v, FALSE);
			note += std::wstring(L" ") + s.name + L" was set to " +
			        std::to_wstring(v) + L"%.";
		}
		job.percent[s.id] = v;
	}
	return true;
}

/* What the engine makes of the job, as the command line prints it. */
static std::string PhonemesOf(const Job &job)
{
	return job.phonemes ? job.text : Convert(st_api_to_phonemes, job.text);
}

static void OnSpeak()
{
	Job job;
	std::wstring note;

	if (!ReadJob(job, note))
		return;

	StopPlayback();
	SetDlgItemTextW(g_dlg, IDC_PHONEMES, Widen(PhonemesOf(job)).c_str());

	HCURSOR old = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
	g_playing = Render(job);
	SetCursor(old);

	if (g_playing.empty())
	{
		Status(L"The engine produced no audio." + note);
		return;
	}
	if (!PlaySoundW((LPCWSTR)g_playing.data(), nullptr,
	                SND_MEMORY | SND_ASYNC | SND_NODEFAULT))
	{
		Status(L"Could not play the audio." + note);
		return;
	}

	const ULONGLONG ms = (g_playing.size() - 44) / 2 * 1000ull /
	                     (ULONGLONG)st_api_sample_rate();
	wchar_t line[64];

	swprintf(line, 64, L"Speaking, %.1f seconds.", (double)ms / 1000.0);
	Status(line + note);
	g_playEnds = GetTickCount64() + ms;
	SetTimer(g_dlg, kTimerDone,
	         ms < USER_TIMER_MAXIMUM ? (UINT)ms : USER_TIMER_MAXIMUM, nullptr);
}

static void OnStop()
{
	Status(StopPlayback() ? L"Stopped." : L"Nothing is playing.");
}

static void OnConvert()
{
	Job job;
	std::wstring note;

	if (Checked(IDC_PHONEME_INPUT))
	{
		Status(L"The text box already holds phonemes.");
		return;
	}
	if (!ReadJob(job, note))
		return;

	std::wstring pho = Widen(PhonemesOf(job));
	if (pho.empty())
	{
		Status(L"The engine could not convert this text.");
		return;
	}
	SetDlgItemTextW(g_dlg, IDC_TEXT, pho.c_str());
	SetDlgItemTextW(g_dlg, IDC_PHONEMES, pho.c_str());
	CheckDlgButton(g_dlg, IDC_PHONEME_INPUT, BST_CHECKED);
	UpdateTextLabel();
	Status(L"Converted. Phoneme input is on.");
	SendMessageW(g_dlg, WM_NEXTDLGCTL, (WPARAM)GetDlgItem(g_dlg, IDC_TEXT),
	             TRUE);
}

static void OnSave()
{
	Job job;
	std::wstring note;
	wchar_t path[32768] = L"speech.wav";
	OPENFILENAMEW ofn = {};

	if (!ReadJob(job, note))
		return;

	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = g_dlg;
	ofn.lpstrFilter = L"WAV files (*.wav)\0*.wav\0All files\0*.*\0";
	ofn.lpstrFile = path;
	ofn.nMaxFile = (DWORD)(sizeof(path) / sizeof(path[0]));
	ofn.lpstrTitle = L"Save audio as WAV";
	ofn.lpstrDefExt = L"wav";
	ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER |
	            OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
	if (!GetSaveFileNameW(&ofn))
		return; /* cancelled */

	std::vector<unsigned char> wav = Render(job);
	if (wav.empty())
	{
		Error(L"The engine produced no audio, so nothing was saved.");
		return;
	}
	if (!WriteFileAll(path, wav))
	{
		Error(L"Could not write the file.");
		return;
	}
	Status(std::wstring(L"Saved ") + (path + ofn.nFileOffset) +
	       L" (44100 Hz, 16 bit, mono)." + note);
}

static void OnAbout()
{
	std::wstring s =
	    L"STSPEECH V2.0 for the Atari ST\n"
	    L"Synthesiser by A.D. Beveridge and M.N. Day, 1986.\n\n"
	    L"This is Ben Baker's portable C port, with the Atari ST's own wave "
	    L"table and hiss.\n\n"
	    L"Windows adaption of the original by Stefan Stenzel, using Neill "
	    L"Corlett's Starscream 68000 emulator. Reverse engineering of the ST "
	    L"binary by Earx. C port svnSpeech by Andy Gaunt.\n\n"
	    L"GUI and library interface by dengopaiv.\n\nEngine " +
	    Widen(st_api_engine_version()) + L".";

	MessageBoxW(g_dlg, s.c_str(), L"About STSPEECH",
	            MB_OK | MB_ICONINFORMATION);
}

static void OnInit(HWND dlg)
{
	g_dlg = dlg;

	for (const Setting &s : kSettings)
	{
		SendDlgItemMessageW(dlg, s.edit, EM_SETLIMITTEXT, 3, 0);
		SendDlgItemMessageW(dlg, s.spin, UDM_SETRANGE32, (WPARAM)s.lo, s.hi);
	}
	ResetSettings();

	SendDlgItemMessageW(dlg, IDC_TEXT, EM_SETLIMITTEXT, 0, 0); /* no limit */
	SetDlgItemTextW(dlg, IDC_TEXT, kDefaultText);

	/* Made here and not in the template so that it comes last and sizes
	 * itself.  It takes no focus. */
	g_status = CreateWindowExW(0, STATUSCLASSNAMEW, nullptr,
	                           WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, dlg,
	                           (HMENU)(INT_PTR)IDC_STATUS,
	                           GetModuleHandleW(nullptr), nullptr);
	Status(L"Ready. Engine " + Widen(st_api_engine_version()) + L".");
}

static INT_PTR CALLBACK DlgProc(HWND dlg, UINT msg, WPARAM wp, LPARAM)
{
	switch (msg)
	{
	case WM_INITDIALOG:
		OnInit(dlg);
		return TRUE; /* the focus goes to the first tab stop, the text */

	case WM_COMMAND:
		switch (LOWORD(wp))
		{
		case ID_SPEAK:
			OnSpeak();
			return TRUE;
		case ID_STOP:
			OnStop();
			return TRUE;
		case ID_CONVERT:
			OnConvert();
			return TRUE;
		case ID_SAVE:
			OnSave();
			return TRUE;
		case ID_DEFAULTS:
			ResetSettings();
			Status(L"Rate, pitch, inflection and volume are back at 100%.");
			return TRUE;
		case ID_ABOUT:
			OnAbout();
			return TRUE;
		case ID_SELECT_ALL:
			/* Ctrl+A in whichever edit has the focus; the others ignore
			 * the message. */
			if (GetFocus())
				SendMessageW(GetFocus(), EM_SETSEL, 0, -1);
			return TRUE;
		case IDC_PHONEME_INPUT:
			UpdateTextLabel();
			return TRUE;
		case ID_EXIT:
			DestroyWindow(dlg);
			return TRUE;
		}
		break;

	case WM_TIMER:
		if (wp == kTimerDone)
		{
			KillTimer(dlg, kTimerDone);
			Status(L"Finished speaking.");
			return TRUE;
		}
		break;

	case WM_CLOSE:
		DestroyWindow(dlg);
		return TRUE;

	case WM_DESTROY:
		StopPlayback();
		PostQuitMessage(0);
		return TRUE;
	}
	return FALSE;
}

/* ------------------------------------------------------------------ */
/* Startup                                                             */
/* ------------------------------------------------------------------ */

/*
 * The shipped executable checked without its window:
 *
 *   stspeech_gui.exe --selftest OUT.WAV RATE PITCH INFLECTION VOLUME
 *                    NUMBERS PHONEMES TEXT
 *
 * The four settings are percentages, NUMBERS and PHONEMES the two check
 * boxes as 0 or 1.  It goes through the same Prepare and Render the buttons
 * use.  Exit status 0 if OUT.WAV was written.
 */
static int SelfTest(int argc, wchar_t **argv)
{
	Job job;

	if (argc != 10)
		return 2;
	for (int i = 0; i < ST_SET_COUNT; i++)
		job.percent[i] = _wtoi(argv[3 + i]);
	job.phonemes = _wtoi(argv[8]) != 0;
	job.text = Prepare(argv[9], job.phonemes, _wtoi(argv[7]) != 0);

	std::vector<unsigned char> wav = Render(job);
	if (wav.empty())
		return 3;
	return WriteFileAll(argv[2], wav) ? 0 : 4;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int show)
{
	INITCOMMONCONTROLSEX icc = {sizeof(icc),
	                            ICC_UPDOWN_CLASS | ICC_BAR_CLASSES |
	                                ICC_STANDARD_CLASSES};
	MSG msg;
	int argc = 0;

	g_engine = st_api_create();
	if (!g_engine)
	{
		Error(L"Out of memory.");
		return 1;
	}

	wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (argv && argc >= 2 && !wcscmp(argv[1], L"--selftest"))
		return SelfTest(argc, argv);
	LocalFree(argv);

	InitCommonControlsEx(&icc);

	HWND dlg = CreateDialogParamW(inst, MAKEINTRESOURCEW(IDD_MAIN), nullptr,
	                              DlgProc, 0);
	if (!dlg)
	{
		Error(L"Could not open the window.");
		return 1;
	}
	ShowWindow(dlg, show);

	HACCEL accel = LoadAcceleratorsW(inst, MAKEINTRESOURCEW(IDR_ACCEL));
	while (GetMessageW(&msg, nullptr, 0, 0) > 0)
	{
		if (TranslateAcceleratorW(dlg, accel, &msg) ||
		    IsDialogMessageW(dlg, &msg))
			continue;
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}

	st_api_destroy(g_engine);
	return (int)msg.wParam;
}
