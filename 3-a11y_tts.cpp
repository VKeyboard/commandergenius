/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <http://www.gnu.org/licenses/>.
 */

/** @file a11y_tts.cpp Platform speech output and gesture input. On Android this talks to the app's Java shell. */

#include "../stdafx.h"
#include "a11y_tts.h"

#ifdef __ANDROID__
#	include <dlfcn.h>
#	include <android/log.h>
#endif

/** Signature of the speech entry point provided by the Android app shell. */
typedef void (*A11ySpeakProc)(const char *text, int interrupt);
/** Signature of the setting accessors and the gesture registration the shell provides. */
typedef int (*A11yGetEnabledProc)(void);
typedef void (*A11ySetEnabledProc)(int enabled);
typedef void (*A11ySetGestureProc)(void (*callback)(int code));

static A11ySpeakProc _a11y_speak_proc = nullptr;
static A11yGetEnabledProc _a11y_get_enabled_proc = nullptr;
static A11ySetEnabledProc _a11y_set_enabled_proc = nullptr;
static A11ySetGestureProc _a11y_set_gesture_proc = nullptr;
static bool _a11y_speak_resolved = false;

/**
 * Find the shell entry points once. They live in the app's native shell (libSDL),
 * which is loaded before the game library, so a symbol lookup at first use is enough
 * and the game still runs, silently and without gestures, when the shell is not patched.
 */
static void ResolvePlatformProcs()
{
	if (_a11y_speak_resolved) return;
	_a11y_speak_resolved = true;
#ifdef __ANDROID__
	_a11y_speak_proc = (A11ySpeakProc)dlsym(RTLD_DEFAULT, "SDL_ANDROID_SpeakText");
	_a11y_get_enabled_proc = (A11yGetEnabledProc)dlsym(RTLD_DEFAULT, "SDL_ANDROID_A11yGetEnabled");
	_a11y_set_enabled_proc = (A11ySetEnabledProc)dlsym(RTLD_DEFAULT, "SDL_ANDROID_A11ySetEnabled");
	_a11y_set_gesture_proc = (A11ySetGestureProc)dlsym(RTLD_DEFAULT, "SDL_ANDROID_SetA11yGestureCallback");
#endif
}

/**
 * Speak one line.
 * @param text Text to speak, already cleaned of control codes.
 * @param interrupt Cut whatever is being spoken now.
 */
void A11yPlatformSpeak(const std::string &text, bool interrupt)
{
	ResolvePlatformProcs();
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
	ResolvePlatformProcs();
	if (_a11y_speak_proc != nullptr) {
		_a11y_speak_proc("", 1);
	}
}

/** Remember the player's speech setting in the app shell, so the next launch keeps it. */
void A11yPlatformSetEnabled(bool enabled)
{
	ResolvePlatformProcs();
#ifdef __ANDROID__
	__android_log_print(ANDROID_LOG_INFO, "OpenTTD-a11y", "enabled=%d", enabled ? 1 : 0);
#endif
	if (_a11y_set_enabled_proc != nullptr) {
		_a11y_set_enabled_proc(enabled ? 1 : 0);
	}
}

/** The speech setting stored by the app shell, or true when there is none. */
bool A11yPlatformGetSpeechEnabled()
{
	ResolvePlatformProcs();
	if (_a11y_get_enabled_proc != nullptr) {
		return _a11y_get_enabled_proc() != 0;
	}
	return true;
}

/** Ask the shell to send us gestures; it calls back on its input thread. */
void A11yPlatformRegisterGestureCallback(void (*callback)(int code))
{
	ResolvePlatformProcs();
	if (_a11y_set_gesture_proc != nullptr) {
		_a11y_set_gesture_proc(callback);
	}
}
