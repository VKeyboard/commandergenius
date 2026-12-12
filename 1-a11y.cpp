/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <http://www.gnu.org/licenses/>.
 */

/** @file a11y.cpp Self-voicing narrator: turns the game's own windows and widgets, and the map, into speech. */

#include "../stdafx.h"
#include "a11y.h"
#include "a11y_tts.h"

#include "../window_func.h"
#include "../window_gui.h"
#include "../window_type.h"
#include "../viewport_func.h"
#include "../strings_func.h"
#include "../string_func.h"
#include "../widget_type.h"
#include "../tile_map.h"
#include "../tile_type.h"
#include "../town_map.h"
#include "../town.h"
#include "../station_map.h"
#include "../station_base.h"
#include "../industry_map.h"
#include "../industry.h"

#include <atomic>
#include <vector>

static bool _a11y_enabled = true;              ///< Speech on or off.
static Window *_a11y_window = nullptr;         ///< Window the narrator is reading.
static WidgetID _a11y_focus = -1;  ///< Widget the narrator is on, inside that window.
static std::string _a11y_last;                 ///< Last line spoken, to avoid repeats.

static bool _a11y_map = false;                 ///< The map cursor is active instead of the window reader.
static TileIndex _a11y_map_tile = INVALID_TILE; ///< Where the map cursor stands.

/** Gesture posted by the platform input thread, handled on the game thread. 0 means nothing pending. */
static std::atomic<int> _a11y_pending_gesture(0);

static void A11yStep(int delta);

/** Largest widget index we look at. Widget ids are small and sequential. */
static const WidgetID A11Y_MAX_WIDGETS = 512;

/**
 * Strip the game's text control codes so the speech engine gets plain text.
 * Colour codes look like {BLACK}, inline markers are control bytes below 0x20.
 */
static std::string Sanitize(const std::string &in)
{
	std::string out;
	out.reserve(in.size());
	bool in_code = false;
	for (char c : in) {
		if (c == '{') { in_code = true; continue; }
		if (c == '}') { in_code = false; continue; }
		if (in_code) continue;
		if ((unsigned char)c < 0x20) { if (out.empty() || out.back() != ' ') out.push_back(' '); continue; }
		out.push_back(c);
	}
	/* trim */
	size_t b = out.find_first_not_of(' ');
	size_t e = out.find_last_not_of(' ');
	if (b == std::string::npos) return std::string();
	return out.substr(b, e - b + 1);
}

/** Widget types that carry a text label in their data field. */
static bool IsTextWidget(WidgetType type)
{
	switch (type & WWT_MASK) {
		case WWT_TEXTBTN:
		case WWT_TEXTBTN_2:
		case WWT_PUSHTXTBTN:
		case WWT_LABEL:
		case WWT_TEXT:
		case WWT_CAPTION:
		case WWT_EDITBOX:
		case WWT_DROPDOWN:
			return true;
		default:
			return false;
	}
}

/**
 * The words a widget should speak: its label when it has one, otherwise its tooltip.
 * @param nw Widget to describe.
 * @return Cleaned text, empty when the widget says nothing.
 */
static std::string WidgetText(const NWidgetCore *nw)
{
	if (IsTextWidget(nw->type)) {
		StringID str = (StringID)nw->widget_data;
		if (str != STR_NULL && str != INVALID_STRING_ID) {
			std::string text = Sanitize(GetString(str));
			if (!text.empty()) return text;
		}
	}
	if (nw->tool_tip != STR_NULL && nw->tool_tip != INVALID_STRING_ID) {
		return Sanitize(GetString(nw->tool_tip));
	}
	return std::string();
}

/** The text of the window's title bar, which is its caption widget. */
static std::string WindowTitle(const Window *w)
{
	const NWidgetCore *caption = nullptr;
	for (WidgetID i = 0; i < A11Y_MAX_WIDGETS; i++) {
		const NWidgetCore *nw = w->GetWidget<NWidgetCore>(i);
		if (nw == nullptr) continue;
		if ((nw->type & WWT_MASK) == WWT_CAPTION) { caption = nw; break; }
	}
	if (caption == nullptr) return std::string();
	return WidgetText(caption);
}

/** Collect the widgets of a window that can be read and used, in widget order. */
static void CollectItems(const Window *w, std::vector<WidgetID> &items)
{
	items.clear();
	for (WidgetID i = 0; i < A11Y_MAX_WIDGETS; i++) {
		const NWidgetCore *nw = w->GetWidget<NWidgetCore>(i);
		if (nw == nullptr) continue;
		if (nw->current_x <= 0 || nw->current_y <= 0) continue; // collapsed or hidden
		if ((nw->type & WWT_MASK) == WWT_CAPTION) continue;     // the title is read on open
		if (WidgetText(nw).empty()) continue;
		items.push_back(i);
	}
}

/** True while the tracked window still exists. */
static bool WindowAlive(const Window *w)
{
	return w != nullptr && FindWindowById(w->window_class, w->window_number) == w;
}

/** Speak a line, skipping an exact repeat of the line before it. */
static void Speak(const std::string &text, A11yPriority prio)
{
	if (!_a11y_enabled || text.empty()) return;
	if (prio == A11Y_QUEUE && text == _a11y_last) return;
	_a11y_last = text;
	A11yPlatformSpeak(text, prio == A11Y_INTERRUPT);
}

/* ---- the map cursor ---- */

/** The tile type in plain words. */
static const char *TileKindName(TileIndex t)
{
	switch (GetTileType(t)) {
		case MP_CLEAR:       return "clear ground";
		case MP_RAILWAY:     return "railway";
		case MP_ROAD:        return "road";
		case MP_HOUSE:       return "town building";
		case MP_TREES:       return "trees";
		case MP_STATION:     return "station";
		case MP_WATER:       return "water";
		case MP_VOID:        return "map edge";
		case MP_INDUSTRY:    return "industry";
		case MP_TUNNELBRIDGE: return "tunnel or bridge";
		case MP_OBJECT:      return "object";
		default:             return "ground";
	}
}

/**
 * Everything worth hearing about one tile: what it is, whose it is, and where it is.
 * @param t Tile to describe.
 * @return Plain text, ready for speech.
 */
static std::string MapDescription(TileIndex t)
{
	if (!IsValidTile(t)) return "off the map";

	std::string line = TileKindName(t);

	if (IsTileType(t, MP_HOUSE)) {
		const Town *town = Town::Get(GetTownIndex(t));
		if (town != nullptr) line += ", " + Sanitize(GetString(town->name));
	} else if (IsTileType(t, MP_STATION)) {
		const Station *st = Station::Get(GetStationIndex(t));
		if (st != nullptr) line += ", " + Sanitize(GetString(st->name));
	} else if (IsTileType(t, MP_INDUSTRY)) {
		const Industry *ind = Industry::Get(GetIndustryIndex(t));
		if (ind != nullptr) line += ", " + Sanitize(GetString(ind->name));
	}

	line += ", height " + std::to_string(TileHeight(t));
	line += ", column " + std::to_string(TileX(t)) + " row " + std::to_string(TileY(t));
	return line;
}

/** Enter or leave the map cursor. */
static void A11yMapToggle()
{
	if (_a11y_map) {
		_a11y_map = false;
		Speak("map cursor off", A11Y_INTERRUPT);
		return;
	}
	if (FindWindowById(WC_MAIN_WINDOW, 0) == nullptr) {
		Speak("no map open", A11Y_INTERRUPT);
		return;
	}
	_a11y_map = true;
	_a11y_map_tile = TileXY(Map::MaxX() / 2, Map::MaxY() / 2);
	ScrollMainWindowToTile(_a11y_map_tile);
	Speak("map cursor. " + MapDescription(_a11y_map_tile), A11Y_INTERRUPT);
}

/** Move the map cursor one tile, scroll the view after it, and say what is there. */
static void A11yMapMove(int dx, int dy)
{
	if (!_a11y_map) return;
	if (!IsValidTile(_a11y_map_tile)) {
		A11yMapToggle();
		return;
	}
	int x = Clamp((int)TileX(_a11y_map_tile) + dx, 0, (int)Map::MaxX());
	int y = Clamp((int)TileY(_a11y_map_tile) + dy, 0, (int)Map::MaxY());
	_a11y_map_tile = TileXY((uint)x, (uint)y);
	ScrollMainWindowToTile(_a11y_map_tile);
	Speak(MapDescription(_a11y_map_tile), A11Y_INTERRUPT);
}

/* ---- lifecycle ---- */

void A11yInit()
{
	_a11y_enabled = A11yPlatformGetSpeechEnabled();
	_a11y_window = nullptr;
	_a11y_focus = -1;
	_a11y_last.clear();
	_a11y_map = false;
	_a11y_map_tile = INVALID_TILE;
	A11yPlatformRegisterGestureCallback([](int code) { _a11y_pending_gesture.store(code); });
}

void A11yShutdown()
{
	A11yPlatformStop();
	_a11y_window = nullptr;
}

bool A11yIsEnabled() { return _a11y_enabled; }

void A11ySetEnabled(bool enabled)
{
	_a11y_enabled = enabled;
	A11yPlatformSetEnabled(enabled);
}

void A11ySpeak(const std::string &text, A11yPriority prio) { Speak(Sanitize(text), prio); }

void A11ySpeakString(StringID str, A11yPriority prio)
{
	if (str == STR_NULL || str == INVALID_STRING_ID) return;
	Speak(Sanitize(GetString(str)), prio);
}

void A11yOnWindowOpened(Window *w)
{
	if (w == nullptr) return;
	_a11y_window = w;
	_a11y_focus = -1;

	std::string title = WindowTitle(w);
	std::vector<WidgetID> items;
	CollectItems(w, items);

	std::string line = title;
	if (!items.empty()) line += " — " + std::to_string(items.size());
	Speak(line, A11Y_INTERRUPT);

	/* Land the narrator on the first usable control so a swipe starts from the top. */
	if (!items.empty()) {
		_a11y_focus = items.front();
	}
}

void A11yOnWindowClosed(Window *w)
{
	if (_a11y_window == w) {
		_a11y_window = nullptr;
		_a11y_focus = -1;
	}
}

void A11yOnFocusChanged(Window *w)
{
	if (w == nullptr || w != _a11y_window) return;
	const NWidgetCore *nw = w->GetWidget<NWidgetCore>(_a11y_focus);
	if (nw == nullptr) return;
	Speak(WidgetText(nw), A11Y_QUEUE);
}

void A11yOnError(StringID summary, StringID detail)
{
	std::string line;
	if (summary != STR_NULL && summary != INVALID_STRING_ID) line = Sanitize(GetString(summary));
	if (detail != STR_NULL && detail != INVALID_STRING_ID) {
		std::string d = Sanitize(GetString(detail));
		if (!d.empty()) line += (line.empty() ? "" : ". ") + d;
	}
	Speak(line, A11Y_INTERRUPT);
}

void A11yOnNews(StringID text)
{
	if (text == STR_NULL || text == INVALID_STRING_ID) return;
	Speak(Sanitize(GetString(text)), A11Y_QUEUE);
}

/* ---- gestures ---- */

void A11yNextItem() { A11yStep(1); }
void A11yPrevItem() { A11yStep(-1); }

static void A11yStep(int delta)
{
	if (!WindowAlive(_a11y_window)) return;
	std::vector<WidgetID> items;
	CollectItems(_a11y_window, items);
	if (items.empty()) return;

	int pos = -1;
	for (size_t i = 0; i < items.size(); i++) {
		if (items[i] == _a11y_focus) { pos = (int)i; break; }
	}
	pos += delta;
	if (pos < 0) pos = (int)items.size() - 1;
	if (pos >= (int)items.size()) pos = 0;
	_a11y_focus = items[pos];

	const NWidgetCore *nw = _a11y_window->GetWidget<NWidgetCore>(_a11y_focus);
	if (nw == nullptr) return;
	std::string text = WidgetText(nw);
	text += " " + std::to_string(pos + 1) + "/" + std::to_string(items.size());
	Speak(text, A11Y_INTERRUPT);
}

void A11yActivateItem()
{
	if (!WindowAlive(_a11y_window)) return;
	NWidgetCore *nw = _a11y_window->GetWidget<NWidgetCore>(_a11y_focus);
	if (nw == nullptr || nw->IsDisabled()) return;
	const Rect r = nw->GetCurrentRect();
	const Point pt((r.left + r.right) / 2, (r.top + r.bottom) / 2);
	_a11y_window->OnClick(pt, nw->index, 1);
}

void A11yRepeatItem()
{
	if (!WindowAlive(_a11y_window)) return;
	const NWidgetCore *nw = _a11y_window->GetWidget<NWidgetCore>(_a11y_focus);
	if (nw == nullptr) return;
	Speak(WidgetText(nw), A11Y_INTERRUPT);
}

void A11yReadWindow()
{
	if (!WindowAlive(_a11y_window)) return;
	std::string title = WindowTitle(_a11y_window);
	std::vector<WidgetID> items;
	CollectItems(_a11y_window, items);
	Speak(title + " — " + std::to_string(items.size()), A11Y_INTERRUPT);
}

void A11yToggle()
{
	if (_a11y_enabled) {
		/* Say it before going quiet, and let the engine finish the line. */
		Speak("speech off", A11Y_INTERRUPT);
		A11ySetEnabled(false);
	} else {
		A11ySetEnabled(true);
		Speak("speech on", A11Y_INTERRUPT);
	}
}

/**
 * Turn one gesture from the input thread into speech and game input.
 * @param code One of A11yGesture.
 */
void A11yHandleGesture(int code)
{
	switch (code) {
		case A11Y_GESTURE_TAP:
			if (_a11y_map) {
				Speak(MapDescription(_a11y_map_tile), A11Y_INTERRUPT);
			} else {
				A11yRepeatItem();
			}
			break;

		case A11Y_GESTURE_DOUBLE_TAP:
			if (_a11y_map) {
				ScrollMainWindowToTile(_a11y_map_tile, true);
				Speak("centred", A11Y_INTERRUPT);
			} else {
				A11yActivateItem();
			}
			break;

		case A11Y_GESTURE_TWO_FINGER_TAP:
			A11yMapToggle();
			break;

		case A11Y_GESTURE_THREE_FINGER_TAP:
			A11yToggle();
			break;

		case A11Y_GESTURE_SWIPE_LEFT:
			if (_a11y_map) A11yMapMove(-1, 0); else A11yPrevItem();
			break;

		case A11Y_GESTURE_SWIPE_RIGHT:
			if (_a11y_map) A11yMapMove(1, 0); else A11yNextItem();
			break;

		case A11Y_GESTURE_SWIPE_UP:
			if (_a11y_map) A11yMapMove(0, -1); else A11yReadWindow();
			break;

		case A11Y_GESTURE_SWIPE_DOWN:
			if (_a11y_map) A11yMapMove(0, 1); else A11yRepeatItem();
			break;

		default:
			break;
	}
}

/** Run once per frame on the game thread: handle a gesture the input thread queued. */
void A11yTick()
{
	int code = _a11y_pending_gesture.exchange(0);
	if (code != 0) A11yHandleGesture(code);
}
