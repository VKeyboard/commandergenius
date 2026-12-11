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

void A11yInit();
void A11yShutdown();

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

#endif /* A11Y_H */
