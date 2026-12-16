/*
 * FileSearchJob.cpp
 *
 * Copyright (c) 2025 saker <sakertooth@gmail.com>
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

#include "FileSearchJob.h"

#include <QDirIterator>
#include <QRegularExpression>

#include <algorithm>

#include "ThreadPool.h"

namespace lmms::gui {
FileSearchJob::FileSearchJob(QObject* parent)
	: QObject(parent)
{
	// The worker emits tagged signals; they are delivered on this object's thread, where results
	// from an outdated search are discarded. Without this, typing quickly could show stale or
	// duplicated results from the previous keystroke's search.
	connect(this, &FileSearchJob::workerMatch, this, [this](const QString& path, unsigned generation) {
		if (generation == m_generation) { emit foundMatch(path); }
	}, Qt::QueuedConnection);
	connect(this, &FileSearchJob::workerStarted, this, [this](unsigned generation) {
		if (generation == m_generation) { emit started(); }
	}, Qt::QueuedConnection);
	connect(this, &FileSearchJob::workerFinished, this, [this](unsigned generation) {
		if (generation == m_generation) { emit finished(); }
	}, Qt::QueuedConnection);
}

FileSearchJob::~FileSearchJob()
{
	if (m_task.valid())
	{
		m_stop.test_and_set(std::memory_order_acquire);
		m_task.get();
	}
}

void FileSearchJob::search(Task task)
{
	if (m_task.valid())
	{
		m_stop.test_and_set(std::memory_order_acquire);
		m_task.get();
		m_stop.clear(std::memory_order_release);
	}

	const auto generation = ++m_generation;
	const auto fn = [this, task = std::move(task), generation] { runSearch(std::move(task), generation); };
	m_task = ThreadPool::instance().enqueue(std::move(fn));
}

void FileSearchJob::runSearch(Task task, unsigned generation)
{
	// RE expression that matches regular tokens, and tokens with double quotes around them
	static auto s_tokenRe = QRegularExpression{R"(\"([^"]+)\"|(\S+))"};

	auto tokensIt = s_tokenRe.globalMatch(task.filter);
	auto tokens = QStringList{};

	while (tokensIt.hasNext())
	{
		const auto match = tokensIt.next();
		const auto quoted = match.captured(1);
		const auto plain = match.captured(2);

		if (!quoted.isEmpty()) { tokens.push_back(quoted); }
		if (!plain.isEmpty()) { tokens.push_back(plain); }
	}

	emit workerStarted(generation);

	for (const auto& path : task.paths)
	{
		auto dirIt = QDirIterator{path, task.dirFilters,
			QDirIterator::IteratorFlag::Subdirectories | QDirIterator::IteratorFlag::FollowSymlinks};

		while (dirIt.hasNext() && !m_stop.test(std::memory_order_relaxed))
		{
			const auto fileInfo = QFileInfo{dirIt.next()};
			const auto fileName = fileInfo.fileName();
			const auto isFile = fileInfo.isFile();
			const auto containsToken = std::ranges::all_of(tokens, [&](const auto& token) {
				return fileName.contains(token, Qt::CaseInsensitive)
					|| (isFile && task.vibes && task.vibes->hasTag(fileInfo.filePath(), token));
			});

			const auto validDir = fileInfo.isDir() && containsToken;
			const auto validFile = fileInfo.isFile() && containsToken
				&& task.extensions.contains(QString{"*.%1"}.arg(fileInfo.completeSuffix()), Qt::CaseInsensitive);

			if (validDir || validFile) { emit workerMatch(fileInfo.filePath(), generation); }
		}
	}

	emit workerFinished(generation);
}

} // namespace lmms::gui
