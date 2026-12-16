/*
 * AssistantCommand.h - plain-language commands for the Music OS assistant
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

#ifndef LMMS_ASSISTANT_COMMAND_H
#define LMMS_ASSISTANT_COMMAND_H

#include <optional>
#include <vector>

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

#include "lmms_export.h"

namespace lmms::assistant
{

//! Everything the assistant can do. Each action maps to an existing LMMS operation.
enum class Action
{
	AddTrack,      //!< create an instrument or sample track
	AddEffect,     //!< add an effect to a track's mixer channel (or the master)
	RemoveEffect,  //!< remove one effect type, or all effects, from a channel
	SetVolume,     //!< track volume, in percent or dB, absolute or relative
	SetPan,        //!< track panning, -100 (left) .. 100 (right)
	Mute,
	Unmute,
	Solo,
	Unsolo,
	RenameTrack,
	SetTempo,      //!< song tempo in BPM
	Play,
	Stop,
	Undo,
	ListTracks,
	Help
};

enum class TrackKind
{
	Instrument,
	Sample
};

enum class VolumeUnit
{
	Percent,
	Decibel
};

//! One step the assistant will carry out. Only the fields an action needs are set.
struct LMMS_EXPORT Command
{
	Action action = Action::Help;
	QString target;                 //!< track or mixer channel, as the user said it ("master" for the master)
	TrackKind trackKind = TrackKind::Instrument;
	QString plugin;                 //!< effect or instrument, as the user said it ("reverb", "303")
	QString name;                   //!< new track name for AddTrack / RenameTrack
	std::optional<double> value;    //!< volume, pan or tempo
	VolumeUnit unit = VolumeUnit::Percent;
	bool relative = false;          //!< value is a change ("turn it up 3 dB"), not a new level

	bool operator==(const Command& other) const = default;
};

struct LMMS_EXPORT ParseResult
{
	std::vector<Command> commands;
	QStringList unparsed;           //!< parts of the request the rules did not understand
	QString reply;                  //!< text from the language model, if any

	bool fullyUnderstood() const { return !commands.empty() && unparsed.isEmpty(); }
};

//! Built-in rule-based parser: understands common phrasings with no AI installed.
LMMS_EXPORT ParseResult parseText(const QString& text);

//! Parse the JSON a language model returns ({"reply": "...", "actions": [...]}).
LMMS_EXPORT ParseResult parseJson(const QByteArray& json, QString* error = nullptr);

//! JSON schema that constrains the language model's answer (Ollama "format").
LMMS_EXPORT QJsonObject responseSchema();

//! Short description of the actions, for the language model's system prompt.
LMMS_EXPORT QString actionReference();

LMMS_EXPORT QString actionName(Action action);
LMMS_EXPORT std::optional<Action> actionFromName(const QString& name);

//! Human-readable summary of a command, e.g. "Add ReverbSC to Vocals".
LMMS_EXPORT QString describe(const Command& command);

//! Map a spoken effect name ("reverb", "echo", "eq") to an LMMS effect plugin key.
//! Returns an empty string when there is no alias; callers then try the plugin list itself.
LMMS_EXPORT QString effectPluginFor(const QString& spoken);

//! Effect settings implied by the spoken name, as (saved attribute, value) pairs.
//! E.g. "limiter" turns on the Compressor's limiter mode, "high pass" sets the Dual Filter to high-pass.
LMMS_EXPORT QList<QPair<QString, QString>> effectSettingsFor(const QString& spoken);

//! Map a spoken instrument name ("303", "kick", "synth") to an LMMS instrument plugin key.
LMMS_EXPORT QString instrumentPluginFor(const QString& spoken);

//! Lower-case, trim, and drop articles and words like "track" so names can be compared.
LMMS_EXPORT QString normalizeName(const QString& name);

//! Score how well a spoken name matches a real track or channel name: 0 = no match, higher is better.
LMMS_EXPORT int matchScore(const QString& spoken, const QString& actual);

} // namespace lmms::assistant

#endif // LMMS_ASSISTANT_COMMAND_H
