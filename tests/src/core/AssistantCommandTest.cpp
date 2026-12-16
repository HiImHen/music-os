/*
 * AssistantCommandTest.cpp - tests for the assistant's plain-language command parser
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

#include <QObject>
#include <QtTest>

#include "AssistantCommand.h"

using namespace lmms::assistant;

class AssistantCommandTest : public QObject
{
	Q_OBJECT

	static Command single(const QString& text)
	{
		const auto result = parseText(text);
		if (!result.fullyUnderstood() || result.commands.size() != 1)
		{
			qWarning() << "Not parsed as one command:" << text << "unparsed:" << result.unparsed
				<< "count:" << result.commands.size();
			return Command{};
		}
		return result.commands.front();
	}

private slots:
	void addTrack()
	{
		auto c = single("add a track");
		QCOMPARE(c.action, Action::AddTrack);
		QCOMPARE(c.trackKind, TrackKind::Instrument);
		QVERIFY(c.name.isEmpty());

		c = single("Add a bass track called Sub with lb302");
		QCOMPARE(c.action, Action::AddTrack);
		QCOMPARE(c.name, QString("Sub"));
		QCOMPARE(c.plugin, QString("lb302"));

		c = single("create a new kick track");
		QCOMPARE(c.action, Action::AddTrack);
		QCOMPARE(c.name, QString("Kick"));
		QCOMPARE(instrumentPluginFor(c.plugin), QString("kicker"));

		c = single("please add a vocal track");
		QCOMPARE(c.action, Action::AddTrack);
		QCOMPARE(c.trackKind, TrackKind::Sample);
		QCOMPARE(c.name, QString("Vocal"));
	}

	void addEffect()
	{
		auto c = single("put reverb on the vocals");
		QCOMPARE(c.action, Action::AddEffect);
		QCOMPARE(c.plugin, QString("reverb"));
		QCOMPARE(c.target, QString("vocals"));
		QCOMPARE(effectPluginFor(c.plugin), QString("reverbsc"));

		c = single("Add a compressor to the drums track");
		QCOMPARE(c.action, Action::AddEffect);
		QCOMPARE(c.target, QString("drums"));
		QCOMPARE(effectPluginFor(c.plugin), QString("compressor"));

		c = single("add a limiter to the master");
		QCOMPARE(c.target, QString("master"));
		QCOMPARE(effectPluginFor(c.plugin), QString("compressor"));

		QCOMPARE(effectSettingsFor(c.plugin).size(), 1);
		QCOMPARE(effectSettingsFor(c.plugin).front().first, QString("limiter"));

		c = single("add a high pass filter to the bass");
		QCOMPARE(effectPluginFor(c.plugin), QString("dualfilter"));
		QVERIFY(effectSettingsFor(c.plugin).contains(qMakePair(QString("filter1"), QString("1"))));
		QVERIFY(effectSettingsFor("reverb").isEmpty());

		c = single("slap some delay on lead");
		QCOMPARE(effectPluginFor(c.plugin), QString("delay"));
		QCOMPARE(c.target, QString("lead"));
	}

	void chainedRequest()
	{
		const auto r = parseText("add a track called Keys and put reverb on it, then pan it left");
		QVERIFY(r.fullyUnderstood());
		QCOMPARE(r.commands.size(), std::size_t{3});
		QCOMPARE(r.commands[0].action, Action::AddTrack);
		QCOMPARE(r.commands[0].name, QString("Keys"));
		QCOMPARE(r.commands[1].action, Action::AddEffect);
		QCOMPARE(r.commands[1].target, QString("@last"));
		QCOMPARE(r.commands[2].action, Action::SetPan);
		QCOMPARE(r.commands[2].target, QString("@last"));
		QCOMPARE(*r.commands[2].value, -50.0);

		const auto r3 = parseText("put reverb on the vocals and turn them down 3 db");
		QVERIFY(r3.fullyUnderstood());
		QCOMPARE(r3.commands.size(), std::size_t{2});
		QCOMPARE(r3.commands[1].action, Action::SetVolume);
		QCOMPARE(r3.commands[1].target, QString("vocals"));
		QCOMPARE(*r3.commands[1].value, -3.0);

		const auto r2 = parseText("mute the drums and solo bass");
		QVERIFY(r2.fullyUnderstood());
		QCOMPARE(r2.commands[0].action, Action::Mute);
		QCOMPARE(r2.commands[1].action, Action::Solo);
		QCOMPARE(r2.commands[1].target, QString("bass"));
	}

	void volume()
	{
		auto c = single("set the vocals volume to 80%");
		QCOMPARE(c.action, Action::SetVolume);
		QCOMPARE(c.target, QString("vocals"));
		QCOMPARE(*c.value, 80.0);
		QCOMPARE(c.unit, VolumeUnit::Percent);
		QVERIFY(!c.relative);

		c = single("set volume of the drums to -6 dB");
		QCOMPARE(c.target, QString("drums"));
		QCOMPARE(*c.value, -6.0);
		QCOMPARE(c.unit, VolumeUnit::Decibel);

		c = single("turn the bass down by 2 db");
		QCOMPARE(c.action, Action::SetVolume);
		QCOMPARE(c.target, QString("bass"));
		QVERIFY(c.relative);
		QCOMPARE(*c.value, -2.0);

		c = single("turn up the vocals");
		QVERIFY(c.relative);
		QCOMPARE(c.target, QString("vocals"));
		QCOMPARE(*c.value, 3.0);

		c = single("make the hats quieter");
		QVERIFY(c.relative);
		QCOMPARE(*c.value, -3.0);
	}

	void pan()
	{
		auto c = single("pan the guitar 30% right");
		QCOMPARE(c.action, Action::SetPan);
		QCOMPARE(c.target, QString("guitar"));
		QCOMPARE(*c.value, 30.0);

		c = single("pan hats hard left");
		QCOMPARE(*c.value, -100.0);

		c = single("center the bass");
		QCOMPARE(*c.value, 0.0);
	}

	void misc()
	{
		QCOMPARE(single("set the tempo to 140").action, Action::SetTempo);
		QCOMPARE(*single("make it 92 bpm").value, 92.0);
		QCOMPARE(single("play").action, Action::Play);
		QCOMPARE(single("stop").action, Action::Stop);
		QCOMPARE(single("undo that").action, Action::Undo);
		QCOMPARE(single("what are my tracks").action, Action::ListTracks);

		auto c = single("rename track 2 to Pads");
		QCOMPARE(c.action, Action::RenameTrack);
		QCOMPARE(c.target, QString("track 2"));
		QCOMPARE(c.name, QString("Pads"));

		c = single("remove all effects from the snare");
		QCOMPARE(c.action, Action::RemoveEffect);
		QVERIFY(c.plugin.isEmpty());
		QCOMPARE(c.target, QString("snare"));

		c = single("remove the reverb from vocals");
		QCOMPARE(c.action, Action::RemoveEffect);
		QCOMPARE(c.plugin, QString("reverb"));
	}

	void notUnderstood()
	{
		const auto r = parseText("make it sound like a 70s funk record");
		QVERIFY(!r.fullyUnderstood());
		QCOMPARE(r.unparsed.size(), 1);
	}

	void json()
	{
		const QByteArray body = R"(```json
{"reply": "Done.", "actions": [
 {"action": "add_track", "type": "sample", "name": "Vox"},
 {"action": "add_effect", "target": "last", "plugin": "reverb"},
 {"action": "set_volume", "target": "Vox", "value": -3, "unit": "db", "relative": true},
 {"action": "explode"}
]}
```)";
		QString error;
		const auto r = parseJson(body, &error);
		QVERIFY(error.isEmpty());
		QCOMPARE(r.reply, QString("Done."));
		QCOMPARE(r.commands.size(), std::size_t{3});
		QCOMPARE(r.commands[0].trackKind, TrackKind::Sample);
		QCOMPARE(r.commands[1].target, QString("@last"));
		QCOMPARE(r.commands[2].unit, VolumeUnit::Decibel);
		QVERIFY(r.commands[2].relative);
		QCOMPARE(r.unparsed, QStringList{"explode"});

		parseJson("not json", &error);
		QVERIFY(!error.isEmpty());
	}

	void matching()
	{
		QCOMPARE(matchScore("vocals", "Vocals"), 100);
		QCOMPARE(matchScore("vocal", "Vocals"), 90);
		QVERIFY(matchScore("vox", "Lead Vox") > 0);
		QVERIFY(matchScore("drums", "Drum Bus") > 0);
		QCOMPARE(matchScore("bass", "Lead"), 0);
		QVERIFY(matchScore("bass", "Bass") > matchScore("bass", "Bass 2"));
	}
};

QTEST_GUILESS_MAIN(AssistantCommandTest)
#include "AssistantCommandTest.moc"
