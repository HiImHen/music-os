/*
 * VibeTags.cpp - mood/"vibe" tags for presets, samples and projects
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

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTextStream>
#include <algorithm>
#include <mutex>

#include "ConfigManager.h"

namespace lmms {

namespace {
//! '*' and '?' wildcards that may also cross '/' (Qt's own conversion needs Qt 6.6 for that).
QRegularExpression wildcardRegex(const QString& pattern)
{
	auto re = QRegularExpression::escape(pattern);
	re.replace("\\*", ".*");
	re.replace("\\?", ".");
	return QRegularExpression{"^" + re + "$"};
}

constexpr auto UserFileHeader = "# Music OS - your own vibe tags. One line per file: <path> = tag, tag\n"
								"# Edit freely, or right-click a file in the browser and choose \"Tag vibes...\".\n";
} // namespace

QString VibeTagIndex::normalize(const QString& s)
{
	QString out;
	out.reserve(s.size());
	for (const auto c : s)
	{
		if (c.isLetterOrNumber()) { out += c.toLower(); }
	}
	return out;
}

QStringList VibeTagIndex::splitTags(const QString& s)
{
	QStringList out;
	for (auto part : s.split(QRegularExpression{"[,;\\s]+"}, Qt::SkipEmptyParts))
	{
		part = part.trimmed().toLower();
		if (!part.isEmpty() && !out.contains(part)) { out.push_back(part); }
	}
	return out;
}

QString VibeTagIndex::cleanPath(const QString& path)
{
	// Treat '\\' as a separator on every platform, so tag files written on Windows work anywhere.
	auto p = QString{path}.replace('\\', '/').toLower();
	while (p.contains("//")) { p.replace("//", "/"); }
	return p;
}

void VibeTagIndex::parse(const QString& text)
{
	const auto lines = text.split('\n');
	for (auto line : lines)
	{
		line = line.trimmed();
		if (line.isEmpty() || line.startsWith('#')) { continue; }

		// Split on the LAST '=' so paths containing '=' still work.
		const auto eq = line.lastIndexOf('=');
		if (eq <= 0) { continue; }

		auto pattern = cleanPath(line.left(eq).trimmed());
		const auto tags = splitTags(line.mid(eq + 1));
		if (pattern.isEmpty() || tags.isEmpty()) { continue; }

		// "folder/" followed by a lone wildcard is the same as "folder/"
		if (pattern.size() > 1 && pattern.endsWith(QChar{'*'}) && pattern.at(pattern.size() - 2) == QChar{'/'}) { pattern.chop(1); }
		if (pattern.startsWith("./")) { pattern = pattern.mid(2); }

		auto rule = Rule{};
		rule.tags = tags;

		if (pattern.endsWith('/'))
		{
			// folder rule: everything below this folder
			rule.suffix = pattern.startsWith('/') || pattern.contains(':') ? pattern : "/" + pattern;
			m_folderRules.push_back(rule);
		}
		else if (pattern.contains('*') || pattern.contains('?'))
		{
			const auto anchored = pattern.startsWith('/') || pattern.contains(':') ? pattern : QString{QChar{'*'}} + '/' + pattern;
			rule.regex = wildcardRegex(anchored);
			m_wildcardRules.push_back(rule);
		}
		else
		{
			rule.suffix = pattern.startsWith('/') || pattern.contains(':') ? pattern : "/" + pattern;
			const auto fileName = pattern.section('/', -1);
			m_fileRules[fileName].push_back(rule);
		}
		++m_ruleCount;
	}
}

QStringList VibeTagIndex::tagsFor(const QString& path) const
{
	if (m_ruleCount == 0) { return {}; }

	const auto p = cleanPath(path);
	const auto withSlash = p.startsWith('/') ? p : "/" + p;
	QStringList result;
	const auto add = [&result](const QStringList& tags) {
		for (const auto& t : tags)
		{
			if (!result.contains(t)) { result.push_back(t); }
		}
	};

	for (const auto& rule : m_folderRules)
	{
		if (withSlash.contains(rule.suffix) || p.startsWith(rule.suffix)) { add(rule.tags); }
	}
	for (const auto& rule : m_wildcardRules)
	{
		if (rule.regex.match(withSlash).hasMatch() || rule.regex.match(p).hasMatch()) { add(rule.tags); }
	}
	const auto it = m_fileRules.constFind(p.section('/', -1));
	if (it != m_fileRules.constEnd())
	{
		for (const auto& rule : *it)
		{
			if (withSlash.endsWith(rule.suffix) || p == rule.suffix) { add(rule.tags); }
		}
	}
	return result;
}

bool VibeTagIndex::hasTag(const QString& path, const QString& token) const
{
	const auto needle = normalize(token);
	if (needle.isEmpty()) { return false; }
	const auto tags = tagsFor(path);
	return std::any_of(tags.begin(), tags.end(), [&](const QString& tag) { return normalize(tag).startsWith(needle); });
}


// ---------------------------------------------------------------------------

namespace {
std::mutex s_mutex;
std::shared_ptr<const VibeTagIndex> s_index;

QString readFile(const QString& path)
{
	auto f = QFile{path};
	if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) { return {}; }
	return QString::fromUtf8(f.readAll());
}

QString factoryFile()
{
	return ConfigManager::inst()->dataDir() + "vibes/factory.vibes";
}

//! Parse the user file into (path, tags line) pairs, preserving order.
QVector<QPair<QString, QString>> readUserEntries()
{
	QVector<QPair<QString, QString>> entries;
	for (const auto& raw : readFile(VibeTags::userFile()).split('\n'))
	{
		const auto line = raw.trimmed();
		if (line.isEmpty() || line.startsWith('#')) { continue; }
		const auto eq = line.lastIndexOf('=');
		if (eq <= 0) { continue; }
		entries.push_back({line.left(eq).trimmed(), line.mid(eq + 1).trimmed()});
	}
	return entries;
}
} // namespace

std::shared_ptr<const VibeTagIndex> VibeTags::index()
{
	{
		auto lock = std::lock_guard{s_mutex};
		if (s_index) { return s_index; }
	}
	reload();
	auto lock = std::lock_guard{s_mutex};
	return s_index;
}

void VibeTags::reload()
{
	auto idx = std::make_shared<VibeTagIndex>();
	idx->parse(readFile(factoryFile()));
	idx->parse(readFile(userFile()));
	auto lock = std::lock_guard{s_mutex};
	s_index = std::move(idx);
}

QString VibeTags::userFile()
{
	return ConfigManager::inst()->workingDir() + "my.vibes";
}

QStringList VibeTags::userTags(const QString& absolutePath)
{
	const auto key = QDir::fromNativeSeparators(absolutePath);
	for (const auto& [path, tags] : readUserEntries())
	{
		if (QDir::fromNativeSeparators(path).compare(key, Qt::CaseInsensitive) == 0)
		{
			return VibeTagIndex::splitTags(tags);
		}
	}
	return {};
}

bool VibeTags::setUserTags(const QString& absolutePath, const QStringList& tags)
{
	const auto key = QDir::fromNativeSeparators(absolutePath);
	auto entries = readUserEntries();
	entries.erase(std::remove_if(entries.begin(), entries.end(),
					  [&](const auto& e) { return QDir::fromNativeSeparators(e.first).compare(key, Qt::CaseInsensitive) == 0; }),
		entries.end());
	if (!tags.isEmpty()) { entries.push_back({key, tags.join(", ")}); }

	QDir{}.mkpath(QFileInfo{userFile()}.absolutePath());
	auto file = QSaveFile{userFile()};
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) { return false; }
	auto out = QTextStream{&file};
	out << UserFileHeader;
	for (const auto& [path, line] : entries)
	{
		out << path << " = " << line << '\n';
	}
	out.flush();
	if (!file.commit()) { return false; }
	reload();
	return true;
}

QStringList VibeTags::suggestedVibes()
{
	return {"Warm", "Dark", "Bright", "Lo-fi", "Punchy", "Groovy", "Dreamy", "Hard", "Soft", "Retro", "Chill", "Weird"};
}

} // namespace lmms
