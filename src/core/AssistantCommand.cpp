/*
 * AssistantCommand.cpp - plain-language commands for the Music OS assistant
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

#include "AssistantCommand.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>

namespace lmms::assistant
{

namespace
{

//! Marker target meaning "the track the previous step created or touched"
const QString LastTrack = QStringLiteral("@last");

constexpr double DefaultNudgeDb = 3.0;
constexpr double DefaultPanAmount = 50.0;

const std::array<std::pair<Action, const char*>, 16> ActionNames = {{
	{Action::AddTrack, "add_track"},
	{Action::AddEffect, "add_effect"},
	{Action::RemoveEffect, "remove_effect"},
	{Action::SetVolume, "set_volume"},
	{Action::SetPan, "set_pan"},
	{Action::Mute, "mute"},
	{Action::Unmute, "unmute"},
	{Action::Solo, "solo"},
	{Action::Unsolo, "unsolo"},
	{Action::RenameTrack, "rename_track"},
	{Action::SetTempo, "set_tempo"},
	{Action::Play, "play"},
	{Action::Stop, "stop"},
	{Action::Undo, "undo"},
	{Action::ListTracks, "list_tracks"},
	{Action::Help, "help"},
}};

QRegularExpression re(const QString& pattern)
{
	return QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption);
}

QString titleCase(const QString& text)
{
	QStringList words = text.simplified().split(' ', Qt::SkipEmptyParts);
	for (auto& word : words)
	{
		if (!word.isEmpty() && word.at(0).isLetter()) { word[0] = word.at(0).toUpper(); }
	}
	return words.join(' ');
}

//! Strip filler words around a spoken track or effect name, keeping the original casing.
QString cleanPhrase(QString phrase)
{
	phrase = phrase.simplified();
	static const auto leading = re(R"(^(?:the|my|a|an|some|our|this|that)\s+)");
	static const auto trailing = re(R"(\s+(?:track|channel|mixer channel|mixer track|bus|please|for me|now)$)");
	static const auto possessive = re(R"((?:'s|s')$)");
	QString previous;
	while (previous != phrase)
	{
		previous = phrase;
		phrase.remove(leading);
		phrase.remove(trailing);
		phrase = phrase.simplified();
	}
	if (phrase.endsWith("'s") || phrase.endsWith("s'")) { phrase.remove(possessive); }
	return phrase;
}

QString cleanTarget(const QString& phrase)
{
	static const auto pronoun = re(R"(^(?:it|that|this|that one|this one|them)$)");
	static const auto volumeWords = re(R"(\b(?:volume|level|gain)\b(?:\s+(?:of|on|for))?)");
	QString target = phrase;
	target.remove(volumeWords);
	target = cleanPhrase(target);
	if (target.isEmpty() || pronoun.match(target).hasMatch()) { return LastTrack; }
	if (re(R"(^(?:master|main|master bus|master channel|mix|whole mix|everything|the mix)$)").match(target).hasMatch())
	{
		return QStringLiteral("master");
	}
	return target;
}

VolumeUnit unitFrom(const QString& unit)
{
	return unit.startsWith("d", Qt::CaseInsensitive) ? VolumeUnit::Decibel : VolumeUnit::Percent;
}

const QString Number = QStringLiteral(R"((-?\d+(?:\.\d+)?))");
const QString Unit = QStringLiteral(R"(\s*(%|percent|db|decibels?)?)");

bool isEffectWord(const QString& phrase)
{
	return !effectPluginFor(phrase).isEmpty();
}

//! Try to turn one clause ("put reverb on the vocals") into a command.
std::optional<Command> parseClause(QString clause, const QString& lastTarget)
{
	auto resolve = [&](const QString& target) { return target == LastTrack && !lastTarget.isEmpty() ? lastTarget : target; };
	QRegularExpressionMatch m;
	Command cmd;

	// Simple one-word style commands
	if (re(R"(^(?:undo|undo (?:that|it|last|the last (?:change|step|thing)))$)").match(clause).hasMatch())
	{
		cmd.action = Action::Undo;
		return cmd;
	}
	if (re(R"(^(?:play|start|hit play|start playback|start playing|play (?:it|the song|the track|the project|song))$)").match(clause).hasMatch())
	{
		cmd.action = Action::Play;
		return cmd;
	}
	if (re(R"(^(?:stop|pause|stop playback|stop playing|stop (?:it|the song|the music))$)").match(clause).hasMatch())
	{
		cmd.action = Action::Stop;
		return cmd;
	}
	if (re(R"(^(?:help|commands|what can you do|what do you do)$)").match(clause).hasMatch())
	{
		cmd.action = Action::Help;
		return cmd;
	}
	if (re(R"(^(?:list|show|show me|what are|what's|whats|which are)\s+(?:all\s+)?(?:the\s+|my\s+)?tracks\b)").match(clause).hasMatch())
	{
		cmd.action = Action::ListTracks;
		return cmd;
	}

	// Tempo: "set the tempo to 140", "140 bpm", "make it 90 bpm"
	if (clause.contains(re(R"(\b(?:tempo|bpm)\b)")))
	{
		m = re(R"(\b(?:tempo|bpm)\b(?:\s+(?:to|at|of|=))?\s*)" + Number).match(clause);
		if (!m.hasMatch()) { m = re(Number + R"(\s*bpm\b)").match(clause); }
		if (m.hasMatch())
		{
			cmd.action = Action::SetTempo;
			cmd.value = m.captured(1).toDouble();
			return cmd;
		}
	}

	// Rename: "rename track 1 to bass"
	m = re(R"(^rename\s+(.+?)\s+(?:to|as)\s+(.+)$)").match(clause);
	if (m.hasMatch())
	{
		cmd.action = Action::RenameTrack;
		cmd.target = resolve(cleanTarget(m.captured(1)));
		cmd.name = m.captured(2).simplified();
		return cmd;
	}

	// Mute / solo
	m = re(R"(^(mute|un-?mute|solo|un-?solo)\s+(.+)$)").match(clause);
	if (m.hasMatch())
	{
		const QString verb = m.captured(1).toLower().remove('-');
		cmd.action = verb == "mute" ? Action::Mute
			: verb == "unmute" ? Action::Unmute
			: verb == "solo" ? Action::Solo
			: Action::Unsolo;
		cmd.target = resolve(cleanTarget(m.captured(2)));
		return cmd;
	}

	// Remove effects: "remove the reverb from vocals", "clear all effects on the drums"
	m = re(R"(^(?:remove|delete|clear|strip|take off|get rid of|bypass)\s+(?:all\s+(?:of\s+)?)?(?:the\s+)?(.+?)\s+(?:from|on|off(?:\s+of)?)\s+(.+)$)").match(clause);
	if (m.hasMatch())
	{
		const QString what = cleanPhrase(m.captured(1));
		const bool everything = re(R"(^(?:effects?|fx|plugins?|everything)$)").match(what).hasMatch();
		if (everything || isEffectWord(what))
		{
			cmd.action = Action::RemoveEffect;
			cmd.plugin = everything ? QString() : what;
			cmd.target = resolve(cleanTarget(m.captured(2)));
			return cmd;
		}
	}

	// Pan: "pan the hats left", "pan guitar 30% right", "pan keys to -20", "center the bass"
	m = re(R"(^pan\s+(.+?)\s+(\d+(?:\.\d+)?)\s*%?\s+(?:to\s+the\s+)?(left|right)$)").match(clause);
	if (m.hasMatch())
	{
		cmd.action = Action::SetPan;
		cmd.target = resolve(cleanTarget(m.captured(1)));
		const double amount = m.captured(2).toDouble();
		cmd.value = m.captured(3).toLower() == "left" ? -amount : amount;
		return cmd;
	}
	m = re(R"(^pan\s+(.+?)\s+(?:to\s+(?:the\s+)?)?(?:(hard|fully|all the way)\s+)?(left|right|center|centre|middle)(?:\s+(?:by\s+)?(\d+(?:\.\d+)?)\s*%?)?$)").match(clause);
	if (m.hasMatch())
	{
		cmd.action = Action::SetPan;
		cmd.target = resolve(cleanTarget(m.captured(1)));
		const QString side = m.captured(3).toLower();
		double amount = m.captured(4).isEmpty() ? DefaultPanAmount : m.captured(4).toDouble();
		if (!m.captured(2).isEmpty()) { amount = 100.0; }
		cmd.value = side == "left" ? -amount : side == "right" ? amount : 0.0;
		return cmd;
	}
	m = re(R"(^pan\s+(.+?)\s+(?:to\s+)?)" + Number + "$").match(clause);
	if (m.hasMatch())
	{
		cmd.action = Action::SetPan;
		cmd.target = resolve(cleanTarget(m.captured(1)));
		cmd.value = m.captured(2).toDouble();
		return cmd;
	}
	m = re(R"(^(?:center|centre)\s+(.+)$)").match(clause);
	if (m.hasMatch())
	{
		cmd.action = Action::SetPan;
		cmd.target = resolve(cleanTarget(m.captured(1)));
		cmd.value = 0.0;
		return cmd;
	}

	// Absolute volume
	m = re(R"(^(?:set|make|bring|put|change|turn)\s+(?:the\s+)?(?:volume|level|gain)\s+(?:of|on|for)\s+(.+?)\s+to\s+)" + Number + Unit + "$").match(clause);
	if (!m.hasMatch())
	{
		m = re(R"(^(?:set|make|bring|put|change|turn)\s+(.+?)\s+(?:volume|level|gain)\s+(?:to|at)\s+)" + Number + Unit + "$").match(clause);
	}
	if (!m.hasMatch())
	{
		m = re(R"(^(?:set|make|bring|put|turn)\s+(.+?)\s+(?:down\s+|up\s+)?to\s+)" + Number + R"(\s*(%|percent|db|decibels?)$)").match(clause);
	}
	if (m.hasMatch())
	{
		cmd.action = Action::SetVolume;
		cmd.target = resolve(cleanTarget(m.captured(1)));
		cmd.value = m.captured(2).toDouble();
		cmd.unit = unitFrom(m.captured(3));
		return cmd;
	}

	// Relative volume: "turn up the vocals", "turn the drums down by 3 db", "make the bass louder"
	auto relativeVolume = [&](const QString& target, bool up, const QString& amount, const QString& unit) {
		cmd.action = Action::SetVolume;
		cmd.target = resolve(cleanTarget(target));
		cmd.relative = true;
		const double size = amount.isEmpty() ? DefaultNudgeDb : amount.toDouble();
		cmd.unit = amount.isEmpty() ? VolumeUnit::Decibel : unitFrom(unit);
		cmd.value = up ? size : -size;
		return cmd;
	};
	const QString by = R"((?:\s+(?:by\s+)?(\d+(?:\.\d+)?)\s*(%|percent|db|decibels?)?)?$)";
	m = re(R"(^(?:turn|bring|push|pull)\s+(up|down)\s+(.+?))" + by).match(clause);
	if (m.hasMatch()) { return relativeVolume(m.captured(2), m.captured(1).toLower() == "up", m.captured(3), m.captured(4)); }
	m = re(R"(^(?:turn|bring|push|pull)\s+(.+?)\s+(up|down))" + by).match(clause);
	if (m.hasMatch()) { return relativeVolume(m.captured(1), m.captured(2).toLower() == "up", m.captured(3), m.captured(4)); }
	m = re(R"(^make\s+(.+?)\s+(louder|quieter|softer|lower|higher))" + by).match(clause);
	if (m.hasMatch())
	{
		const QString dir = m.captured(2).toLower();
		return relativeVolume(m.captured(1), dir == "louder" || dir == "higher", m.captured(3), m.captured(4));
	}
	m = re(R"(^(raise|boost|increase|lower|reduce|decrease|drop)\s+(?:the\s+)?(?:volume|level|gain)\s+(?:of|on|for)\s+(.+?))" + by).match(clause);
	if (!m.hasMatch())
	{
		m = re(R"(^(raise|boost|increase|lower|reduce|decrease|drop)\s+(.+?)(?:\s+(?:volume|level|gain)))" + by).match(clause);
	}
	if (m.hasMatch())
	{
		const QString dir = m.captured(1).toLower();
		const bool up = dir == "raise" || dir == "boost" || dir == "increase";
		return relativeVolume(m.captured(2), up, m.captured(3), m.captured(4));
	}

	// Add an effect: "put reverb on the vocals", "add a compressor to the drums"
	m = re(R"(^(?:add|put|apply|insert|throw|slap|stick|use|load)\s+(?:an?\s+|some\s+|the\s+|more\s+)?(.+?)\s+(?:on|to|onto|in|into|across|over)\s+(.+)$)").match(clause);
	if (m.hasMatch() && !m.captured(1).contains(re(R"(\b(?:track|channel)s?\b)")))
	{
		cmd.action = Action::AddEffect;
		cmd.plugin = cleanPhrase(m.captured(1));
		cmd.target = resolve(cleanTarget(m.captured(2)));
		return cmd;
	}
	// ... or without a target, right after making a track: "add a track called keys and add reverb"
	m = re(R"(^(?:add|put|apply|insert)\s+(?:an?\s+|some\s+)?(.+)$)").match(clause);
	if (m.hasMatch() && isEffectWord(cleanPhrase(m.captured(1))))
	{
		cmd.action = Action::AddEffect;
		cmd.plugin = cleanPhrase(m.captured(1));
		cmd.target = resolve(LastTrack);
		return cmd;
	}

	// Add a track: "add a track", "add a bass track called Sub with lb302", "new vocal track"
	m = re(R"(^(?:add|create|make|insert|new|give me|i need)\s+(?:me\s+)?(?:an?\s+|another\s+|one\s+more\s+|one\s+)?(?:new\s+)?(.*?)\s*\b(?:track|channel)\b(.*)$)").match(clause);
	if (m.hasMatch())
	{
		cmd.action = Action::AddTrack;
		const QString descriptor = m.captured(1).simplified();
		const QString rest = m.captured(2).simplified();

		const auto named = re(R"((?:called|named|titled)\s+(.+?)(?=\s+(?:with|using)\b|$))").match(rest);
		const auto with = re(R"((?:with|using)\s+(?:an?\s+|the\s+)?(.+?)(?:\s+(?:on it|instrument|synth))?(?=\s+(?:called|named|titled)\b|$))").match(rest);
		if (named.hasMatch()) { cmd.name = named.captured(1).simplified().remove(QRegularExpression(R"(^["']|["']$)")); }
		if (with.hasMatch()) { cmd.plugin = with.captured(1).simplified(); }

		static const auto sampleWords = re(R"(^(?:sample|audio|vocal|vocals|voice|recording|wav)$)");
		static const auto plainWords = re(R"(^(?:instrument|midi|empty|blank|sample|audio)?$)");
		if (sampleWords.match(descriptor).hasMatch())
		{
			cmd.trackKind = TrackKind::Sample;
		}
		else if (cmd.plugin.isEmpty() && !instrumentPluginFor(descriptor).isEmpty())
		{
			cmd.plugin = descriptor;
		}
		if (cmd.name.isEmpty() && !plainWords.match(descriptor).hasMatch())
		{
			cmd.name = titleCase(descriptor);
		}
		return cmd;
	}

	return std::nullopt;
}

QStringList splitClauses(const QString& text)
{
	QString normalized = text;
	normalized.replace(QChar(0x2019), '\'').replace(QChar(0x2018), '\'');
	normalized.replace(QChar(0x201C), '"').replace(QChar(0x201D), '"');
	normalized = normalized.simplified();

	static const auto separators = re(R"(\s*(?:;|\.(?=\s|$)|!|\?|,?\s+and then\s+|,?\s+then\s+|,\s+(?:and\s+)?|\s+also\s+)\s*)");
	static const auto verbAfterAnd = re(
		R"(\s+and\s+(?=(?:add|put|apply|insert|set|turn|bring|pan|mute|unmute|solo|unsolo|rename|play|stop|undo|make|create|remove|delete|clear|raise|lower|boost|reduce|center|centre)\b))");
	static const auto politeness = re(
		R"(^(?:(?:hey|ok|okay|please|can you|could you|would you|will you|i want to|i'd like to|i would like to|let's|lets|go ahead and|now|and|also|just)\s+)+)");
	static const auto trailingPoliteness = re(R"(\s+(?:please|for me|thanks|thank you)$)");

	QStringList clauses;
	for (const auto& part : normalized.split(separators, Qt::SkipEmptyParts))
	{
		for (auto piece : part.split(verbAfterAnd, Qt::SkipEmptyParts))
		{
			piece.remove(politeness);
			piece.remove(trailingPoliteness);
			piece = piece.simplified();
			if (!piece.isEmpty()) { clauses << piece; }
		}
	}
	return clauses;
}

QString optString(const QJsonObject& obj, const char* key)
{
	return obj.value(QLatin1String(key)).toString().trimmed();
}

} // namespace


QString actionName(Action action)
{
	for (const auto& [a, name] : ActionNames)
	{
		if (a == action) { return QString::fromLatin1(name); }
	}
	return {};
}

std::optional<Action> actionFromName(const QString& name)
{
	const QString key = name.trimmed().toLower().replace(' ', '_').replace('-', '_');
	for (const auto& [a, n] : ActionNames)
	{
		if (key == QLatin1String(n)) { return a; }
	}
	return std::nullopt;
}


QString normalizeName(const QString& name)
{
	QString n = name.toLower();
	n.replace(QRegularExpression(R"([^a-z0-9#+ ]+)"), " ");
	n = cleanPhrase(n.simplified());
	return n;
}


int matchScore(const QString& spoken, const QString& actual)
{
	const QString a = normalizeName(spoken);
	const QString b = normalizeName(actual);
	if (a.isEmpty() || b.isEmpty()) { return 0; }
	if (a == b) { return 100; }

	auto singular = [](QString s) { return s.endsWith('s') && s.size() > 3 ? s.chopped(1) : s; };
	if (singular(a) == singular(b)) { return 90; }
	if (b.startsWith(a) || a.startsWith(b)) { return std::min(a.size(), b.size()) >= 3 ? 70 : 0; }

	const QRegularExpression wordA("\\b" + QRegularExpression::escape(singular(a)));
	if (a.size() >= 3 && b.contains(wordA)) { return 50; }
	const QRegularExpression wordB("\\b" + QRegularExpression::escape(singular(b)));
	if (b.size() >= 3 && a.contains(wordB)) { return 40; }
	return 0;
}


QString effectPluginFor(const QString& spoken)
{
	static const QHash<QString, QString> aliases = {
		{"reverb", "reverbsc"}, {"verb", "reverbsc"}, {"reverbsc", "reverbsc"}, {"room", "reverbsc"},
		{"hall", "reverbsc"}, {"hall reverb", "reverbsc"}, {"room reverb", "reverbsc"}, {"space", "reverbsc"},
		{"delay", "delay"}, {"echo", "delay"}, {"slapback", "delay"}, {"ping pong", "delay"},
		{"multitap echo", "multitapecho"}, {"multitap delay", "multitapecho"}, {"multitap", "multitapecho"},
		{"compressor", "compressor"}, {"compression", "compressor"}, {"comp", "compressor"},
		{"limiter", "compressor"}, {"glue", "compressor"}, {"glue compressor", "compressor"},
		{"eq", "eq"}, {"equalizer", "eq"}, {"equaliser", "eq"}, {"equalization", "eq"}, {"parametric eq", "eq"},
		{"crossover eq", "crossovereq"}, {"crossover", "crossovereq"},
		{"ott", "lomm"}, {"multiband compressor", "lomm"}, {"multiband", "lomm"}, {"lomm", "lomm"},
		{"distortion", "waveshaper"}, {"saturation", "waveshaper"}, {"drive", "waveshaper"},
		{"overdrive", "waveshaper"}, {"waveshaper", "waveshaper"}, {"saturator", "waveshaper"},
		{"slew distortion", "slewdistortion"},
		{"bitcrush", "bitcrush"}, {"bitcrusher", "bitcrush"}, {"lofi", "bitcrush"}, {"lo fi", "bitcrush"},
		{"flanger", "flanger"}, {"flange", "flanger"},
		{"filter", "dualfilter"}, {"low pass", "dualfilter"}, {"lowpass", "dualfilter"}, {"high pass", "dualfilter"},
		{"highpass", "dualfilter"}, {"low pass filter", "dualfilter"}, {"high pass filter", "dualfilter"},
		{"dual filter", "dualfilter"},
		{"bass boost", "bassbooster"}, {"bass booster", "bassbooster"}, {"bassbooster", "bassbooster"},
		{"stereo widener", "stereoenhancer"}, {"widener", "stereoenhancer"}, {"stereo enhancer", "stereoenhancer"},
		{"width", "stereoenhancer"}, {"stereo width", "stereoenhancer"},
		{"stereo matrix", "stereomatrix"},
		{"amplifier", "amplifier"}, {"amp", "amplifier"}, {"gain", "amplifier"}, {"utility", "amplifier"},
		{"spectrum analyzer", "analyzer"}, {"spectrum analyser", "analyzer"}, {"analyzer", "analyzer"},
		{"analyser", "analyzer"}, {"spectrum", "analyzer"},
		{"pitch shifter", "granularpitchshifter"}, {"pitch shift", "granularpitchshifter"},
		{"frequency shifter", "frequencyshifter"}, {"dispersion", "dispersion"},
		{"dynamics processor", "dynamicsprocessor"}, {"dynamics", "dynamicsprocessor"},
		{"gate", "dynamicsprocessor"}, {"noise gate", "dynamicsprocessor"}, {"expander", "dynamicsprocessor"},
		{"oscilloscope", "oscilloscope"}, {"vectorscope", "vectorscope"},
	};
	QString key = spoken.toLower();
	key.replace(QRegularExpression(R"([^a-z0-9 ]+)"), " ");
	key = cleanPhrase(key.simplified());
	key.remove(re(R"(\s+(?:effect|plugin|fx)$)"));
	key = key.simplified();
	if (const auto it = aliases.constFind(key); it != aliases.constEnd()) { return it.value(); }
	if (key.endsWith('s'))
	{
		if (const auto it = aliases.constFind(key.chopped(1)); it != aliases.constEnd()) { return it.value(); }
	}
	return {};
}


QList<QPair<QString, QString>> effectSettingsFor(const QString& spoken)
{
	QString key = spoken.toLower();
	key.replace(QRegularExpression(R"([^a-z0-9 ]+)"), " ");
	key = cleanPhrase(key.simplified());
	key.remove(re(R"(\s+(?:effect|plugin|fx|filter)$)"));
	key = key.simplified();

	if (key == "limiter") { return {{"limiter", "1"}}; }
	// Dual Filter: use only filter 1 (mix -1), switched to the requested type
	if (key == "high pass" || key == "highpass" || key == "hi pass")
	{
		return {{"filter1", "1"}, {"cut1", "120"}, {"enabled2", "0"}, {"mix", "-1"}};
	}
	if (key == "low pass" || key == "lowpass" || key == "lo pass")
	{
		return {{"filter1", "0"}, {"cut1", "5000"}, {"enabled2", "0"}, {"mix", "-1"}};
	}
	return {};
}


QString instrumentPluginFor(const QString& spoken)
{
	static const QHash<QString, QString> aliases = {
		{"synth", "tripleoscillator"}, {"triple oscillator", "tripleoscillator"}, {"tripleoscillator", "tripleoscillator"},
		{"3osc", "tripleoscillator"}, {"3xosc", "tripleoscillator"}, {"lead", "tripleoscillator"}, {"pad", "tripleoscillator"},
		{"303", "lb302"}, {"lb302", "lb302"}, {"acid", "lb302"}, {"acid bass", "lb302"},
		{"kick", "kicker"}, {"kicker", "kicker"}, {"kick drum", "kicker"}, {"808", "kicker"},
		{"sampler", "audiofileprocessor"}, {"audiofileprocessor", "audiofileprocessor"}, {"audio file processor", "audiofileprocessor"},
		{"soundfont", "sf2player"}, {"sf2", "sf2player"}, {"sf2 player", "sf2player"}, {"piano", "sf2player"},
		{"zyn", "zynaddsubfx"}, {"zynaddsubfx", "zynaddsubfx"},
		{"organ", "organic"}, {"organic", "organic"},
		{"monstro", "monstro"}, {"watsyn", "watsyn"}, {"bitinvader", "bitinvader"}, {"bit invader", "bitinvader"},
		{"nes", "nes"}, {"nescaline", "nes"}, {"chiptune", "nes"}, {"sid", "sid"}, {"c64", "sid"},
		{"opulenz", "opulenz"}, {"fm", "opulenz"}, {"fm synth", "opulenz"},
		{"vibed", "vibedstrings"}, {"strings", "vibedstrings"}, {"xpressive", "xpressive"},
		{"slicer", "slicert"}, {"slicert", "slicert"}, {"freeboy", "freeboy"}, {"gameboy", "freeboy"},
		{"sfxr", "sfxr"}, {"patman", "patman"}, {"gig", "gigplayer"}, {"gig player", "gigplayer"},
	};
	QString key = spoken.toLower();
	key.replace(QRegularExpression(R"([^a-z0-9 ]+)"), " ");
	key = cleanPhrase(key.simplified());
	key.remove(re(R"(\s+(?:instrument|plugin|synth)$)"));
	key = key.simplified();
	if (const auto it = aliases.constFind(key); it != aliases.constEnd()) { return it.value(); }
	return {};
}


ParseResult parseText(const QString& text)
{
	ParseResult result;
	QString lastTarget;
	for (const auto& clause : splitClauses(text))
	{
		auto cmd = parseClause(clause, lastTarget);
		if (!cmd)
		{
			result.unparsed << clause;
			continue;
		}
		if (cmd->action == Action::AddTrack)
		{
			lastTarget = LastTrack; // the executor knows which track it just made
		}
		else if (!cmd->target.isEmpty() && cmd->target != "master")
		{
			lastTarget = cmd->target;
		}
		result.commands.push_back(*cmd);
	}
	return result;
}


ParseResult parseJson(const QByteArray& json, QString* error)
{
	ParseResult result;
	QJsonParseError parseError;
	QByteArray body = json.trimmed();
	// Some models wrap JSON in a markdown fence; take the outermost object.
	const auto start = body.indexOf('{');
	const auto end = body.lastIndexOf('}');
	if (start >= 0 && end > start) { body = body.mid(start, end - start + 1); }

	const auto doc = QJsonDocument::fromJson(body, &parseError);
	if (!doc.isObject())
	{
		if (error) { *error = parseError.errorString(); }
		return result;
	}
	const auto root = doc.object();
	result.reply = optString(root, "reply");

	for (const auto& item : root.value("actions").toArray())
	{
		const auto obj = item.toObject();
		const auto action = actionFromName(optString(obj, "action"));
		if (!action)
		{
			result.unparsed << optString(obj, "action");
			continue;
		}
		Command cmd;
		cmd.action = *action;
		cmd.target = optString(obj, "target");
		if (cmd.target.isEmpty() || cmd.target.compare("last", Qt::CaseInsensitive) == 0) { cmd.target = cmd.target.isEmpty() ? QString() : LastTrack; }
		cmd.trackKind = optString(obj, "type").compare("sample", Qt::CaseInsensitive) == 0 ? TrackKind::Sample : TrackKind::Instrument;
		cmd.plugin = optString(obj, "plugin");
		cmd.name = optString(obj, "name");
		if (obj.value("value").isDouble()) { cmd.value = obj.value("value").toDouble(); }
		cmd.unit = unitFrom(optString(obj, "unit"));
		cmd.relative = obj.value("relative").toBool(false);
		result.commands.push_back(cmd);
	}
	return result;
}


QJsonObject responseSchema()
{
	QJsonArray actionNames;
	for (const auto& [a, name] : ActionNames) { actionNames.append(QString::fromLatin1(name)); }

	const QJsonObject actionSchema{
		{"type", "object"},
		{"properties", QJsonObject{
			{"action", QJsonObject{{"type", "string"}, {"enum", actionNames}}},
			{"target", QJsonObject{{"type", "string"}}},
			{"type", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"instrument", "sample"}}}},
			{"plugin", QJsonObject{{"type", "string"}}},
			{"name", QJsonObject{{"type", "string"}}},
			{"value", QJsonObject{{"type", "number"}}},
			{"unit", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"percent", "db"}}}},
			{"relative", QJsonObject{{"type", "boolean"}}},
		}},
		{"required", QJsonArray{"action"}},
	};
	return QJsonObject{
		{"type", "object"},
		{"properties", QJsonObject{
			{"reply", QJsonObject{{"type", "string"}}},
			{"actions", QJsonObject{{"type", "array"}, {"items", actionSchema}}},
		}},
		{"required", QJsonArray{"reply", "actions"}},
	};
}


QString actionReference()
{
	return QStringLiteral(
		"Actions (JSON objects in \"actions\", run in order):\n"
		"- add_track: type \"instrument\" or \"sample\"; optional plugin (instrument, e.g. tripleoscillator, lb302, kicker, sf2player) and name.\n"
		"- add_effect: target (track name, or \"master\"), plugin (effect, e.g. reverb, delay, compressor, eq, distortion, bitcrush, filter, stereo widener, ott).\n"
		"- remove_effect: target; plugin, or leave plugin empty to remove every effect on that channel.\n"
		"- set_volume: target, value, unit \"percent\" (100 = default) or \"db\"; relative true to change by value instead of setting it.\n"
		"- set_pan: target, value from -100 (hard left) to 100 (hard right), 0 is center.\n"
		"- mute, unmute, solo, unsolo: target.\n"
		"- rename_track: target, name.\n"
		"- set_tempo: value in BPM.\n"
		"- play, stop, undo, list_tracks, help: no fields.\n"
		"Use target \"last\" for the track created by an earlier action in the same request.");
}


QString describe(const Command& c)
{
	auto targetText = [&] {
		if (c.target == LastTrack) { return QStringLiteral("the new track"); }
		if (c.target.isEmpty()) { return QStringLiteral("(no track named)"); }
		return c.target;
	};
	auto number = [](double v) { return QString::number(v, 'g', 4); };
	switch (c.action)
	{
	case Action::AddTrack:
	{
		QString text = c.trackKind == TrackKind::Sample ? QStringLiteral("Add a sample track") : QStringLiteral("Add an instrument track");
		if (!c.name.isEmpty()) { text += QStringLiteral(" called %1").arg(c.name); }
		if (!c.plugin.isEmpty()) { text += QStringLiteral(" with %1").arg(c.plugin); }
		return text;
	}
	case Action::AddEffect: return QStringLiteral("Add %1 to %2").arg(c.plugin, targetText());
	case Action::RemoveEffect:
		return c.plugin.isEmpty() ? QStringLiteral("Remove all effects from %1").arg(targetText())
			: QStringLiteral("Remove %1 from %2").arg(c.plugin, targetText());
	case Action::SetVolume:
	{
		const QString unit = c.unit == VolumeUnit::Decibel ? QStringLiteral(" dB") : QStringLiteral("%");
		const double v = c.value.value_or(0);
		if (c.relative)
		{
			return QStringLiteral("Turn %1 %2 by %3%4").arg(targetText(), v >= 0 ? "up" : "down", number(std::abs(v)), unit);
		}
		return QStringLiteral("Set %1 volume to %2%3").arg(targetText(), number(v), unit);
	}
	case Action::SetPan:
	{
		const double v = c.value.value_or(0);
		if (v == 0) { return QStringLiteral("Pan %1 to center").arg(targetText()); }
		return QStringLiteral("Pan %1 %2% %3").arg(targetText(), number(std::abs(v)), v < 0 ? "left" : "right");
	}
	case Action::Mute: return QStringLiteral("Mute %1").arg(targetText());
	case Action::Unmute: return QStringLiteral("Unmute %1").arg(targetText());
	case Action::Solo: return QStringLiteral("Solo %1").arg(targetText());
	case Action::Unsolo: return QStringLiteral("Unsolo %1").arg(targetText());
	case Action::RenameTrack: return QStringLiteral("Rename %1 to %2").arg(targetText(), c.name);
	case Action::SetTempo: return QStringLiteral("Set tempo to %1 BPM").arg(number(c.value.value_or(0)));
	case Action::Play: return QStringLiteral("Play");
	case Action::Stop: return QStringLiteral("Stop");
	case Action::Undo: return QStringLiteral("Undo");
	case Action::ListTracks: return QStringLiteral("List tracks");
	case Action::Help: return QStringLiteral("Help");
	}
	return {};
}

} // namespace lmms::assistant
