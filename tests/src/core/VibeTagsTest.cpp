/*
 * VibeTagsTest.cpp - tests for the vibe tag lookup
 *
 * This file is part of Music OS, a fork of LMMS - https://lmms.io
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

#include "VibeTags.h"

#include <QFile>
#include <QObject>
#include <QtTest>

using lmms::VibeTagIndex;

class VibeTagsTest : public QObject
{
	Q_OBJECT
private slots:
	void exactFileRule()
	{
		auto idx = VibeTagIndex{};
		idx.parse("presets/TripleOscillator/WarmStack.xpf = warm, pad, soft\n");
		QCOMPARE(idx.tagsFor("/usr/share/lmms/presets/TripleOscillator/WarmStack.xpf"),
			(QStringList{"warm", "pad", "soft"}));
		QCOMPARE(idx.tagsFor("C:\\Program Files\\LMMS\\data\\presets\\TripleOscillator\\WarmStack.xpf"),
			(QStringList{"warm", "pad", "soft"}));
		QVERIFY(idx.tagsFor("/x/presets/TripleOscillator/OtherWarmStack.xpf").isEmpty());
		QVERIFY(idx.tagsFor("/x/presets/Other/WarmStack.xpf").isEmpty());
	}

	void folderRuleIsRecursive()
	{
		auto idx = VibeTagIndex{};
		idx.parse("samples/groove-kits/lofi/ = lofi, dusty\nsamples/groove-kits/* = groovy");
		QCOMPARE(idx.tagsFor("/d/samples/groove-kits/lofi/kick_tape.ogg"), (QStringList{"lofi", "dusty", "groovy"}));
		QCOMPARE(idx.tagsFor("/d/samples/groove-kits/house/clap.ogg"), (QStringList{"groovy"}));
		QVERIFY(idx.tagsFor("/d/samples/groove-kits-old/x.ogg").isEmpty());
	}

	void wildcardRule()
	{
		auto idx = VibeTagIndex{};
		idx.parse("samples/drums/kick_*.ogg = kick, punchy");
		QCOMPARE(idx.tagsFor("/d/samples/drums/kick_hard01.ogg"), (QStringList{"kick", "punchy"}));
		QVERIFY(idx.tagsFor("/d/samples/drums/snare01.ogg").isEmpty());
	}

	void absoluteUserRule()
	{
		auto idx = VibeTagIndex{};
		idx.parse("C:/Users/Owner/Samples/My Pad.wav = dreamy, Dark");
		QCOMPARE(idx.tagsFor("C:\\Users\\Owner\\Samples\\My Pad.wav"), (QStringList{"dreamy", "dark"}));
	}

	void commentsAndJunkAreIgnored()
	{
		auto idx = VibeTagIndex{};
		idx.parse("# header\n\nno equals sign\n= orphan\nfoo.xpf =   \n");
		QVERIFY(idx.isEmpty());
	}

	void tagMatchingIsForgiving()
	{
		auto idx = VibeTagIndex{};
		idx.parse("a/b.ogg = lo-fi, punchy");
		QVERIFY(idx.hasTag("/x/a/b.ogg", "lofi"));
		QVERIFY(idx.hasTag("/x/a/b.ogg", "Lo-Fi"));
		QVERIFY(idx.hasTag("/x/a/b.ogg", "punch"));
		QVERIFY(!idx.hasTag("/x/a/b.ogg", "dark"));
		QVERIFY(!idx.hasTag("/x/a/b.ogg", "-"));
	}

	void splitTags()
	{
		QCOMPARE(VibeTagIndex::splitTags(" Warm,dark  lo-fi;warm "), (QStringList{"warm", "dark", "lo-fi"}));
	}

	void factoryFileParses()
	{
		auto f = QFile{QString::fromUtf8(LMMS_SOURCE_DIR "/data/vibes/factory.vibes")};
		QVERIFY(f.open(QIODevice::ReadOnly));
		auto idx = VibeTagIndex{};
		idx.parse(QString::fromUtf8(f.readAll()));
		QVERIFY(idx.ruleCount() > 100);
		QVERIFY(idx.hasTag("/usr/share/lmms/samples/groove-kits/lofi/kick_tape.ogg", "lofi"));
		QVERIFY(idx.hasTag("/usr/share/lmms/presets/TripleOscillator/WarmStack.xpf", "warm"));
	}
};

QTEST_GUILESS_MAIN(VibeTagsTest)
#include "VibeTagsTest.moc"
