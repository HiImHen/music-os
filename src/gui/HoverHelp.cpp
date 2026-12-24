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

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QHelpEvent>
#include <QRegularExpression>
#include <QToolTip>
#include <QWidget>
#include <vector>

#include "AutomatableButton.h"
#include "ComboBox.h"
#include "ConfigManager.h"
#include "Fader.h"
#include "FloatModelEditorBase.h"
#include "KeyboardShortcuts.h"
#include "LcdSpinBox.h"
#include "Model.h"
#include "ModelView.h"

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
		{QRegularExpression{R"(chord type)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Which chord is stacked on every note you play, e.g. major, minor or octave.")},
		{QRegularExpression{R"(arpeggio type)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Which chord or scale the arpeggio walks through for every note you hold.")},
		{QRegularExpression{R"(arpeggio direction)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "The order the arpeggio plays its notes: up, down, up and down, or random.")},
		{QRegularExpression{R"(arpeggio mode)", ci},
			QT_TRANSLATE_NOOP("HoverHelp", "Free: each held note arpeggiates on its own. Sort: held notes take turns. Sync: all notes restart together.")},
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

struct KeywordHelp
{
	QRegularExpression pattern;
	const char* description;
};

//! Sound character of each built-in instrument, keyed by lower-case display name
const std::vector<std::pair<const char*, const char*>>& instrumentHelp()
{
	static const auto table = std::vector<std::pair<const char*, const char*>>{
		{"tripleoscillator", QT_TRANSLATE_NOOP("HoverHelp", "Classic analog-style synth. A great all-rounder for basses, leads, pads and plucks, and the best place to start learning synthesis.")},
		{"lb302", QT_TRANSLATE_NOOP("HoverHelp", "Squelchy, rubbery acid bass in the style of classic acid house. Plays one note at a time; slides and accents make it 'talk'.")},
		{"kicker", QT_TRANSLATE_NOOP("HoverHelp", "Synthesized kick drums: punchy club kicks, deep 808-style booms, plus toms and zaps.")},
		{"audiofileprocessor", QT_TRANSLATE_NOOP("HoverHelp", "Plays any audio file (sample) as an instrument: drum hits, vocal chops, one-shots or loops, pitched across the keyboard.")},
		{"slicert", QT_TRANSLATE_NOOP("HoverHelp", "Chops a drum loop or sample into slices you can trigger and rearrange from the keyboard. Great for breakbeats and flipping samples.")},
		{"sf2 player", QT_TRANSLATE_NOOP("HoverHelp", "Realistic sampled instruments from SoundFont (.sf2) files: pianos, strings, guitars, brass, full orchestras and drum kits.")},
		{"gig player", QT_TRANSLATE_NOOP("HoverHelp", "Realistic sampled instruments from GigaSampler (.gig) libraries, such as detailed pianos.")},
		{"patman", QT_TRANSLATE_NOOP("HoverHelp", "Simple sampled instruments from .pat files: General MIDI-style pianos, guitars, basses and drums.")},
		{"organic", QT_TRANSLATE_NOOP("HoverHelp", "Warm additive organ tones and soft, airy pads.")},
		{"vibed", QT_TRANSLATE_NOOP("HoverHelp", "Plucked and vibrating strings: harps, guitar-like plucks, harpsichords and bell-like tones.")},
		{"mallets", QT_TRANSLATE_NOOP("HoverHelp", "Modelled mallet percussion: marimba, vibraphone, glass, bells and tubular bells.")},
		{"monstro", QT_TRANSLATE_NOOP("HoverHelp", "Big, aggressive modulation synth: evolving pads, growling basses, wobbles and moving textures.")},
		{"watsyn", QT_TRANSLATE_NOOP("HoverHelp", "Wavetable synth with drawable waveforms: glassy, metallic, bell-like and evolving tones.")},
		{"bitinvader", QT_TRANSLATE_NOOP("HoverHelp", "Draw your own waveform by hand: lo-fi, buzzy, chiptune-style custom tones.")},
		{"xpressive", QT_TRANSLATE_NOOP("HoverHelp", "Builds sounds from math formulas: experimental, glitchy or chiptune tones for the adventurous.")},
		{"zynaddsubfx", QT_TRANSLATE_NOOP("HoverHelp", "Very powerful synth with a huge preset library: lush pads, choirs, strings, basses, leads and realistic-ish instruments.")},
		{"sid", QT_TRANSLATE_NOOP("HoverHelp", "Commodore 64 chip sound: gritty retro video-game leads, basses and arpeggios.")},
		{"freeboy", QT_TRANSLATE_NOOP("HoverHelp", "Game Boy chip sound: square-wave leads, bleepy basses and noise drums.")},
		{"nescaline", QT_TRANSLATE_NOOP("HoverHelp", "NES (8-bit Nintendo) chip sound: square leads, triangle basses and noise percussion.")},
		{"opulenz", QT_TRANSLATE_NOOP("HoverHelp", "FM synth like old PC sound cards (AdLib): retro FM bells, electric pianos, basses and organs.")},
		{"sfxr", QT_TRANSLATE_NOOP("HoverHelp", "Retro video-game sound effects: lasers, jumps, coins, power-ups and explosions.")},
		{"lv2", QT_TRANSLATE_NOOP("HoverHelp", "Loads third-party LV2 instruments. The sound depends on the plugin you load.")},
		{"vestige", QT_TRANSLATE_NOOP("HoverHelp", "Loads third-party VST instruments. The sound depends on the plugin you load.")},
		{"carla rack", QT_TRANSLATE_NOOP("HoverHelp", "Hosts third-party plugins (VST, LV2 and more). The sound depends on the plugins you load.")},
		{"carla patchbay", QT_TRANSLATE_NOOP("HoverHelp", "Hosts and wires together third-party plugins. The sound depends on the plugins you load.")},
	};
	return table;
}

//! What each built-in effect does to the sound, keyed by lower-case display name
const std::vector<std::pair<const char*, const char*>>& effectHelp()
{
	static const auto table = std::vector<std::pair<const char*, const char*>>{
		{"amplifier", QT_TRANSLATE_NOOP("HoverHelp", "Turns the sound up or down and moves it left or right. Use it to fix levels inside an effect chain.")},
		{"bassbooster", QT_TRANSLATE_NOOP("HoverHelp", "Adds weight and thump to the low end. Quick way to make kicks and basses hit harder; go easy or it gets muddy.")},
		{"bitcrush", QT_TRANSLATE_NOOP("HoverHelp", "Makes the sound crunchy and lo-fi, like old samplers and video games, by lowering its quality on purpose.")},
		{"compressor", QT_TRANSLATE_NOOP("HoverHelp", "Evens out loud and quiet parts so the sound is punchier and more consistent. Essential on vocals, drums and bass.")},
		{"crossover equalizer", QT_TRANSLATE_NOOP("HoverHelp", "Splits the sound into 4 frequency bands (lows to highs) so you can turn each one up or down or mute it.")},
		{"delay", QT_TRANSLATE_NOOP("HoverHelp", "Adds echoes that repeat after the sound. Sync it to the tempo for rhythmic echoes, or keep it short for thickness.")},
		{"dispersion", QT_TRANSLATE_NOOP("HoverHelp", "Smears the timing of different frequencies, giving laser-like zaps and 'pew' sounds. Experimental.")},
		{"dual filter", QT_TRANSLATE_NOOP("HoverHelp", "Two filters that cut away highs or lows. Use it to make a sound darker, thinner, or to sweep it for build-ups.")},
		{"dynamics processor", QT_TRANSLATE_NOOP("HoverHelp", "Shapes loudness with a drawable curve: can compress, expand, gate (silence quiet noise) or limit.")},
		{"equalizer", QT_TRANSLATE_NOOP("HoverHelp", "Boosts or cuts chosen frequencies to shape the tone: cut mud, add sparkle, make room for other sounds. Your main mixing tool.")},
		{"flanger", QT_TRANSLATE_NOOP("HoverHelp", "Adds a sweeping, swooshing 'jet plane' movement to the sound.")},
		{"frequency shifter", QT_TRANSLATE_NOOP("HoverHelp", "Shifts all frequencies by a fixed amount, giving metallic, robotic or endlessly rising phaser effects.")},
		{"granular pitch shifter", QT_TRANSLATE_NOOP("HoverHelp", "Changes the pitch without changing the speed, from subtle detuning to shimmering octave effects.")},
		{"lomm", QT_TRANSLATE_NOOP("HoverHelp", "Multiband compressor that makes a sound or mix loud, punchy and in-your-face (the 'OTT' style). Great on synths and drums.")},
		{"multitap echo", QT_TRANSLATE_NOOP("HoverHelp", "Several echoes at once, each with its own timing and tone, for rhythmic or spacious echo patterns.")},
		{"reverbsc", QT_TRANSLATE_NOOP("HoverHelp", "Adds room and space, as if the sound was played in a hall. Makes things sound bigger and further away.")},
		{"slew distortion", QT_TRANSLATE_NOOP("HoverHelp", "Distortion and saturation, from warm grit to harsh fuzz, with separate control over lows and highs.")},
		{"spectrumanalyzer", QT_TRANSLATE_NOOP("HoverHelp", "Doesn't change the sound: shows which frequencies (bass, mids, highs) are present, to help you mix.")},
		{"stereoenhancer effect", QT_TRANSLATE_NOOP("HoverHelp", "Makes the sound feel wider in stereo, spreading it further left and right.")},
		{"stereo matrix", QT_TRANSLATE_NOOP("HoverHelp", "Routes and mixes the left and right channels, e.g. to swap sides or turn stereo into mono.")},
		{"waveshaper effect", QT_TRANSLATE_NOOP("HoverHelp", "Distortion you can draw: bends the waveform to add warmth, grit or heavy crunch.")},
		{"peak controller", QT_TRANSLATE_NOOP("HoverHelp", "Doesn't change the sound: follows its loudness to move other knobs, e.g. for sidechain 'pumping'.")},
		{"oscilloscope", QT_TRANSLATE_NOOP("HoverHelp", "Doesn't change the sound: shows its waveform so you can see what is happening.")},
		{"vectorscope", QT_TRANSLATE_NOOP("HoverHelp", "Doesn't change the sound: shows how wide the stereo image is.")},
		{"ladspa", QT_TRANSLATE_NOOP("HoverHelp", "A third-party LADSPA effect.")},
		{"lv2", QT_TRANSLATE_NOOP("HoverHelp", "A third-party LV2 effect.")},
		{"vst", QT_TRANSLATE_NOOP("HoverHelp", "A third-party VST effect.")},
	};
	return table;
}

//! What a sample or preset sounds like, guessed from words in its name or folder
const std::vector<KeywordHelp>& soundKeywords()
{
	const auto ci = QRegularExpression::CaseInsensitiveOption;
	static const auto table = std::vector<KeywordHelp>{
		{QRegularExpression{R"(\b808\b)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "808: a deep, booming electronic bass drum, the backbone of trap and hip-hop low end.")},
		{QRegularExpression{R"(kick|bassdrum|bass_drum|\bbd\b)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Kick drum: the low thump that drives the beat, usually on every beat or on 1 and 3.")},
		{QRegularExpression{R"(snare|\bsd\b)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Snare drum: the sharp crack of the backbeat, usually on beats 2 and 4.")},
		{QRegularExpression{R"(clap)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Clap: a bright hand-clap hit, often layered with or used instead of the snare.")},
		{QRegularExpression{R"(hi-?hat|\bhh\b|\bhat)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Hi-hat: short ticking cymbal that keeps time. Closed hats are tight; open hats ring out.")},
		{QRegularExpression{R"(crash|ride|cymbal)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Cymbal: a ringing metallic hit. Crashes mark the start of a section; rides keep a steady pattern.")},
		{QRegularExpression{R"(\btom|tom\d)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Tom: a pitched drum, great for fills between sections.")},
		{QRegularExpression{R"(rim|shaker|tamb|conga|bongo|cowbell|clav\d|perc|latin)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Percussion: a small hit that adds groove and detail on top of the main drums.")},
		{QRegularExpression{R"(drum ?loop|beat|break)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Drum loop: a ready-made beat. Drop it on a sample track and match the song tempo.")},
		{QRegularExpression{R"(bass)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Bass: low notes that carry the groove and fill out the bottom of the mix.")},
		{QRegularExpression{R"(pad|string|choir|ambient|atmo)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Pad / strings: soft, sustained sound that fills the background and sets the mood.")},
		{QRegularExpression{R"(lead|solo|saw)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Lead: a bright sound that cuts through the mix, for melodies and hooks.")},
		{QRegularExpression{R"(pluck|harp|guitar|pizz)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Pluck: a short, plucked sound that fades quickly, great for riffs and arpeggios.")},
		{QRegularExpression{R"(piano|keys|organ|rhodes|clavi|harpsi)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Keys: piano or organ-style sound for chords and melodies.")},
		{QRegularExpression{R"(bell|chime|glock|mallet|marimba)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Bell: a clear, ringing tone for sparkly melodies and accents.")},
		{QRegularExpression{R"(brass|trumpet|horn|sax|flute|violin|cello|orchestr)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Orchestral / acoustic instrument sound.")},
		{QRegularExpression{R"(vocal|\bvox|voice)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Vocal: a voice sample, for chops, hooks and texture.")},
		{QRegularExpression{R"(chip|8-?bit|retro|nes\b|gameboy)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Chiptune: retro 8-bit video-game style sound.")},
		{QRegularExpression{R"(\bfx\b|effect|riser|sweep|explo|warp|scratch|noise|impact)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Sound effect: risers, sweeps and hits for transitions and drama.")},
		{QRegularExpression{R"(wave|shape|sine|square|saw|triangle)", ci}, QT_TRANSLATE_NOOP("HoverHelp", "Basic waveform: a raw tone used as the starting point for building synth sounds.")},
	};
	return table;
}

class FallbackToolTipFilter : public QObject
{
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject* watched, QEvent* event) override
	{
		if (event->type() != QEvent::ToolTip || !watched->isWidgetType()) { return false; }

		auto* widget = static_cast<QWidget*>(watched);
		// Respect explicit tooltips and controls that draw their own hover text
		if (!widget->toolTip().isEmpty()
			|| dynamic_cast<FloatModelEditorBase*>(widget) || dynamic_cast<Fader*>(widget)) { return false; }

		auto* view = dynamic_cast<ModelView*>(widget);
		if (view == nullptr || view->model() == nullptr || !enabled()) { return false; }

		const auto name = view->model()->displayName();
		if (name.isEmpty()) { return false; }

		QString usage;
		if (dynamic_cast<ComboBox*>(widget))
		{
			usage = QCoreApplication::translate("HoverHelp", "Click to pick an option, or scroll over it to step through the choices.");
		}
		else if (dynamic_cast<AutomatableButton*>(widget))
		{
			usage = QCoreApplication::translate("HoverHelp", "Click to switch it on or off.");
		}
		else if (dynamic_cast<LcdSpinBox*>(widget))
		{
			usage = QCoreApplication::translate("HoverHelp", "Drag up/down or scroll to change the number; double-click to type it.");
		}
		else { return false; }

		auto description = describeParameter(name);
		description = description.isEmpty() ? usage : description + ' ' + usage;
		QToolTip::showText(static_cast<QHelpEvent*>(event)->globalPos(), tip(name, description), widget);
		return true;
	}
};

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


QString describeInstrument(const QString& displayName)
{
	const auto key = displayName.trimmed().toLower();
	for (const auto& [name, description] : instrumentHelp())
	{
		if (key == QLatin1String(name)) { return tr(description); }
	}
	return QString{};
}


QString describeEffect(const QString& displayName)
{
	const auto key = displayName.trimmed().toLower();
	for (const auto& [name, description] : effectHelp())
	{
		if (key == QLatin1String(name)) { return tr(description); }
	}
	return QString{};
}


QString describeFile(const QString& path)
{
	const auto info = QFileInfo{path};
	const auto suffix = info.suffix().toLower();
	const auto folder = info.dir().dirName();
	const auto words = info.completeBaseName() + ' ' + folder;

	const auto soundType = [&]() -> QString {
		for (const auto& entry : soundKeywords())
		{
			if (entry.pattern.match(words).hasMatch()) { return tr(entry.description); }
		}
		return QString{};
	};

	if (suffix == "mmp" || suffix == "mmpz")
	{
		return tr("A song project. Double-click to open it (you will be asked to save your current song first).");
	}
	if (suffix == "mid" || suffix == "midi")
	{
		return tr("A MIDI file: notes only, no sound of its own. Double-click to import it as new instrument tracks.");
	}
	if (suffix == "sf2" || suffix == "sf3")
	{
		return tr("A SoundFont: a bank of realistic sampled instruments. Drag it onto a track to play it with Sf2 Player.");
	}
	if (suffix == "xpf" || suffix == "xiz")
	{
		// Presets live in a folder named after their instrument
		auto text = soundType();
		const auto instrument = describeInstrument(folder);
		if (!instrument.isEmpty())
		{
			text += (text.isEmpty() ? QString{} : QStringLiteral(" ")) + tr("Made with %1: %2").arg(folder, instrument);
		}
		return text + (text.isEmpty() ? QString{} : QStringLiteral(" "))
			+ tr("Drag it onto a track or into an editor to use it; click to hear a preview.");
	}

	static const auto audioSuffixes = QStringList{"wav", "ogg", "flac", "mp3", "aif", "aiff", "ds", "spx", "voc", "au", "raw"};
	if (audioSuffixes.contains(suffix))
	{
		auto text = soundType();
		static const auto bpm = QRegularExpression{R"((\d{2,3})\s*bpm)", QRegularExpression::CaseInsensitiveOption};
		if (const auto match = bpm.match(info.completeBaseName()); match.hasMatch())
		{
			text += (text.isEmpty() ? QString{} : QStringLiteral(" ")) + tr("Recorded at %1 BPM.").arg(match.captured(1));
		}
		return text + (text.isEmpty() ? QString{} : QStringLiteral(" "))
			+ tr("Click to preview it; drag it onto a track, into the Pattern Editor, or onto an instrument to use it.");
	}
	return QString{};
}


void installFallbackToolTips()
{
	static auto* filter = new FallbackToolTipFilter{qApp};
	qApp->installEventFilter(filter);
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
