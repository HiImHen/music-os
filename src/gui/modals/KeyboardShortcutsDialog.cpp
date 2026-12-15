/*
 * KeyboardShortcutsDialog.cpp - cheat sheet of keyboard shortcuts
 *
 * Copyright (c) 2026 Music OS contributors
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


#include "KeyboardShortcutsDialog.h"

#include <QDialogButtonBox>
#include <QTextBrowser>
#include <QVBoxLayout>

#include "KeyboardShortcuts.h"

namespace lmms::gui
{

namespace
{

struct Shortcut
{
	QString keys;
	QString action;
};

QString section(const QString& title, const QList<Shortcut>& rows)
{
	QString html = QString("<h3 style='margin-top:14px;margin-bottom:4px;'>%1</h3>"
		"<table cellspacing='0' cellpadding='3' width='100%'>").arg(title.toHtmlEscaped());
	for (const auto& row : rows)
	{
		html += QString("<tr><td width='38%'><b>%1</b></td><td>%2</td></tr>")
			.arg(row.keys.toHtmlEscaped(), row.action.toHtmlEscaped());
	}
	return html + "</table>";
}

} // namespace

KeyboardShortcutsDialog::KeyboardShortcutsDialog(QWidget* parent) :
	QDialog(parent)
{
	setWindowTitle(tr("Keyboard Shortcuts"));
	setAttribute(Qt::WA_DeleteOnClose);
	setModal(false);
	resize(520, 640);

	const QString ctrl = UI_CTRL_KEY;
	const QString alt = UI_ALT_KEY;

	QString html;
	html += "<p>" + tr("Tip: the F-keys work from anywhere, even when an editor is detached into its own window.").toHtmlEscaped() + "</p>";

	html += section(tr("Switch windows"), {
		{"F5  /  " + ctrl + "+1", tr("Song Editor (arrange your song)")},
		{"F6  /  " + ctrl + "+2", tr("Pattern Editor (beats and loops)")},
		{"F7  /  " + ctrl + "+3", tr("Piano Roll (notes and melodies)")},
		{ctrl + "+4", tr("Automation Editor")},
		{"F9  /  " + ctrl + "+5", tr("Mixer")},
		{ctrl + "+6", tr("Controller Rack")},
		{ctrl + "+7", tr("Project Notes")},
		{alt + "+F8", tr("Show or hide the browser on the left")},
		{ctrl + "+Shift+L", tr("Arrange windows into the standard layout")},
		{"F11", tr("Full screen")},
		{"Shift+F11", tr("Maximise the current editor")},
		{ctrl + "+Shift+D", tr("Detach all editors into separate windows")},
		{"F1", tr("Show this list")},
	});

	html += section(tr("Playback"), {
		{tr("Space"), tr("Play / stop the editor you used last")},
		{tr("Shift+Space"), tr("Pause / resume")},
		{tr("Home"), tr("Jump to the start (Song Editor)")},
		{tr("Left / Right"), tr("Move the playhead one bar (Song Editor)")},
	});

	html += section(tr("Project"), {
		{ctrl + "+N", tr("New project")},
		{ctrl + "+O", tr("Open project")},
		{ctrl + "+S", tr("Save")},
		{ctrl + "+Shift+S", tr("Save as")},
		{ctrl + "+" + alt + "+S", tr("Save as new version")},
		{ctrl + "+E", tr("Export song to audio")},
		{ctrl + "+Shift+E", tr("Export each track separately (stems)")},
		{ctrl + "+M", tr("Export MIDI")},
		{ctrl + "+Z  /  " + ctrl + "+Y", tr("Undo / redo")},
	});

	html += section(tr("Song Editor"), {
		{ctrl + "+A", tr("Select all clips")},
		{tr("Esc"), tr("Clear selection")},
		{tr("Delete"), tr("Delete selected clips")},
		{tr("Shift+Enter"), tr("Insert a bar at the playhead")},
		{tr("Shift+Delete"), tr("Remove the bar at the playhead")},
		{ctrl + "+0", tr("Reset zoom")},
	});

	html += section(tr("Pattern Editor"), {
		{"+  /  -", tr("Next / previous pattern")},
	});

	html += section(tr("Piano Roll"), {
		{"Shift+D", tr("Draw mode")},
		{"Shift+E", tr("Erase mode")},
		{"Shift+S", tr("Select mode")},
		{"Shift+T", tr("Pitch bend mode")},
		{"Shift+K", tr("Knife (split notes)")},
		{"Shift+G", tr("Glue selected notes")},
		{"Shift+F", tr("Fill gaps between notes")},
		{"Shift+C", tr("Cut overlapping notes")},
		{"Shift+J", tr("Strum selected chord")},
		{"Shift+R", tr("Reverse selected notes")},
		{ctrl + "+A", tr("Select all notes")},
		{ctrl + "+C / X / V", tr("Copy / cut / paste")},
		{tr("Delete"), tr("Delete selected notes")},
	});

	auto browser = new QTextBrowser(this);
	browser->setOpenLinks(false);
	browser->setHtml(html);

	auto buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);

	auto layout = new QVBoxLayout(this);
	layout->addWidget(browser);
	layout->addWidget(buttons);
}

} // namespace lmms::gui
