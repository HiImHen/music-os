/*
 * HoverHelp.h - beginner-friendly hover descriptions for controls
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public
 * License along with this program (see COPYING); if not, write to the
 * Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 *
 */

#ifndef LMMS_GUI_HOVER_HELP_H
#define LMMS_GUI_HOVER_HELP_H

#include <QString>

#include "lmms_export.h"

namespace lmms::gui::HoverHelp
{

/**
 * Formats a hover tooltip as rich text: a bold title followed by a short
 * description of what the control does and how to use it. Rich-text tooltips
 * are word-wrapped by Qt, so descriptions can be a sentence or two long.
 */
LMMS_EXPORT QString tip(const QString& title, const QString& description);

/**
 * Looks up a beginner-friendly description for a knob, slider or fader from
 * its parameter name (e.g. "Attack:", "Cutoff frequency", "Osc 1 volume").
 * Used as a fallback so that knobs in every instrument and effect get help
 * text, even when the code that created them did not provide any.
 * @returns an empty string when no description is known
 */
LMMS_EXPORT QString describeParameter(const QString& name);

//! One-line reminder of how to operate a knob or slider with the mouse
LMMS_EXPORT QString knobUsage();

//! One-line reminder of how to operate a fader with the mouse
LMMS_EXPORT QString faderUsage();

//! Whether tooltips are enabled in Settings (Edit > Settings > General)
LMMS_EXPORT bool enabled();

} // namespace lmms::gui::HoverHelp

#endif // LMMS_GUI_HOVER_HELP_H
