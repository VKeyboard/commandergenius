/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <http://www.gnu.org/licenses/>.
 */

/** @file a11y.h Self-voicing layer: everything the game says to a blind player. */

#ifndef A11Y_H
#define A11Y_H

#include "../stdafx.h"
#include "../strings_type.h"

struct Window;

/** How a line of speech relates to what is already being spoken. */
enum A11yPriority {
	A11Y_QUEUE,     ///< Speak after the current line finishes.
	A11Y_INTERRUPT, ///< Cut the current line and speak now.
};

/**
 * Gestures the platform input layer sends to the narrator.
 * The numbers are a wire format shared with the Java shell, so do not renumber them.
 */
enum A11yGesture {
	A11Y_GESTURE_TAP = 1,               ///< Read the item under the narrator, or the map tile.
	A11Y_GESTURE_DOUBLE_TAP = 2,        ///< Activate the item under the narrator.
	A11Y_GESTURE_TWO_FINGER_TAP = 3,    ///< Enter or leave the map cursor.
	A11Y_GESTURE_THREE_FINGER_TAP = 4,  ///< Turn speech on or off.
	A11Y_GESTURE_SWIPE_LEFT = 5,        ///< Previous item, or move the map cursor west.
	A11Y_GESTURE_SWIPE_RIGHT = 6,       ///< Next item, or move the map cursor east.
	A11Y_GESTURE_SWIPE_UP = 7,          ///< Read the window, or move the map cursor north.
	A11Y_GESTURE_SWIPE_DOWN = 8,        ///< Repeat the item, or move the map cursor south.
};

void A11yInit();
void A11yShutdown();

/** Called once per game frame: turns gestures queued by the input thread into speech. */
void A11yTick();

bool A11yIsEnabled();
void A11ySetEnabled(bool enabled);

void A11ySpeak(const std::string &text, A11yPriority prio = A11Y_QUEUE);
void A11ySpeakString(StringID str, A11yPriority prio = A11Y_QUEUE);

void A11yOnWindowOpened(Window *w);
void A11yOnWindowClosed(Window *w);
void A11yOnFocusChanged(Window *w);
void A11yOnError(StringID summary, StringID detail);
void A11yOnNews(StringID text);

/* Gestures, driven by the platform input layer. */
void A11yNextItem();
void A11yPrevItem();
void A11yActivateItem();
void A11yRepeatItem();
void A11yReadWindow();
void A11yToggle();

/** Handle one gesture code from A11yGesture. Runs on the game thread. */
void A11yHandleGesture(int code);

#endif /* A11Y_H */
