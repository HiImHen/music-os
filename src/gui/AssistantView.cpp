/*
 * AssistantView.cpp - chat window for the Music OS assistant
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

#include "AssistantView.h"

#include <algorithm>

#include <QAction>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMdiSubWindow>
#include <QMenuBar>
#include <QPushButton>
#include <QScrollBar>
#include <QTextBrowser>
#include <QVBoxLayout>

#include "DeprecationHelper.h"
#include "GuiApplication.h"
#include "MainWindow.h"
#include "SubWindow.h"
#include "embed.h"

namespace lmms::gui
{

AssistantView::AssistantView() :
	QWidget(),
	m_controller(new AssistantController(this)),
	m_log(new QTextBrowser(this)),
	m_input(new QLineEdit(this)),
	m_sendButton(new QPushButton(tr("Do it"), this)),
	m_aiToggle(new QCheckBox(tr("Local AI (Ollama)"), this)),
	m_modelEdit(new QLineEdit(this))
{
	setWindowTitle(tr("Assistant"));
	setWindowIcon(embed::getIconPixmap("project_notes"));

	auto layout = new QVBoxLayout(this);
	layout->setContentsMargins(6, 6, 6, 6);
	layout->setSpacing(6);

	// Settings row: AI on/off and which local model to use
	auto settings = new QHBoxLayout;
	m_aiToggle->setToolTip(tr("When on, requests the built-in rules don't understand are sent to a "
		"language model running on this computer through Ollama. Nothing leaves your machine."));
	m_aiToggle->setChecked(m_controller->aiEnabled());
	m_aiToggle->setEnabled(AssistantController::aiSupported());
	m_modelEdit->setText(m_controller->ollamaModel());
	m_modelEdit->setToolTip(tr("Ollama model name, e.g. qwen3:4b. Download it once with \"ollama pull <name>\"."));
	m_modelEdit->setMaximumWidth(140);
	settings->addWidget(m_aiToggle);
	settings->addWidget(new QLabel(tr("Model:"), this));
	settings->addWidget(m_modelEdit);
	settings->addStretch();
	layout->addLayout(settings);

	m_log->setOpenLinks(false);
	m_log->setReadOnly(true);
	layout->addWidget(m_log, 1);

	auto inputRow = new QHBoxLayout;
	m_input->setPlaceholderText(tr("e.g. add a track called Vocals and put reverb on it"));
	m_input->installEventFilter(this);
	inputRow->addWidget(m_input, 1);
	inputRow->addWidget(m_sendButton);
	layout->addLayout(inputRow);

	connect(m_input, &QLineEdit::returnPressed, this, &AssistantView::send);
	connect(m_sendButton, &QPushButton::clicked, this, &AssistantView::send);
	connect(m_controller, &AssistantController::entry, this, &AssistantView::addEntry);
	connect(m_controller, &AssistantController::busyChanged, this, [this](bool busy) {
		m_input->setEnabled(!busy);
		m_sendButton->setEnabled(!busy);
		if (!busy) { m_input->setFocus(); }
	});
	connect(m_aiToggle, &QCheckBox::toggled, this, [this](bool on) {
		m_controller->setAiEnabled(on);
		updateStatus();
	});
	connect(m_modelEdit, &QLineEdit::editingFinished, this, [this] {
		m_controller->setOllamaModel(m_modelEdit->text());
		m_modelEdit->setText(m_controller->ollamaModel());
	});

	addEntry(AssistantController::Role::Info, tr("Tell me what to do with your project, in plain words. "
		"For example: \"add a track called Bass with lb302\", \"put reverb on the vocals\", "
		"\"turn the drums down 3 dB\". Type \"help\" for more."));
	updateStatus();

	// Live inside the workspace like the other editors
	MainWindow* mainWindow = getGUI()->mainWindow();
	SubWindow* window = mainWindow->addWindowedWidget(this);
	window->setAttribute(Qt::WA_DeleteOnClose, false);
	window->resize(460, 360);
	window->hide();

	// Menu bar entry + Ctrl+K from anywhere in the main window
	QAction* action = mainWindow->menuBar()->addAction(tr("&Assistant"));
	action->setShortcut(keySequence(Qt::CTRL, Qt::Key_K));
	action->setShortcutContext(Qt::ApplicationShortcut);
	action->setToolTip(tr("Open the assistant (Ctrl+K)"));
	connect(action, &QAction::triggered, this, &AssistantView::toggle);
}


void AssistantView::toggle()
{
	auto* window = qobject_cast<QMdiSubWindow*>(parentWidget());
	if (!window) { return; }
	if (window->isVisible() && m_input->hasFocus())
	{
		window->hide();
		return;
	}
	if (!m_placed)
	{
		// First time: dock it to the top-right of the workspace so it doesn't cover the song editor
		if (auto* area = window->mdiArea())
		{
			window->move(std::max(0, area->width() - window->width() - 10), 10);
		}
		m_placed = true;
	}
	window->show();
	window->raise();
	if (auto* area = window->mdiArea()) { area->setActiveSubWindow(window); }
	m_input->setFocus();
	m_input->selectAll();
}


bool AssistantView::eventFilter(QObject* watched, QEvent* event)
{
	// Up/Down in the input box walks through earlier requests, like a terminal
	if (watched == m_input && event->type() == QEvent::KeyPress && !m_history.isEmpty())
	{
		const auto* key = static_cast<QKeyEvent*>(event);
		if (key->key() == Qt::Key_Up || key->key() == Qt::Key_Down)
		{
			m_historyIndex += key->key() == Qt::Key_Up ? -1 : 1;
			m_historyIndex = std::clamp(m_historyIndex, 0, static_cast<int>(m_history.size()));
			m_input->setText(m_historyIndex < m_history.size() ? m_history[m_historyIndex] : QString());
			return true;
		}
	}
	return QWidget::eventFilter(watched, event);
}


void AssistantView::send()
{
	const QString text = m_input->text().trimmed();
	if (text.isEmpty() || m_controller->isBusy()) { return; }
	if (m_history.isEmpty() || m_history.last() != text) { m_history << text; }
	m_historyIndex = m_history.size();
	m_input->clear();
	m_controller->submit(text);
}


void AssistantView::addEntry(AssistantController::Role role, const QString& text)
{
	QString html = text.toHtmlEscaped().replace('\n', "<br>");
	switch (role)
	{
	case AssistantController::Role::User:
		html = QStringLiteral("<p style='margin-top:10px'><b>&gt; %1</b></p>").arg(html);
		break;
	case AssistantController::Role::Done:
		html = QStringLiteral("<p style='color:#5fd38d'>&#10003; %1</p>").arg(html);
		break;
	case AssistantController::Role::Problem:
		html = QStringLiteral("<p style='color:#f0a050'>&#9888; %1</p>").arg(html);
		break;
	case AssistantController::Role::Info:
		html = QStringLiteral("<p style='color:#b8c4d0'>%1</p>").arg(html);
		break;
	}
	m_log->append(html);
	m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
}


void AssistantView::updateStatus()
{
	m_modelEdit->setEnabled(m_aiToggle->isChecked());
	if (!AssistantController::aiSupported())
	{
		m_aiToggle->setToolTip(tr("This build was made without network support, so only the built-in commands work."));
	}
}

} // namespace lmms::gui
