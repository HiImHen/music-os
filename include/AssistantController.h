/*
 * AssistantController.h - turns plain-language requests into LMMS actions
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

#ifndef LMMS_GUI_ASSISTANT_CONTROLLER_H
#define LMMS_GUI_ASSISTANT_CONTROLLER_H

#include <optional>
#include <vector>

#include <QObject>
#include <QPointer>
#include <QString>

#include "AssistantCommand.h"

class QNetworkAccessManager;

namespace lmms
{

class EffectChain;
class FloatModel;
class IntModel;
class Track;

namespace gui
{

/**
 * Runs assistant requests. The built-in rules handle common phrasings instantly and
 * offline. Anything they don't understand goes to a local language model through
 * Ollama (if enabled), which answers with the same command list. Every command is
 * applied through LMMS's own models, so it shows up in the UI and can be undone.
 */
class AssistantController : public QObject
{
	Q_OBJECT
public:
	enum class Role
	{
		User,      //!< what the user typed
		Done,      //!< a step that was carried out
		Problem,   //!< a step that could not be carried out
		Info       //!< anything else the assistant says
	};

	explicit AssistantController(QObject* parent = nullptr);

	void submit(const QString& text);
	bool isBusy() const { return m_busy; }

	bool aiEnabled() const;
	void setAiEnabled(bool enabled);
	QString ollamaModel() const;
	void setOllamaModel(const QString& model);
	QString ollamaUrl() const;

	//! Whether this build can talk to a local AI at all (needs Qt Network).
	static bool aiSupported();

signals:
	void entry(lmms::gui::AssistantController::Role role, const QString& text);
	void busyChanged(bool busy);

private:
	struct Target
	{
		Track* track = nullptr;
		int channel = -1;   //!< mixer channel when the target is a channel rather than a track
		QString label;
	};

	void run(const std::vector<assistant::Command>& commands);
	bool runOne(const assistant::Command& command, QString& outcome);
	void askLanguageModel(const QString& text, const assistant::ParseResult& fallback);
	void setBusy(bool busy);
	QString projectSummary() const;
	QString helpText() const;

	std::optional<Target> resolveTarget(const QString& spoken, QString& error);
	EffectChain* effectChainFor(const Target& target, bool createChannel, QString& label, QString& error);
	QString effectKeyFor(const QString& spoken, QString* displayName) const;
	QString instrumentKeyFor(const QString& spoken) const;
	static IntModel* mixerChannelModelOf(Track* track);
	static FloatModel* volumeModelOf(Track* track);
	static FloatModel* panningModelOf(Track* track);

	QPointer<Track> m_lastTrack;
	bool m_busy = false;
	QNetworkAccessManager* m_network = nullptr;
};

} // namespace gui
} // namespace lmms

#endif // LMMS_GUI_ASSISTANT_CONTROLLER_H
