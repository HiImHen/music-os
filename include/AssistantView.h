/*
 * AssistantView.h - chat window for the Music OS assistant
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

#ifndef LMMS_GUI_ASSISTANT_VIEW_H
#define LMMS_GUI_ASSISTANT_VIEW_H

#include <QStringList>
#include <QWidget>

#include "AssistantController.h"

class QCheckBox;
class QLineEdit;
class QPushButton;
class QTextBrowser;

namespace lmms::gui
{

//! A small chat window: type a request, see what was done. Toggle with Ctrl+K.
class AssistantView : public QWidget
{
	Q_OBJECT
public:
	AssistantView();

	//! Show the window and put the cursor in the input box, or hide it if it already has focus.
	void toggle();

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	void send();
	void addEntry(AssistantController::Role role, const QString& text);
	void updateStatus();

	AssistantController* m_controller;
	QTextBrowser* m_log;
	QLineEdit* m_input;
	QPushButton* m_sendButton;
	QCheckBox* m_aiToggle;
	QLineEdit* m_modelEdit;

	QStringList m_history;
	int m_historyIndex = 0;
	bool m_placed = false;
};

} // namespace lmms::gui

#endif // LMMS_GUI_ASSISTANT_VIEW_H
