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

/**
 * Describes the kind of sound an instrument plugin makes, by its display name
 * (e.g. "TripleOscillator", "Kicker", "Sf2 Player").
 * @returns an empty string when the instrument is unknown
 */
LMMS_EXPORT QString describeInstrument(const QString& displayName);

/**
 * Describes in plain words what an effect does to the sound, by its display name
 * (e.g. "Compressor", "ReverbSC", "BassBooster").
 * @returns an empty string when the effect is unknown
 */
LMMS_EXPORT QString describeEffect(const QString& displayName);

/**
 * Describes what a file in the sidebar browsers sounds like or is for, guessed
 * from its folder and file name (e.g. a kick drum, a bass preset, a demo song).
 * @param path absolute or relative path of the file
 * @returns an empty string when nothing useful can be said
 */
LMMS_EXPORT QString describeFile(const QString& path);

/**
 * Installs an application-wide fallback so that any automatable control without
 * its own tooltip (switches, drop-down lists, number displays) still explains
 * itself on hover, using its name.
 */
LMMS_EXPORT void installFallbackToolTips();

//! One-line reminder of how to operate a knob or slider with the mouse
LMMS_EXPORT QString knobUsage();

//! One-line reminder of how to operate a fader with the mouse
LMMS_EXPORT QString faderUsage();

//! Whether tooltips are enabled in Settings (Edit > Settings > General)
LMMS_EXPORT bool enabled();

} // namespace lmms::gui::HoverHelp

#endif // LMMS_GUI_HOVER_HELP_H
