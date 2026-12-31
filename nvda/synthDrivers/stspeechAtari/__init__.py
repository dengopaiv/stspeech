# stspeechAtari -- the NVDA synth driver for STSPEECH, Ben Baker's port.
#
# Everything that speaks is in stspeech_api.dll, built from this repository's
# src/: the 1986 synthesiser by A.D. Beveridge and M.N. Day, as Ben Baker's C
# port reproduces it, with a library interface in front (src/stspeech_api.h).
# This file only translates between NVDA and that library, on one thread.
#
# At NVDA's default settings (rate, pitch and inflection 50, volume 100) the
# audio is what the port's command line program writes, sample for sample: the
# library's rate, pitch and inflection are exactly 1.0 there and do nothing
# (tools/test_api.py, tools/test_driver.py).  Numbers are the exception, below.
#
# The shape -- one worker thread, a generation number for cancelling, index
# marks reported from the player's onDone callback one chunk late -- follows
# the klattschNative add-on of the same author, which was written from NVDA
# 2026.1's documented driver interface.  The settings and the TechnoBeach
# add-on's lessons are carried over: a prosody command's closing half must
# put the pitch back (TechnoBeach test_prosody.py), and the inline commands
# a GUI may offer are never parsed from screen text.  Reasons for each rule
# are in docs/nvda-and-gui.md.
#
# Written in 2026 by dengopaiv.  MIT, as the repository's LICENSE; the
# engine is Copyright 2026 Ben Baker, MIT.

import os
import queue
import sys
import threading
from collections import OrderedDict

import config
import nvwave
from autoSettingsUtils.driverSetting import BooleanDriverSetting, NumericDriverSetting
from logHandler import log
from speech.commands import (
	BreakCommand,
	CharacterModeCommand,
	IndexCommand,
	PitchCommand,
	RateCommand,
	VolumeCommand,
)
from synthDriverHandler import SynthDriver as BaseSynthDriver
from synthDriverHandler import VoiceInfo, synthDoneSpeaking, synthIndexReached

try:
	import addonHandler

	addonHandler.initTranslation()
except Exception:  # outside NVDA (tools/test_driver.py), or no translations
	pass

try:
	_  # noqa: B018 -- NVDA installs it as a builtin
except NameError:

	def _(s):
		return s


_HERE = os.path.dirname(os.path.abspath(__file__))
if _HERE not in sys.path:
	sys.path.insert(0, _HERE)

# Beside this file in the add-on: the binding and the number helper from the
# repository's python/, and the library.  Imported under these names only
# here, so they cannot meet another add-on's modules of the same name in
# sys.modules: both are loaded by path.
import importlib.util as _ilu  # noqa: E402


def _load(name):
	spec = _ilu.spec_from_file_location("stspeechAtari_" + name, os.path.join(_HERE, name + ".py"))
	mod = _ilu.module_from_spec(spec)
	spec.loader.exec_module(mod)
	return mod


_st = _load("stspeech_api")
_numbers = _load("stspeech_numbers")
_LIB_PATH = os.path.join(_HERE, _st.LIB_NAME)


# --- from NVDA's 0-100 sliders to the library --------------------------------
#
# 50 is the original everywhere, and the curves are geometric so every step
# sounds the same size.  docs/nvda-and-gui.md, "Settings".


def rate_factor(rate):
	"""0 -> half speed, 50 -> the original, 100 -> three times as fast."""
	r = min(max(rate, 0), 100)
	if r <= 50:
		return 0.5 * 2.0 ** (r / 50.0)
	return 3.0 ** ((r - 50) / 50.0)


def pitch_factor(pitch):
	"""An octave either side of the original."""
	return 2.0 ** ((min(max(pitch, 0), 100) - 50) / 50.0)


def inflection_factor(inflection):
	"""0 -> monotone, 50 -> the original melody, 100 -> twice as wide."""
	return min(max(inflection, 0), 100) / 50.0


def volume_factor(volume):
	return min(max(volume, 0), 100) / 100.0


# Spelling: the 1986 rules already say a lone letter by its name, except
# that a lone "a" is the article.  "A." is the rule (A00) that names it.
_SPELL = {"a": "A.", "A": "A."}


class SynthDriver(BaseSynthDriver):
	name = "stspeechAtari"
	# Translators: the synthesizer's name in NVDA's synthesizer list.
	description = _("STSPEECH Atari ST (Ben Baker's port)")

	supportedSettings = (
		BaseSynthDriver.VoiceSetting(),
		BaseSynthDriver.RateSetting(),
		BaseSynthDriver.PitchSetting(),
		BaseSynthDriver.InflectionSetting(),
		# NVDA's own VolumeSetting() defaults to 50, which would halve the
		# original's level on a fresh install; the same setting, at 100.
		NumericDriverSetting(
			"volume",
			# Translators: a setting: the voice's loudness.
			_("V&olume"),
			availableInSettingsRing=True,
			defaultVal=100,
			normalStep=5,
		),
		# Translators: a setting.  On, 1986 is "one thousand nine hundred
		# and eighty six"; off, numbers are read digit by digit, as the 1986
		# program does.  On by default here, unlike in the GUI: for everyday
		# reading "1,000" as "one, zero zero zero" is a defect (head
		# CLAUDE.md section 3, and TASKS.md on AmigaNarrator).  It changes
		# the words the engine is given, never the voice.
		BooleanDriverSetting(
			"numbersAsWords",
			_("Read &numbers as words"),
			availableInSettingsRing=True,
			defaultVal=True,
		),
	)
	supportedCommands = {
		IndexCommand,
		CharacterModeCommand,
		BreakCommand,
		PitchCommand,
		RateCommand,
		VolumeCommand,
	}
	supportedNotifications = {synthIndexReached, synthDoneSpeaking}

	@classmethod
	def check(cls):
		return sys.maxsize > 2**32 and os.path.isfile(_LIB_PATH)

	def __init__(self):
		self._engine = _st.Engine(_LIB_PATH)
		self._values = {
			"rate": 50,
			"pitch": 50,
			"inflection": 50,
			"volume": 100,
			"numbersAsWords": True,
		}
		self._voice = "original"
		self._gen = 0
		self._speakPending = 0
		self._lock = threading.Lock()
		self._player = nvwave.WavePlayer(
			channels=1,
			samplesPerSec=_st.SAMPLE_RATE,
			bitsPerSample=16,
			outputDevice=config.conf["audio"]["outputDevice"],
		)
		self._queue = queue.Queue()
		self._thread = threading.Thread(target=self._run, name="stspeechAtari", daemon=True)
		self._thread.start()
		super().__init__()
		log.info(
			f"stspeechAtari: engine {self._engine.engine_version}, library {self._engine.library_path}"
		)

	def terminate(self):
		self.cancel()
		self._queue.put(None)
		self._thread.join(5.0)
		with self._lock:
			if self._player:
				self._player.close()
				self._player = None
		super().terminate()

	# --- settings: stored here, read by the worker at each utterance --------

	def _getAvailableVoices(self):
		# Translators: the one voice: the 1986 program's.
		return OrderedDict(original=VoiceInfo("original", _("Original"), "en"))

	def _get_voice(self):
		return self._voice

	def _set_voice(self, value):
		self._voice = "original"

	def _numeric(name):  # noqa: N805 -- a class-body helper, not a method
		def get(self):
			return self._values[name]

		def set_(self, value):
			self._values[name] = min(max(int(value), 0), 100)

		return get, set_

	_get_rate, _set_rate = _numeric("rate")
	_get_pitch, _set_pitch = _numeric("pitch")
	_get_inflection, _set_inflection = _numeric("inflection")
	_get_volume, _set_volume = _numeric("volume")
	del _numeric

	def _get_numbersAsWords(self):
		return self._values["numbersAsWords"]

	def _set_numbersAsWords(self, value):
		self._values["numbersAsWords"] = bool(value)

	# --- NVDA's calls: queue and return --------------------------------------

	def speak(self, speechSequence):
		with self._lock:
			self._speakPending += 1
			gen = self._gen
		self._queue.put((gen, list(speechSequence)))

	def cancel(self):
		# NVDA ignores indexes from cancelled speech, so they are dropped, not
		# reported.  The worker sees the new generation between chunks.
		with self._lock:
			self._gen += 1
			if self._player:
				self._player.stop()

	def pause(self, switch):
		with self._lock:
			if self._player:
				self._player.pause(switch)

	# --- the worker ----------------------------------------------------------

	def _run(self):
		while True:
			item = self._queue.get()
			if item is None:
				break
			gen, seq = item
			indexes = [c.index for c in seq if isinstance(c, IndexCommand)]
			reported = set()
			try:
				if gen == self._gen:
					self._speak(gen, seq, reported)
			except Exception:
				log.error("stspeechAtari: speaking failed", exc_info=True)
				# An utterance that failed still owes NVDA its indexes, or
				# say-all waits forever.
				if gen == self._gen:
					for i in indexes:
						if i not in reported:
							self._notifyIndex(i, reported)
			finally:
				self._engine.cancel()
				with self._lock:
					self._speakPending -= 1
					last = self._speakPending == 0
					player = self._player
				if last:
					# Nothing more queued: let the audio play out, then say so.
					if player:
						try:
							player.idle()
						except Exception:
							log.debugWarning("stspeechAtari: idle failed", exc_info=True)
					synthDoneSpeaking.notify(synth=self)
		self._engine.close()

	def _notifyIndex(self, index, reported):
		reported.add(index)
		synthIndexReached.notify(synth=self, index=index)

	@staticmethod
	def _newValue(command, fallback):
		"""What a prosody command asks for, on NVDA's 0-100 scale.

		Absolute, not cumulative: NVDA closes a scope with a bare command whose
		newValue is the base setting again, and that half must be obeyed or a
		capital's raised pitch outlives the capital (TechnoBeach's lesson).
		newValue reads this synth's config section and can raise before one
		exists; the base setting is the safe answer then.
		"""
		try:
			return command.newValue
		except Exception:
			return fallback

	def _speak(self, gen, seq, reported):
		eng, v = self._engine, self._values
		chunk = _st.SAMPLE_RATE // 25  # 40 ms
		# Audio is held back one chunk, so an index that comes out with no
		# audio of its own can still ride on the chunk before it.
		held = [None, []]
		spelling = False
		pitch, rate, volume = v["pitch"], v["rate"], v["volume"]

		def apply():
			eng.configure(
				rate=rate_factor(rate),
				pitch=pitch_factor(pitch),
				inflection=inflection_factor(v["inflection"]),
				volume=volume_factor(volume),
			)

		def feed(data, idxs):
			with self._lock:
				if gen != self._gen or not self._player:
					return
				player = self._player
			onDone = None
			if idxs:

				def onDone(idxs=tuple(idxs)):
					for i in idxs:
						self._notifyIndex(i, reported)

			player.feed(data, onDone=onDone)

		def render():
			"""Play everything queued so far, then carry on queueing."""
			while gen == self._gen:
				data, index = eng.render(chunk)
				if data:
					if held[0] is not None:
						feed(*held)
					held[0] = data
					held[1] = [index] if index is not None else []
				elif index is not None:
					if held[0] is not None:
						held[1].append(index)
					else:
						self._notifyIndex(index, reported)
				else:
					return

		apply()
		for item in seq:
			if gen != self._gen:
				return
			if isinstance(item, str):
				if spelling and len(item.strip()) == 1:
					text = _SPELL.get(item.strip(), item)
				else:
					text = item
				if v["numbersAsWords"]:
					text = _numbers.expand_numbers(text)
				eng.text(text)
			elif isinstance(item, IndexCommand):
				eng.index(item.index)
			elif isinstance(item, BreakCommand):
				eng.pause(item.time)
			elif isinstance(item, CharacterModeCommand):
				spelling = item.state
			elif isinstance(item, PitchCommand):
				pitch = self._newValue(item, v["pitch"])
				apply()
			elif isinstance(item, RateCommand):
				rate = self._newValue(item, v["rate"])
				apply()
			elif isinstance(item, VolumeCommand):
				volume = self._newValue(item, v["volume"])
				apply()
			# Render as soon as something is queued: a line is converted when
			# it is queued, and the first audio should not wait for the rest
			# of a long say-all chunk.
			render()
		render()
		if gen == self._gen and held[0] is not None:
			feed(*held)
