/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <http://www.gnu.org/licenses/>.
 */

/** @file a11y_tts.cpp Platform speech output. On Android this hands the text to the app's Java speech engine. */

#include "../stdafx.h"
#include "a11y_tts.h"

#ifdef __ANDROID__
#	include <dlfcn.h>
#	include <android/log.h>
#endif

/** Signature of the speech entry point provided by the Android app shell. */
typedef void (*A11ySpeakProc)(const char *text, int interrupt);

static A11ySpeakProc _a11y_speak_proc = nullptr;
static bool _a11y_speak_resolved = false;

/**
 * Find the platform speech entry point once. It lives in the app's native shell
 * (libSDL), which is loaded before the game library, so a symbol lookup at first
 * use is enough and the game still runs, silently, when the shell is not patched.
 */
static void ResolveSpeakProc()
{
	if (_a11y_speak_resolved) return;
	_a11y_speak_resolved = true;
#ifdef __ANDROID__
	_a11y_speak_proc = (A11ySpeakProc)dlsym(RTLD_DEFAULT, "SDL_ANDROID_SpeakText");
#endif
}

/**
 * Speak one line.
 * @param text Text to speak, already cleaned of control codes.
 * @param interrupt Cut whatever is being spoken now.
 */
void A11yPlatformSpeak(const std::string &text, bool interrupt)
{
	ResolveSpeakProc();
#ifdef __ANDROID__
	__android_log_print(ANDROID_LOG_INFO, "OpenTTD-a11y", "%s%s", interrupt ? "[!] " : "", text.c_str());
#endif
	if (_a11y_speak_proc != nullptr) {
		_a11y_speak_proc(text.c_str(), interrupt ? 1 : 0);
	}
}

/** Stop speaking immediately. */
void A11yPlatformStop()
{
	ResolveSpeakProc();
	if (_a11y_speak_proc != nullptr) {
		_a11y_speak_proc("", 1);
	}
}

/** Tell the platform whether speech is wanted at all (used to mute the engine). */
void A11yPlatformSetEnabled(bool enabled)
{
	ResolveSpeakProc();
#ifdef __ANDROID__
	__android_log_print(ANDROID_LOG_INFO, "OpenTTD-a11y", "enabled=%d", enabled ? 1 : 0);
#endif
	if (_a11y_speak_proc != nullptr && !enabled) {
		_a11y_speak_proc("", 1);
	}
}
