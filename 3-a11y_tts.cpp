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
#	include <android/log.h>
#endif

/*
 * The app shell lives in libSDL, which the game library is linked against, so these are
 * ordinary weak references: the linker resolves them when the app starts and they stay
 * null when the shell is not patched. A dlsym() lookup does not work here, because Java's
 * System.loadLibrary does not put the shell's symbols into the global namespace.
 */
extern "C" {
void SDL_ANDROID_SpeakText(const char *text, int interrupt) __attribute__((weak));
int SDL_ANDROID_A11yGetEnabled(void) __attribute__((weak));
void SDL_ANDROID_A11ySetEnabled(int enabled) __attribute__((weak));
void SDL_ANDROID_SetA11yGestureCallback(void (*callback)(int code)) __attribute__((weak));
}

/**
 * Speak one line.
 * @param text Text to speak, already cleaned of control codes.
 * @param interrupt Cut whatever is being spoken now.
 */
void A11yPlatformSpeak(const std::string &text, bool interrupt)
{
#ifdef __ANDROID__
	__android_log_print(ANDROID_LOG_INFO, "OpenTTD-a11y", "%s%s", interrupt ? "[!] " : "", text.c_str());
#endif
	if (SDL_ANDROID_SpeakText != nullptr) {
		SDL_ANDROID_SpeakText(text.c_str(), interrupt ? 1 : 0);
	}
}

/** Stop speaking immediately. */
void A11yPlatformStop()
{
	if (SDL_ANDROID_SpeakText != nullptr) {
		SDL_ANDROID_SpeakText("", 1);
	}
}

/** Remember the player's speech setting in the app shell, so the next launch keeps it. */
void A11yPlatformSetEnabled(bool enabled)
{
#ifdef __ANDROID__
	__android_log_print(ANDROID_LOG_INFO, "OpenTTD-a11y", "enabled=%d", enabled ? 1 : 0);
#endif
	if (SDL_ANDROID_A11ySetEnabled != nullptr) {
		SDL_ANDROID_A11ySetEnabled(enabled ? 1 : 0);
	}
}

/** The speech setting stored by the app shell, or true when there is none. */
bool A11yPlatformGetSpeechEnabled()
{
	if (SDL_ANDROID_A11yGetEnabled != nullptr) {
		return SDL_ANDROID_A11yGetEnabled() != 0;
	}
	return true;
}

/** Ask the shell to send us gestures; it calls back on its input thread. */
void A11yPlatformRegisterGestureCallback(void (*callback)(int code))
{
	if (SDL_ANDROID_SetA11yGestureCallback != nullptr) {
		SDL_ANDROID_SetA11yGestureCallback(callback);
	}
}
