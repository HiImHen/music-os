/*
 * VibeTags.h - mood/"vibe" tags for presets, samples and projects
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

#ifndef LMMS_VIBE_TAGS_H
#define LMMS_VIBE_TAGS_H

#include <QHash>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>
#include <memory>

#include "lmms_export.h"

namespace lmms {

//! A read-only lookup table from file paths to vibe tags ("warm", "dark", "lo-fi", ...).
//!
//! Tags come from plain-text ".vibes" files, one rule per line:
//!
//!     # comment
//!     presets/TripleOscillator/WarmStack.xpf = warm, pad, soft
//!     samples/groove-kits/lofi/              = lofi, dusty
//!     samples/drums/kick_*.ogg               = kick
//!     C:/Users/me/Samples/MyPad.wav          = dreamy
//!
//! A pattern ending in "/" (or "/" plus "*") is a folder rule and tags everything below that folder.
//! Relative patterns match the end of a path, so "presets/X/Y.xpf" matches wherever the
//! factory data folder is installed. Patterns may use * and ? wildcards.
class LMMS_EXPORT VibeTagIndex
{
public:
	//! Add the rules found in @p text. Later rules add to (never remove) earlier tags.
	void parse(const QString& text);

	//! All tags that apply to @p path, de-duplicated, in rule order.
	QStringList tagsFor(const QString& path) const;

	//! True if @p token matches one of @p path's tags (prefix match, ignoring case,
	//! spaces and dashes, so "lofi" finds "lo-fi" and "punch" finds "punchy").
	bool hasTag(const QString& path, const QString& token) const;

	bool isEmpty() const { return m_ruleCount == 0; }
	int ruleCount() const { return m_ruleCount; }

	//! Lower-cases and strips everything except letters and digits.
	static QString normalize(const QString& s);

	//! Split a user-typed list like "warm, dark  lo-fi" into clean tags.
	static QStringList splitTags(const QString& s);

private:
	struct Rule
	{
		QString suffix;			 //!< lower-case, '/'-separated pattern (exact and folder rules)
		QRegularExpression regex; //!< used by wildcard rules only
		QStringList tags;
	};

	static QString cleanPath(const QString& path);

	QHash<QString, QVector<Rule>> m_fileRules; //!< exact rules keyed by lower-case file name
	QVector<Rule> m_folderRules;
	QVector<Rule> m_wildcardRules;
	int m_ruleCount = 0;
};

//! Application-wide access to the factory + user vibe tags.
class LMMS_EXPORT VibeTags
{
public:
	//! Current index (thread-safe snapshot; cheap to copy).
	static std::shared_ptr<const VibeTagIndex> index();

	//! Re-read the factory and user tag files.
	static void reload();

	//! The user's own tag file (created on first save), e.g. ~/Documents/lmms/my.vibes
	static QString userFile();

	//! Replace the user tags for one absolute file path and save. Empty @p tags removes them.
	static bool setUserTags(const QString& absolutePath, const QStringList& tags);

	//! The user tags previously saved for @p absolutePath.
	static QStringList userTags(const QString& absolutePath);

	//! Vibes offered as one-click filters in the browser.
	static QStringList suggestedVibes();
};

} // namespace lmms

#endif // LMMS_VIBE_TAGS_H
