// SPDX-FileCopyrightText: 2022 Sefa Eyeoglu <contact@scrumplex.net>
// SPDX-FileCopyrightText: 2022 Rachel Powers <508861+Ryex@users.noreply.github.com>
// SPDX-FileCopyrightText: 2022 kumquat-ir <66188216+kumquat-ir@users.noreply.github.com>
//
// SPDX-License-Identifier: GPL-3.0-only

/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *  Copyright (C) 2022 Rachel Powers <508861+Ryex@users.noreply.github.com>
 *  Copyright (C) 2022 kumquat-ir <66188216+kumquat-ir@users.noreply.github.com>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include "AwakePopupDialog.h"
#include <QList>
#include <QString>

#include <QFileSystemWatcher>
#include <QHash>
#include <QTimer>

#include "tasks/ConcurrentTask.h"

class QPushButton;
class QLabel;

struct BlockedMod {
    QString name;
    QString websiteUrl;
    QString hash;
    bool matched;
    QString localPath;
    QString targetFolder;
    bool disabled = false;
    bool move = false;
};

class BlockedModsDialog : public AwakePopupDialog {
    Q_OBJECT

   public:
    BlockedModsDialog(QWidget* parent, const QString& title, const QString& text, QList<BlockedMod>& mods, QString hashType = "sha1");

    ~BlockedModsDialog() override;
    static QString systemDownloads();

   protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

   protected slots:
    void done(int r) override;

   private:
    QList<QLabel*> m_statusLabels;
    QList<QPushButton*> m_downloadButtons;
    QLabel* m_summary;
    QLabel* m_folders;
    QPushButton* m_openMissing;
    QList<BlockedMod>& m_mods;
    QFileSystemWatcher m_watcher;
    QTimer m_rescanTimer;
    QHash<QString, QPair<qint64, qint64>> m_scannedFiles;
    shared_qobject_ptr<ConcurrentTask> m_hashingTask;
    QSet<QString> m_pendingHashPaths;
    bool m_rehashPending = false;
    QString m_hashType;

    void openAll(bool missingOnly);
    void addDownloadFolder();
    void update();
    void directoryChanged(const QString& path);
    void setupWatch();
    void watchPath(const QString& path, bool watchRecursive = false);
    void scanPaths();
    void scanPath(const QString& path, bool startTask);
    void addHashTask(const QString& path);
    void buildHashTask(const QString& path);
    void checkMatchHash(const QString& hash, const QString& path);
    void validateMatchedMods();
    void runHashTask();
    void hashTaskFinished();

    bool checkValidPath(const QString& path);
};

QDebug operator<<(QDebug debug, const BlockedMod& m);
