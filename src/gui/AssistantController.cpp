/*
 * AssistantController.cpp - turns plain-language requests into LMMS actions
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

#include "AssistantController.h"

#include "lmmsconfig.h"

#include <algorithm>
#include <cmath>

#include <QDomDocument>
#include <QDomElement>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QScopeGuard>

#ifdef LMMS_HAVE_QT_NETWORK
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#endif

#include "ConfigManager.h"
#include "Effect.h"
#include "EffectControls.h"
#include "EffectChain.h"
#include "Engine.h"
#include "GuiApplication.h"
#include "Instrument.h"
#include "InstrumentTrack.h"
#include "Mixer.h"
#include "MixerView.h"
#include "PatternStore.h"
#include "PluginFactory.h"
#include "ProjectJournal.h"
#include "SampleTrack.h"
#include "Song.h"

namespace lmms::gui
{

using assistant::Action;
using assistant::Command;

namespace
{

const QString ConfigSection = QStringLiteral("assistant");
const QString DefaultModel = QStringLiteral("qwen3:4b");
const QString DefaultUrl = QStringLiteral("http://localhost:11434");
const QString LastTrack = QStringLiteral("@last");
constexpr int RequestTimeoutMs = 90000;

QString trackKindName(const Track* track)
{
	switch (track->type())
	{
	case Track::Type::Instrument: return QStringLiteral("instrument");
	case Track::Type::Sample: return QStringLiteral("sample");
	case Track::Type::Pattern: return QStringLiteral("pattern");
	case Track::Type::Automation: return QStringLiteral("automation");
	default: return QStringLiteral("other");
	}
}

std::vector<Track*> allTracks()
{
	std::vector<Track*> tracks;
	for (auto* track : Engine::getSong()->tracks()) { tracks.push_back(track); }
	for (auto* track : Engine::patternStore()->tracks()) { tracks.push_back(track); }
	return tracks;
}

double clampToModel(const FloatModel* model, double value)
{
	return std::clamp(value, static_cast<double>(model->minValue()), static_cast<double>(model->maxValue()));
}

} // namespace


AssistantController::AssistantController(QObject* parent) :
	QObject(parent)
{
#ifdef LMMS_HAVE_QT_NETWORK
	m_network = new QNetworkAccessManager(this);
#endif
}


bool AssistantController::aiSupported()
{
#ifdef LMMS_HAVE_QT_NETWORK
	return true;
#else
	return false;
#endif
}


bool AssistantController::aiEnabled() const
{
	return aiSupported() && ConfigManager::inst()->value(ConfigSection, "ai", "1").toInt() != 0;
}

void AssistantController::setAiEnabled(bool enabled)
{
	ConfigManager::inst()->setValue(ConfigSection, "ai", enabled ? "1" : "0");
}

QString AssistantController::ollamaModel() const
{
	const QString model = ConfigManager::inst()->value(ConfigSection, "model").trimmed();
	return model.isEmpty() ? DefaultModel : model;
}

void AssistantController::setOllamaModel(const QString& model)
{
	ConfigManager::inst()->setValue(ConfigSection, "model", model.trimmed());
}

QString AssistantController::ollamaUrl() const
{
	QString url = ConfigManager::inst()->value(ConfigSection, "url").trimmed();
	if (url.isEmpty()) { url = DefaultUrl; }
	while (url.endsWith('/')) { url.chop(1); }
	return url;
}


void AssistantController::setBusy(bool busy)
{
	if (m_busy == busy) { return; }
	m_busy = busy;
	emit busyChanged(busy);
}


void AssistantController::submit(const QString& text)
{
	const QString request = text.trimmed();
	if (request.isEmpty() || m_busy) { return; }
	emit entry(Role::User, request);

	const auto parsed = assistant::parseText(request);
	if (parsed.fullyUnderstood())
	{
		run(parsed.commands);
		return;
	}

	if (aiEnabled())
	{
		askLanguageModel(request, parsed);
		return;
	}

	// No AI: do what the rules understood and say what was skipped.
	if (!parsed.commands.empty()) { run(parsed.commands); }
	for (const auto& part : parsed.unparsed)
	{
		emit entry(Role::Problem, tr("I didn't understand \"%1\". Type \"help\" to see what I can do, "
			"or turn on Local AI for free-form requests.").arg(part));
	}
}


void AssistantController::run(const std::vector<Command>& commands)
{
	bool changed = false;
	for (const auto& command : commands)
	{
		QString outcome;
		const bool ok = runOne(command, outcome);
		if (!outcome.isEmpty()) { emit entry(ok ? Role::Done : Role::Problem, outcome); }
		if (!ok) { break; } // later steps usually depend on earlier ones
		changed = changed || (command.action != Action::ListTracks && command.action != Action::Help
			&& command.action != Action::Play && command.action != Action::Stop);
	}
	if (changed) { Engine::getSong()->setModified(); }
}


bool AssistantController::runOne(const Command& c, QString& outcome)
{
	Song* song = Engine::getSong();

	switch (c.action)
	{
	case Action::Help:
		outcome = helpText();
		return true;

	case Action::ListTracks:
		outcome = projectSummary();
		return true;

	case Action::Play:
		if (!song->isPlaying()) { song->playSong(); }
		outcome = tr("Playing.");
		return true;

	case Action::Stop:
		song->stop();
		outcome = tr("Stopped.");
		return true;

	case Action::Undo:
		Engine::projectJournal()->undo();
		outcome = tr("Undid the last change.");
		return true;

	case Action::SetTempo:
	{
		if (!c.value) { outcome = tr("What tempo? For example: \"set tempo to 120\"."); return false; }
		song->tempoModel().setValue(static_cast<int>(std::lround(*c.value)));
		outcome = tr("Tempo set to %1 BPM.").arg(song->tempoModel().value());
		return true;
	}

	case Action::AddTrack:
	{
		const bool sample = c.trackKind == assistant::TrackKind::Sample;
		Track* track = Track::create(sample ? Track::Type::Sample : Track::Type::Instrument, song);
		if (!track) { outcome = tr("Couldn't create the track."); return false; }

		QString instrumentNote;
		if (auto* it = dynamic_cast<InstrumentTrack*>(track))
		{
			QString key = instrumentKeyFor(c.plugin);
			if (key.isEmpty())
			{
				if (!c.plugin.isEmpty()) { instrumentNote = tr(" (I don't know the instrument \"%1\", so I used TripleOscillator)").arg(c.plugin); }
				key = QStringLiteral("tripleoscillator");
			}
			it->loadInstrument(key);
		}
		if (!c.name.isEmpty()) { track->setName(c.name); }
		m_lastTrack = track;
		outcome = tr("Added %1 track \"%2\"%3.").arg(trackKindName(track), track->name(), instrumentNote);
		return true;
	}

	case Action::AddEffect:
	case Action::RemoveEffect:
	{
		QString error;
		const auto target = resolveTarget(c.target, error);
		if (!target) { outcome = error; return false; }

		// Check the effect exists before touching the track's routing
		QString displayName;
		const QString addKey = c.action == Action::AddEffect ? effectKeyFor(c.plugin, &displayName) : QString();
		if (c.action == Action::AddEffect && addKey.isEmpty())
		{
			outcome = tr("I couldn't find an effect called \"%1\".").arg(c.plugin);
			return false;
		}

		QString channelLabel;
		EffectChain* chain = effectChainFor(*target, c.action == Action::AddEffect, channelLabel, error);
		if (!chain) { outcome = error; return false; }

		if (c.action == Action::AddEffect)
		{
			Effect* effect = Effect::instantiate(addKey, chain, nullptr);
			if (!effect)
			{
				outcome = tr("The %1 effect isn't available in this build.").arg(displayName);
				return false;
			}
			// Apply what the name implies (limiter mode, high-pass, ...) through the plugin's own saved settings
			if (const auto settings = assistant::effectSettingsFor(c.plugin); !settings.isEmpty() && effect->controls())
			{
				QDomDocument doc;
				QDomElement root = doc.createElement("assistant");
				QDomElement element = effect->controls()->saveState(doc, root);
				for (const auto& [attribute, value] : settings) { element.setAttribute(attribute, value); }
				effect->controls()->restoreState(element);
			}
			chain->appendEffect(effect);
			outcome = tr("Added %1 to %2.").arg(displayName, channelLabel);
			return true;
		}

		// Remove: either every effect, or the ones that match the name
		const QString key = c.plugin.isEmpty() ? QString() : effectKeyFor(c.plugin, nullptr);
		std::vector<Effect*> doomed;
		for (auto* effect : chain->effects())
		{
			const auto* desc = effect->descriptor();
			if (c.plugin.isEmpty() || (desc && QString::fromUtf8(desc->name) == key)) { doomed.push_back(effect); }
		}
		if (doomed.empty())
		{
			outcome = c.plugin.isEmpty() ? tr("%1 has no effects.").arg(channelLabel)
				: tr("%1 has no %2 on it.").arg(channelLabel, c.plugin);
			return true;
		}
		for (auto* effect : doomed)
		{
			chain->removeEffect(effect);
			effect->deleteLater();
		}
		outcome = tr("Removed %n effect(s) from %1.", "", static_cast<int>(doomed.size())).arg(channelLabel);
		return true;
	}

	case Action::SetVolume:
	case Action::SetPan:
	{
		QString error;
		const auto target = resolveTarget(c.target, error);
		if (!target) { outcome = error; return false; }
		if (!c.value) { outcome = tr("What value? For example: \"set the drums volume to 80%\"."); return false; }

		// Track models use percent (100 = unity). Mixer channel faders use 0..2 (1 = unity).
		FloatModel* model = nullptr;
		double scale = 1.0;
		if (target->track)
		{
			model = c.action == Action::SetVolume ? volumeModelOf(target->track) : panningModelOf(target->track);
		}
		else if (c.action == Action::SetVolume)
		{
			model = &Engine::mixer()->mixerChannel(target->channel)->m_volumeModel;
			scale = 0.01;
		}
		if (!model)
		{
			outcome = c.action == Action::SetPan ? tr("%1 can't be panned here; pan the tracks that feed it.").arg(target->label)
				: tr("%1 has no volume control.").arg(target->label);
			return false;
		}

		if (c.action == Action::SetPan)
		{
			model->setValue(static_cast<float>(clampToModel(model, *c.value)));
			const double v = model->value();
			outcome = v == 0 ? tr("Panned %1 to center.").arg(target->label)
				: tr("Panned %1 %2% %3.").arg(target->label).arg(std::abs(v), 0, 'f', 0).arg(v < 0 ? tr("left") : tr("right"));
			return true;
		}

		const double current = model->value() / scale; // in percent
		double percent = current;
		if (c.unit == assistant::VolumeUnit::Decibel)
		{
			const double factor = std::pow(10.0, *c.value / 20.0);
			percent = c.relative ? current * factor : 100.0 * factor;
		}
		else
		{
			percent = c.relative ? current + *c.value : *c.value;
		}
		model->setValue(static_cast<float>(clampToModel(model, percent * scale)));
		const double now = model->value() / scale;
		const double db = now > 0 ? 20.0 * std::log10(now / 100.0) : -INFINITY;
		outcome = tr("%1 volume is now %2% (%3 dB).").arg(target->label).arg(now, 0, 'f', 0)
			.arg(std::isfinite(db) ? QString::number(db, 'f', 1) : QStringLiteral("-inf"));
		return true;
	}

	case Action::Mute:
	case Action::Unmute:
	case Action::Solo:
	case Action::Unsolo:
	{
		QString error;
		const auto target = resolveTarget(c.target, error);
		if (!target) { outcome = error; return false; }
		const bool on = c.action == Action::Mute || c.action == Action::Solo;
		const bool isSolo = c.action == Action::Solo || c.action == Action::Unsolo;
		if (target->track)
		{
			if (isSolo) { target->track->setSolo(on); } else { target->track->setMuted(on); }
		}
		else
		{
			auto* channel = Engine::mixer()->mixerChannel(target->channel);
			(isSolo ? channel->m_soloModel : channel->m_muteModel).setValue(on);
		}
		outcome = (isSolo ? (on ? tr("Soloed %1.") : tr("Unsoloed %1.")) : (on ? tr("Muted %1.") : tr("Unmuted %1.")))
			.arg(target->label);
		return true;
	}

	case Action::RenameTrack:
	{
		QString error;
		const auto target = resolveTarget(c.target, error);
		if (!target) { outcome = error; return false; }
		if (c.name.isEmpty()) { outcome = tr("What should the new name be?"); return false; }
		if (target->track)
		{
			target->track->setName(c.name);
		}
		else
		{
			Engine::mixer()->mixerChannel(target->channel)->m_name = c.name;
			if (auto* mv = getGUI()->mixerView()) { mv->updateMixerChannel(target->channel); }
		}
		outcome = tr("Renamed %1 to \"%2\".").arg(target->label, c.name);
		return true;
	}
	}
	return false;
}


std::optional<AssistantController::Target> AssistantController::resolveTarget(const QString& spoken, QString& error)
{
	if (spoken == LastTrack)
	{
		if (m_lastTrack) { return Target{m_lastTrack.data(), -1, QStringLiteral("\"%1\"").arg(m_lastTrack->name())}; }
		error = tr("Which track do you mean? Say its name, e.g. \"put reverb on the vocals\".");
		return std::nullopt;
	}
	if (spoken.isEmpty())
	{
		error = tr("Which track do you mean? Say its name, e.g. \"put reverb on the vocals\".");
		return std::nullopt;
	}
	if (spoken.compare("master", Qt::CaseInsensitive) == 0)
	{
		return Target{nullptr, 0, tr("the master channel")};
	}

	const auto tracks = allTracks();
	const auto number = QRegularExpression(R"(^(?:track\s*|#)?(\d+)$)", QRegularExpression::CaseInsensitiveOption).match(spoken.trimmed());
	if (number.hasMatch())
	{
		const auto& songTracks = Engine::getSong()->tracks();
		const auto index = number.captured(1).toULongLong();
		if (index >= 1 && index <= songTracks.size())
		{
			Track* track = songTracks[index - 1];
			m_lastTrack = track;
			return Target{track, -1, QStringLiteral("\"%1\"").arg(track->name())};
		}
	}

	Track* bestTrack = nullptr;
	int bestTrackScore = 0;
	for (auto* track : tracks)
	{
		const int score = assistant::matchScore(spoken, track->name());
		if (score > bestTrackScore) { bestTrack = track; bestTrackScore = score; }
	}

	int bestChannel = -1;
	int bestChannelScore = 0;
	for (int i = 1; i < Engine::mixer()->numChannels(); ++i)
	{
		const int score = assistant::matchScore(spoken, Engine::mixer()->mixerChannel(i)->m_name);
		if (score > bestChannelScore) { bestChannel = i; bestChannelScore = score; }
	}

	if (bestTrack && bestTrackScore >= bestChannelScore)
	{
		m_lastTrack = bestTrack;
		return Target{bestTrack, -1, QStringLiteral("\"%1\"").arg(bestTrack->name())};
	}
	if (bestChannel > 0)
	{
		return Target{nullptr, bestChannel, tr("mixer channel \"%1\"").arg(Engine::mixer()->mixerChannel(bestChannel)->m_name)};
	}

	QStringList names;
	for (auto* track : tracks)
	{
		if (track->type() == Track::Type::Instrument || track->type() == Track::Type::Sample) { names << track->name(); }
	}
	error = names.isEmpty() ? tr("I couldn't find \"%1\": the project has no tracks yet.").arg(spoken)
		: tr("I couldn't find a track called \"%1\". Tracks: %2.").arg(spoken, names.join(", "));
	return std::nullopt;
}


EffectChain* AssistantController::effectChainFor(const Target& target, bool createChannel, QString& label, QString& error)
{
	Mixer* mixer = Engine::mixer();
	if (!target.track)
	{
		label = target.label;
		return &mixer->mixerChannel(target.channel)->m_fxChain;
	}

	IntModel* channelModel = mixerChannelModelOf(target.track);
	if (!channelModel)
	{
		error = tr("%1 is a %2 track and has no mixer channel.").arg(target.label, trackKindName(target.track));
		return nullptr;
	}

	int index = channelModel->value();
	if (index <= 0 || index >= mixer->numChannels())
	{
		if (!createChannel)
		{
			error = tr("%1 goes straight to the master and has no effects of its own.").arg(target.label);
			return nullptr;
		}
		// Give the track its own mixer channel, the same way "Assign to new mixer channel" does.
		auto* mixerView = getGUI()->mixerView();
		index = mixerView ? mixerView->addNewChannel() : mixer->createChannel();
		auto* channel = mixer->mixerChannel(index);
		channel->m_name = target.track->name();
		channel->setColor(target.track->color());
		channelModel->setValue(index);
		if (mixerView) { mixerView->updateMixerChannel(index); }
		emit entry(Role::Info, tr("Gave %1 its own mixer channel (%2).").arg(target.label).arg(index));
	}
	label = target.label;
	return &mixer->mixerChannel(index)->m_fxChain;
}


QString AssistantController::effectKeyFor(const QString& spoken, QString* displayName) const
{
	const auto effects = getPluginFactory()->descriptors(Plugin::Type::Effect);
	auto finish = [&](const Plugin::Descriptor* desc) {
		if (displayName) { *displayName = QString::fromUtf8(desc->displayName); }
		return QString::fromUtf8(desc->name);
	};

	const QString alias = assistant::effectPluginFor(spoken);
	for (const auto* desc : effects)
	{
		if (!alias.isEmpty() && alias == QLatin1String(desc->name)) { return finish(desc); }
	}

	// Not an alias: match against the installed effect names directly
	const Plugin::Descriptor* best = nullptr;
	int bestScore = 0;
	for (const auto* desc : effects)
	{
		if (desc->subPluginFeatures) { continue; } // LADSPA/LV2/VST hosts need a specific sub-plugin
		const int score = std::max(assistant::matchScore(spoken, desc->name), assistant::matchScore(spoken, desc->displayName));
		if (score > bestScore) { best = desc; bestScore = score; }
	}
	if (best && bestScore >= 70) { return finish(best); }
	if (displayName) { *displayName = spoken; }
	return {};
}


QString AssistantController::instrumentKeyFor(const QString& spoken) const
{
	if (spoken.trimmed().isEmpty()) { return {}; }
	const auto instruments = getPluginFactory()->descriptors(Plugin::Type::Instrument);
	const QString alias = assistant::instrumentPluginFor(spoken);
	for (const auto* desc : instruments)
	{
		if (!alias.isEmpty() && alias == QLatin1String(desc->name)) { return QString::fromUtf8(desc->name); }
	}
	for (const auto* desc : instruments)
	{
		if (desc->subPluginFeatures) { continue; }
		if (assistant::matchScore(spoken, desc->name) >= 90 || assistant::matchScore(spoken, desc->displayName) >= 90)
		{
			return QString::fromUtf8(desc->name);
		}
	}
	return {};
}


IntModel* AssistantController::mixerChannelModelOf(Track* track)
{
	if (auto* it = dynamic_cast<InstrumentTrack*>(track)) { return it->mixerChannelModel(); }
	if (auto* st = dynamic_cast<SampleTrack*>(track)) { return st->mixerChannelModel(); }
	return nullptr;
}

FloatModel* AssistantController::volumeModelOf(Track* track)
{
	if (auto* it = dynamic_cast<InstrumentTrack*>(track)) { return it->volumeModel(); }
	if (auto* st = dynamic_cast<SampleTrack*>(track)) { return st->volumeModel(); }
	return nullptr;
}

FloatModel* AssistantController::panningModelOf(Track* track)
{
	if (auto* it = dynamic_cast<InstrumentTrack*>(track)) { return it->panningModel(); }
	if (auto* st = dynamic_cast<SampleTrack*>(track)) { return st->panningModel(); }
	return nullptr;
}


QString AssistantController::projectSummary() const
{
	QStringList lines;
	Mixer* mixer = Engine::mixer();
	auto effectsOn = [mixer](int index) {
		QStringList names;
		if (index < 0 || index >= mixer->numChannels()) { return names; }
		for (auto* effect : mixer->mixerChannel(index)->m_fxChain.effects())
		{
			if (effect->descriptor()) { names << QString::fromUtf8(effect->descriptor()->displayName); }
		}
		return names;
	};

	int n = 0;
	for (auto* track : Engine::getSong()->tracks())
	{
		++n;
		QString line = QStringLiteral("%1. %2 (%3)").arg(n).arg(track->name(), trackKindName(track));
		if (auto* it = dynamic_cast<InstrumentTrack*>(track); it && it->instrument())
		{
			line += QStringLiteral(", instrument %1").arg(it->instrument()->displayName());
		}
		if (auto* vol = volumeModelOf(track)) { line += QStringLiteral(", volume %1%").arg(vol->value(), 0, 'f', 0); }
		if (auto* pan = panningModelOf(track)) { line += QStringLiteral(", pan %1").arg(pan->value(), 0, 'f', 0); }
		if (track->isMuted()) { line += QStringLiteral(", muted"); }
		if (track->isSolo()) { line += QStringLiteral(", soloed"); }
		if (auto* ch = mixerChannelModelOf(track))
		{
			const int index = ch->value();
			line += index > 0 ? QStringLiteral(", mixer channel %1").arg(index) : QStringLiteral(", goes to master");
			const auto fx = effectsOn(index > 0 ? index : -1);
			if (!fx.isEmpty()) { line += QStringLiteral(", effects: %1").arg(fx.join(", ")); }
		}
		lines << line;
	}
	if (lines.isEmpty()) { lines << tr("No tracks yet."); }

	const auto masterFx = effectsOn(0);
	lines << QStringLiteral("Master: %1").arg(masterFx.isEmpty() ? QStringLiteral("no effects") : QStringLiteral("effects: ") + masterFx.join(", "));
	lines << QStringLiteral("Tempo: %1 BPM").arg(Engine::getSong()->getTempo());
	return lines.join('\n');
}


QString AssistantController::helpText() const
{
	return tr("Things you can say:\n"
		"- add a track called Keys / add a bass track with lb302 / add a vocal track\n"
		"- put reverb on the vocals / add a compressor to the drums / add a limiter to the master\n"
		"- remove the reverb from vocals / remove all effects from the snare\n"
		"- set the vocals volume to 80% / set volume of drums to -6 dB / turn the bass down by 2 dB\n"
		"- pan the guitar 30% right / pan hats hard left / center the bass\n"
		"- mute the drums / solo bass / rename track 2 to Pads\n"
		"- set the tempo to 140 / play / stop / undo / what are my tracks\n"
		"Chain steps with \"and\" or \"then\": add a track called Pad and put reverb on it.\n"
		"Effects I know by name: reverb, delay, echo, compressor, limiter, eq, filter, distortion, "
		"bitcrush, flanger, stereo widener, bass boost, ott, gate, amp.");
}


void AssistantController::askLanguageModel(const QString& text, const assistant::ParseResult& fallback)
{
#ifdef LMMS_HAVE_QT_NETWORK
	QStringList effectNames;
	for (const auto* desc : getPluginFactory()->descriptors(Plugin::Type::Effect))
	{
		if (!desc->subPluginFeatures) { effectNames << QString::fromUtf8(desc->displayName); }
	}
	QStringList instrumentNames;
	for (const auto* desc : getPluginFactory()->descriptors(Plugin::Type::Instrument))
	{
		if (!desc->subPluginFeatures) { instrumentNames << QStringLiteral("%1 (%2)").arg(desc->name, desc->displayName); }
	}

	const QString system = QStringLiteral(
		"You are the assistant inside Music OS, a music production app (DAW) based on LMMS. "
		"Turn the user's request into a list of actions the app can run. Only use the actions below. "
		"Use real track names from the project, or tracks you create earlier in the same list. "
		"For mixing advice (e.g. 'make the vocals sit better'), choose sensible concrete actions. "
		"If the request can't be done with these actions, return an empty actions list and say so briefly in reply. "
		"Keep reply to one short sentence.\n\n%1\n\nEffects available: %2\nInstruments available: %3\n\nCurrent project:\n%4")
		.arg(assistant::actionReference(), effectNames.join(", "), instrumentNames.join(", "), projectSummary());

	const QJsonObject body{
		{"model", ollamaModel()},
		{"stream", false},
		{"format", assistant::responseSchema()},
		{"options", QJsonObject{{"temperature", 0}}},
		{"messages", QJsonArray{
			QJsonObject{{"role", "system"}, {"content", system}},
			QJsonObject{{"role", "user"}, {"content", text}},
		}},
	};

	QNetworkRequest request(QUrl(ollamaUrl() + "/api/chat"));
	request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
	request.setTransferTimeout(RequestTimeoutMs);

	setBusy(true);
	emit entry(Role::Info, tr("Thinking with %1...").arg(ollamaModel()));
	QNetworkReply* reply = m_network->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
	connect(reply, &QNetworkReply::finished, this, [this, reply, fallback] {
		reply->deleteLater();
		setBusy(false);

		// If the AI can't help, still do the parts the built-in rules understood
		auto runFallback = [this, &fallback] {
			if (fallback.commands.empty()) { return; }
			emit entry(Role::Info, tr("Doing the parts I understood without the AI:"));
			run(fallback.commands);
			for (const auto& part : fallback.unparsed) { emit entry(Role::Problem, tr("Skipped \"%1\".").arg(part)); }
		};

		const QByteArray data = reply->readAll();
		if (reply->error() != QNetworkReply::NoError)
		{
			const auto runFallbackLater = qScopeGuard(runFallback);
			if (reply->error() == QNetworkReply::ConnectionRefusedError || reply->error() == QNetworkReply::HostNotFoundError)
			{
				emit entry(Role::Problem, tr("I couldn't reach the local AI at %1. Install Ollama from ollama.com, run "
					"\"ollama pull %2\" once, and try again. Simple commands still work without it.")
					.arg(ollamaUrl(), ollamaModel()));
				return;
			}
			const QString detail = QJsonDocument::fromJson(data).object().value("error").toString();
			if (detail.contains("not found", Qt::CaseInsensitive))
			{
				emit entry(Role::Problem, tr("The model \"%1\" isn't downloaded yet. Run \"ollama pull %1\" in a terminal, then try again.")
					.arg(ollamaModel()));
				return;
			}
			emit entry(Role::Problem, tr("The local AI returned an error: %1").arg(detail.isEmpty() ? reply->errorString() : detail));
			return;
		}

		const QString content = QJsonDocument::fromJson(data).object().value("message").toObject().value("content").toString();
		QString error;
		const auto parsed = assistant::parseJson(content.toUtf8(), &error);
		if (!error.isEmpty())
		{
			emit entry(Role::Problem, tr("The local AI gave an answer I couldn't read. Try rephrasing."));
			runFallback();
			return;
		}
		if (!parsed.reply.isEmpty()) { emit entry(Role::Info, parsed.reply); }
		run(parsed.commands);
		for (const auto& unknown : parsed.unparsed)
		{
			emit entry(Role::Problem, tr("Skipped an action I don't support: %1").arg(unknown));
		}
	});
#else
	Q_UNUSED(text)
	Q_UNUSED(fallback)
	emit entry(Role::Problem, tr("This build has no local AI support. Simple commands still work; type \"help\"."));
#endif
}

} // namespace lmms::gui
