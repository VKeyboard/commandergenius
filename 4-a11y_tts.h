/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <http://www.gnu.org/licenses/>.
 */

/** @file a11y_tts.h Speech output and gesture input, platform side. */

#ifndef A11Y_TTS_H
#define A11Y_TTS_H

#include "../stdafx.h"

void A11yPlatformSpeak(const std::string &text, bool interrupt);
void A11yPlatformStop();
void A11yPlatformSetEnabled(bool enabled);

/**
 * The speech setting the player left behind last time, as stored by the app shell.
 * @return True when speech is wanted; true as well when the shell cannot tell us.
 */
bool A11yPlatformGetSpeechEnabled();

/**
 * Ask the platform input layer to deliver gestures to @a callback.
 * The callback runs on the platform input thread, so it may only queue the gesture.
 */
void A11yPlatformRegisterGestureCallback(void (*callback)(int code));

#endif /* A11Y_TTS_H */
