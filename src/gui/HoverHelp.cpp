/*
 * HoverHelp.cpp - beginner-friendly hover descriptions for controls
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

#include "HoverHelp.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <vector>

#include "ConfigManager.h"
#include "KeyboardShortcuts.h"

namespace lmms::gui::HoverHelp
{

namespace
{

QString tr(const char* text)
{
	return QCoreApplication::translate("HoverHelp", text);
}

struct ParameterHelp
{
	//! Case-insensitive pattern matched against the parameter name
	QRegularExpression pattern;
	//! Untranslated description
	const char* description;
};

//! Ordered list: the first matching pattern wins, so specific names come before generic ones
const std::vector<ParameterHelp>& parameterHelp()
{
	const auto ci = QRegularExpression::CaseInsensitiveOption;
	static const auto table = std::vector<ParameterHelp>{
		// Envelopes and LFOs
		{QRegularExpression{R"(pre-?delay)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Waits this long after a note starts before the envelope or LFO begins.")},
		{QRegularExpression{R"(\battack|\batt\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How quickly the sound (or effect) reaches full strength. Low is punchy and instant, high is a slow swell.")},
		{QRegularExpression{R"(\bhold\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How long the envelope stays at full level after the attack, before it starts to decay.")},
		{QRegularExpression{R"(\bdecay\b|\bdec\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How long the sound takes to fall from its peak down to the sustain level.")},
		{QRegularExpression{R"(\bsustain\b|\bsust?\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "The level the sound stays at for as long as you hold the note down.")},
		{QRegularExpression{R"(\brelease\b|\brel\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How long the sound takes to fade out after you let go of the note. Higher values leave a tail.")},
		{QRegularExpression{R"(modulation amount|mod\.? amount|\bamt\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How strongly this envelope or LFO changes its target. At 0 it does nothing; negative values work in reverse.")},

		// Arpeggio and chords
		{QRegularExpression{R"(chord range)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How many octaves the chord is stacked across. 1 plays the chord once; 2 repeats it an octave higher.")},
		{QRegularExpression{R"(arpeggio range)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How many octaves the arpeggio climbs through before starting again.")},
		{QRegularExpression{R"(note repeats)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How many times each arpeggio note is played before moving to the next one.")},
		{QRegularExpression{R"(cycle notes)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Jumps over this many notes each step, creating new patterns from the same chord.")},
		{QRegularExpression{R"(skip rate)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Chance that an arpeggio step is left silent. Adds a looser, more random rhythm.")},
		{QRegularExpression{R"(miss rate)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Chance that a random chord note is played instead of the next one in order.")},
		{QRegularExpression{R"(arpeggio time)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Length of each arpeggio step. Right-click to sync it to the song tempo (e.g. 1/16 notes).")},
		{QRegularExpression{R"(arpeggio gate|\bgate\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How long each note lasts as a percentage of its step. Low values give short, staccato notes.")},

		// Filters and EQ
		{QRegularExpression{R"(cutoff|\bcut\b|\bfreq(uency)?\b.*filter|filter.*\bfreq)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Where the filter starts cutting. On a low-pass filter, lower values sound darker and muffled, higher values brighter.")},
		{QRegularExpression{R"(resonance|\bres(o)?\b|\bq\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Boosts the frequencies right at the filter's cutoff. Higher values give a sharper, more 'whistling' sound.")},
		{QRegularExpression{R"(bandwidth|\bbw\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How wide a range of frequencies this band affects. Narrow is surgical, wide is gentle and musical.")},

		// Dynamics
		{QRegularExpression{R"(threshold|\bthresh\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "The level where the effect starts working. Lower thresholds make it act on more of the sound.")},
		{QRegularExpression{R"(\bratio\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How strongly loud parts are turned down once they pass the threshold. 4:1 is moderate; 10:1 and above is heavy.")},
		{QRegularExpression{R"(\bknee\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How gradually the compression kicks in around the threshold. A softer knee sounds smoother.")},
		{QRegularExpression{R"(look-?ahead)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Lets the effect react slightly before a peak arrives, so fast transients are caught cleanly.")},

		// Time-based effects
		{QRegularExpression{R"(feedback|\bfb\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Feeds the output back into the effect. More feedback means more echoes or a more intense sound; very high values can run away.")},
		{QRegularExpression{R"(room ?size|\bsize\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Size of the simulated space. Bigger rooms give a longer, more spacious reverb tail.")},
		{QRegularExpression{R"(damp)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Softens the high frequencies of the reverb or echo for a darker, warmer tail.")},
		{QRegularExpression{R"(delay)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Time between the original sound and its echo. Right-click a tempo-synced knob to lock it to the beat.")},
		{QRegularExpression{R"(\bdepth\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How strong the movement (wobble) of the modulation is.")},
		{QRegularExpression{R"(\brate\b|\bspeed\b|\bspd\b|frequency)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How fast it moves or which frequency it works at. Higher values are faster or higher-pitched.")},

		// Mixing
		{QRegularExpression{R"(wet|\bw/d\b|\bdry\b|\bmix\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Balance between the processed (wet) and original (dry) sound. At full, you only hear the effect.")},
		{QRegularExpression{R"(\bsend\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How much of this channel is sent on to the other channel, e.g. to share one reverb between several tracks.")},
		{QRegularExpression{R"(\bpan(ning)?\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Places the sound left or right in the stereo field. Negative is left, positive is right, 0 is centre.")},
		{QRegularExpression{R"(stereo|\bwidth\b|\bspread\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How wide the stereo image is. Lower is narrower (closer to mono), higher is wider.")},
		{QRegularExpression{R"(drive|distort|\bdist\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How hard the signal is pushed into distortion. More drive is grittier and louder.")},
		{QRegularExpression{R"(\bgain\b|\binput\b|\boutput\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Turns the signal up or down at this point. Watch the meters so it doesn't clip (turn red).")},
		{QRegularExpression{R"(volume|\bvol\b|\blevel\b|\bamp\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How loud this is. Turn it up carefully: if the meters hit red, the sound clips (distorts).")},

		// Pitch and oscillators
		{QRegularExpression{R"(fine|detune)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Fine-tunes the pitch slightly (in cents). Small differences between oscillators give a thicker, chorus-like sound.")},
		{QRegularExpression{R"(coarse|semitone|\bcrs\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Tunes the pitch in semitone steps. 12 semitones is one octave.")},
		{QRegularExpression{R"(pitch|transpos)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Shifts the pitch up or down. 100 cents equals one semitone.")},
		{QRegularExpression{R"(\bphase\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Shifts where the waveform starts. Offsetting oscillators can add movement or stereo width.")},
		{QRegularExpression{R"(portamento|\bglide\b|\bslide\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "How long the pitch takes to slide from one note to the next.")},
		{QRegularExpression{R"(wave|shape|morph)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Changes the shape of the waveform, which changes the tone colour of the sound.")},
		{QRegularExpression{R"(\bnoise\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Amount of noise mixed into the sound. Useful for breathy, airy or percussive textures.")},
		{QRegularExpression{R"(tempo|\bbpm\b)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Speed of the song in beats per minute.")},
	};
	return table;
}

} // namespace


QString tip(const QString& title, const QString& description)
{
	if (description.isEmpty()) { return title; }
	// The <qt> wrapper makes Qt treat the tooltip as rich text, which also enables word wrapping.
	return QStringLiteral("<qt><b>%1</b><br>%2</qt>").arg(title.toHtmlEscaped(), description.toHtmlEscaped());
}


QString describeParameter(const QString& name)
{
	auto normalized = name.trimmed();
	while (normalized.endsWith(':')) { normalized.chop(1); }
	normalized = normalized.trimmed();
	if (normalized.isEmpty()) { return QString{}; }

	for (const auto& entry : parameterHelp())
	{
		if (entry.pattern.match(normalized).hasMatch())
		{
			return tr(entry.description);
		}
	}
	return QString{};
}


QString knobUsage()
{
	return tr("Drag up/down to adjust (hold Shift for fine control). Double-click to type a value. "
		"Right-click to reset or connect a controller; %1+drag onto an automation clip to automate it.")
		.arg(UI_CTRL_KEY);
}


QString faderUsage()
{
	return tr("Drag up/down to change the level, or use the mouse wheel. Double-click to type an exact value. "
		"Right-click to reset or automate.");
}


bool enabled()
{
	return !ConfigManager::inst()->value("tooltips", "disabled").toInt();
}

} // namespace lmms::gui::HoverHelp
