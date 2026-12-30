// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *  Copyright (C) 2023 TheKodeToad <TheKodeToad@proton.me>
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
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "InstanceList.h"
#ifdef Q_OS_WIN
#include "awake/integration/InstanceAuthority.h"
#include "awake/integration/InstanceDiscovery.h"
#include "awake/integration/ManagerWorkspaceLink.h"
#include "awake/integration/PhysicalInstanceLease.h"
#include "awake/integration/ProfileAccess.h"
#include "awake/integration/DurableIO.h"
#endif

#include <QDebug>
#include <QDirListing>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeData>
#include <QSet>
#include <QStack>
#include <QTimer>
#include <QUuid>
#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <algorithm>
#include <utility>
#include "Json.h"

#include "Application.h"
#include "BaseInstance.h"
#include "ExponentialSeries.h"
#include "FileSystem.h"

#include "InstanceTask.h"
#include "WatchLock.h"
#include "minecraft/MinecraftInstance.h"
#include "settings/INISettingsObject.h"

#ifdef Q_OS_WIN32
#include <windows.h>
#endif

const static int g_GROUP_FILE_FORMAT_VERSION = 1;

namespace {
struct RemovalResult {
    bool removed = false;
    TrashHistoryItem history;
    QString error;
};

class InstanceRemovalTask final : public Task {
public:
    InstanceRemovalTask(TrashHistoryItem item, QList<ShortcutData> shortcuts)
        : m_item(std::move(item)), m_shortcuts(std::move(shortcuts))
    {
        connect(&m_watcher, &QFutureWatcher<RemovalResult>::finished, this, [this] {
            m_result = m_watcher.result();
            if (m_result.error.isEmpty()) emitSucceeded();
            else emitFailed(m_result.error);
        });
    }
    const RemovalResult& result() const { return m_result; }
protected:
    void executeTask() override
    {
        setStatus(tr("Deleting instance…"));
        setProgress(0, 0);
        // The worker owns only copied paths; model, settings and history stay on the GUI thread.
        m_watcher.setFuture(QtConcurrent::run([item = m_item, shortcuts = m_shortcuts] {
            RemovalResult result;
            result.history = item;
            result.removed = FS::trash(item.path, &result.history.trashPath) ||
                             FS::moveToLocalTrash(item.path, &result.history.trashPath);
            if (!result.removed) {
                result.error = QObject::tr("The instance could not be moved to the recycle bin. Close programs using its files and try again.");
                return result;
            }
            QStringList errors;
            for (const auto& shortcut : shortcuts) {
                QString trashPath;
                if (FS::trash(shortcut.filePath, &trashPath)) {
                    result.history.shortcuts.append({shortcut, trashPath});
                } else if (!FS::deletePath(shortcut.filePath)) {
                    errors.append(QObject::tr("Could not remove shortcut: %1").arg(shortcut.filePath));
                }
            }
            result.error = errors.join('\n');
            return result;
        }));
    }
private:
    TrashHistoryItem m_item;
    QList<ShortcutData> m_shortcuts;
    RemovalResult m_result;
    QFutureWatcher<RemovalResult> m_watcher;
};
}

static QStringList instanceDirectories(const QStringList& paths)
{
    QStringList result;
    for (const auto& path : paths) {
        if (path.isEmpty()) continue;
        QDir dir(path);
        if (path == "instances" && !dir.exists()) QDir::current().mkdir(path);
        const auto canonical = dir.canonicalPath();
        // Keep the primary slot even when a removable drive is offline.
        const auto resolved = canonical.isEmpty() ? dir.absolutePath() : canonical;
        if (!result.contains(resolved)) result.append(resolved);
    }
    return result;
}

InstanceList::InstanceList(SettingsObject* settings, const QStringList& instDirs, QObject* parent)
    : QAbstractListModel(parent), m_globalSettings(settings), m_watcher(new QFileSystemWatcher(this))
{
    resumeWatch();

    connect(this, &InstanceList::instancesChanged, this, &InstanceList::providerUpdated);

    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &InstanceList::instanceDirContentsChanged);

    m_instDirs = instanceDirectories(instDirs);
    for (const auto& dir : std::as_const(m_instDirs))
        if (QDir(dir).exists()) m_watcher->addPath(dir);
}

Qt::DropActions InstanceList::supportedDragActions() const
{
    return Qt::MoveAction;
}

Qt::DropActions InstanceList::supportedDropActions() const
{
    return Qt::MoveAction;
}

bool InstanceList::canDropMimeData(const QMimeData* data,
                                   [[maybe_unused]] Qt::DropAction action,
                                   [[maybe_unused]] int row,
                                   [[maybe_unused]] int column,
                                   [[maybe_unused]] const QModelIndex& parent) const
{
    return data != nullptr && data->hasFormat("application/x-instanceid");
}

bool InstanceList::dropMimeData(const QMimeData* data,
                                [[maybe_unused]] Qt::DropAction action,
                                [[maybe_unused]] int row,
                                [[maybe_unused]] int column,
                                [[maybe_unused]] const QModelIndex& parent)
{
    return data != nullptr && data->hasFormat("application/x-instanceid");
}

QStringList InstanceList::mimeTypes() const
{
    auto types = QAbstractListModel::mimeTypes();
    types.push_back("application/x-instanceid");
    return types;
}

QMimeData* InstanceList::mimeData(const QModelIndexList& indexes) const
{
    auto* mimeData = QAbstractListModel::mimeData(indexes);
    if (indexes.size() == 1) {
        auto instanceId = data(indexes[0], InstanceIDRole).toString();
        mimeData->setData("application/x-instanceid", instanceId.toUtf8());
    }
    return mimeData;
}

QStringList InstanceList::getLinkedInstancesById(const QString& id) const
{
    QStringList linkedInstances;
    for (const auto& inst : m_instances) {
        if (inst->isLinkedToInstanceId(id)) {
            linkedInstances.append(inst->id());
        }
    }
    return linkedInstances;
}

int InstanceList::rowCount(const QModelIndex& parent) const
{
    Q_UNUSED(parent);
    return count();
}

QModelIndex InstanceList::index(int row, int column, const QModelIndex& parent) const
{
    Q_UNUSED(parent);
    if (row < 0 || row >= count()) {
        return {};
    }
    return createIndex(row, column, m_instances.at(row).get());
}

QVariant InstanceList::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) {
        return QVariant();
    }
    auto* pdata = static_cast<MinecraftInstance*>(index.internalPointer());
    switch (role) {
        case InstancePointerRole: {
            QVariant v = QVariant::fromValue((void*)pdata);
            return v;
        }
        case InstanceIDRole: {
            return pdata->id();
        }
        case Qt::EditRole:
        case Qt::DisplayRole: {
            return pdata->name();
        }
        case Qt::AccessibleTextRole: {
            return tr("%1 Instance").arg(pdata->name());
        }
        case Qt::ToolTipRole: {
            return pdata->instanceRoot();
        }
        case Qt::DecorationRole: {
            return pdata->iconKey();
        }
        // HACK: see InstanceView.h in gui!
        case GroupRole: {
            return m_instanceGroupIndex.value(pdata->id());
        }
        default:
            break;
    }
    return QVariant();
}

bool InstanceList::setData(const QModelIndex& index, const QVariant& value, int role)
{
    if (!index.isValid()) {
        return false;
    }
    if (role != Qt::EditRole) {
        return false;
    }
    auto* pdata = static_cast<MinecraftInstance*>(index.internalPointer());
    auto newName = value.toString();
    if (pdata->name() == newName) {
        return true;
    }
    pdata->setName(newName);
    return true;
}

Qt::ItemFlags InstanceList::flags(const QModelIndex& index) const
{
    Qt::ItemFlags f;
    if (index.isValid()) {
        f |= (Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable);
    }
    return f;
}

GroupId InstanceList::getInstanceGroup(const InstanceId& id) const
{
    // Snapshots already have the folder ID. Only UUID callers need to resolve it.
    if (m_instanceSet.contains(id)) return m_instanceGroupIndex.value(id);
    auto* inst = getInstanceById(id);
    if (!inst) {
        return {};
    }
    auto iter = m_instanceGroupIndex.find(inst->id());
    if (iter != m_instanceGroupIndex.end()) {
        return *iter;
    }
    return {};
}

void InstanceList::setInstanceGroup(const InstanceId& id, GroupId name)
{
    if (name.isEmpty() && !name.isNull()) {
        name = QString();
    }

    auto* inst = getInstanceById(id);
    if (!inst) {
        qDebug() << "Attempt to set a null instance's group";
        return;
    }

    bool changed = false;
    auto iter = m_instanceGroupIndex.find(inst->id());
    if (iter != m_instanceGroupIndex.end()) {
        if (*iter != name) {
            decreaseGroupCount(*iter);
            *iter = name;
            changed = true;
        }
    } else {
        changed = true;
        m_instanceGroupIndex[id] = name;
    }

    if (changed) {
        increaseGroupCount(name);
        auto idx = getInstIndex(inst);
        emit dataChanged(index(idx), index(idx), { GroupRole });
        saveGroupList();
    }
}

QStringList InstanceList::getGroups()
{
    return m_groupNameCache.keys();
}

void InstanceList::deleteGroup(const GroupId& name)
{
    m_groupNameCache.remove(name);
    m_collapsedGroups.remove(name);

    bool removed = false;
    qDebug() << "Delete group" << name;
    for (auto& instance : m_instances) {
        const QString& instID = instance->id();
        const QString instGroupName = getInstanceGroup(instID);
        if (instGroupName == name) {
            m_instanceGroupIndex.remove(instID);
            qDebug() << "Remove" << instID << "from group" << name;
            removed = true;
            auto idx = getInstIndex(instance.get());
            if (idx >= 0) {
                emit dataChanged(index(idx), index(idx), { GroupRole });
            }
        }
    }
    if (removed) {
        saveGroupList();
    }
}

void InstanceList::renameGroup(const QString& src, const QString& dst)
{
    m_groupNameCache.remove(src);
    if (m_collapsedGroups.remove(src)) {
        m_collapsedGroups.insert(dst);
    }

    bool modified = false;
    qDebug() << "Rename group" << src << "to" << dst;
    for (auto& instance : m_instances) {
        const QString& instID = instance->id();
        const QString instGroupName = getInstanceGroup(instID);
        if (instGroupName == src) {
            m_instanceGroupIndex[instID] = dst;
            increaseGroupCount(dst);
            qDebug() << "Set" << instID << "group to" << dst;
            modified = true;
            auto idx = getInstIndex(instance.get());
            if (idx >= 0) {
                emit dataChanged(index(idx), index(idx), { GroupRole });
            }
        }
    }
    if (modified) {
        saveGroupList();
    }
}

bool InstanceList::isGroupCollapsed(const QString& group)
{
    return m_collapsedGroups.contains(group);
}

bool InstanceList::trashInstance(const InstanceId& id)
{
    auto* inst = getInstanceById(id);
    if (inst && inst->isManagerLinked()) return false;
    if (!inst) {
        qWarning() << "Cannot trash instance" << id << ". No such instance is present (deleted externally?).";
        return false;
    }

    QString cachedGroupId = m_instanceGroupIndex[id];

    qDebug() << "Will trash instance" << id;
    QString trashedLoc;

    if (m_instanceGroupIndex.remove(id) != 0) {
        decreaseGroupCount(cachedGroupId);
        saveGroupList();
    }

    if (!FS::trash(inst->instanceRoot(), &trashedLoc) && !FS::moveToLocalTrash(inst->instanceRoot(), &trashedLoc)) {
        qWarning() << "Trash of instance" << id << "has not been completely successful...";
        return false;
    }

    qDebug() << "Instance" << id << "has been trashed by the launcher.";
    m_trashHistory.push({ id, inst->instanceRoot(), trashedLoc, cachedGroupId });

    // Also trash all of its shortcuts; we remove the shortcuts if trash fails since it is invalid anyway
    for (const auto& [name, filePath, target] : inst->shortcuts()) {
        if (!FS::trash(filePath, &trashedLoc)) {
            qWarning() << "Trash of shortcut" << name << "at path" << filePath << "for instance" << id
                       << "has not been successful, trying to delete it instead...";
            if (!FS::deletePath(filePath)) {
                qWarning() << "Deletion of shortcut" << name << "at path" << filePath << "for instance" << id
                           << "has not been successful, given up...";
            } else {
                qDebug() << "Shortcut" << name << "at path" << filePath << "for instance" << id << "has been deleted by the launcher.";
            }
            continue;
        }
        qDebug() << "Shortcut" << name << "at path" << filePath << "for instance" << id << "has been trashed by the launcher.";
        m_trashHistory.top().shortcuts.append({ { name, filePath, target }, trashedLoc });
    }

    return true;
}

bool InstanceList::trashedSomething() const
{
    return !m_trashHistory.empty();
}

bool InstanceList::undoTrashInstance()
{
    if (m_trashHistory.empty()) {
        qWarning() << "Nothing to recover from trash.";
        return true;
    }

    auto top = m_trashHistory.pop();

    while (QDir(top.path).exists()) {
        top.id += "1";
        top.path += "1";
    }

    if (!QFile(top.trashPath).rename(top.path)) {
        qWarning() << "Moving" << top.trashPath << "back to" << top.path << "failed!";
        return false;
    }
    qDebug() << "Moving" << top.trashPath << "back to" << top.path;

    bool ok = true;
    for (const auto& [data, trashPath] : top.shortcuts) {
        if (QDir(data.filePath).exists()) {
            // Don't try to append 1 here as the shortcut may have suffixes like .app, just warn and skip it
            qWarning() << "Shortcut" << trashPath << "original directory" << data.filePath << "already exists!";
            ok = false;
            continue;
        }
        if (!QFile(trashPath).rename(data.filePath)) {
            qWarning() << "Moving shortcut from" << trashPath << "back to" << data.filePath << "failed!";
            ok = false;
            continue;
        }
        qDebug() << "Moving shortcut from" << trashPath << "back to" << data.filePath;
    }

    m_instanceGroupIndex[top.id] = top.groupName;
    increaseGroupCount(top.groupName);

    saveGroupList();
    emit instancesChanged();
    return ok;
}

void InstanceList::deleteInstance(const InstanceId& id)
{
    auto* inst = getInstanceById(id);
    if (inst && inst->isManagerLinked()) return;
    if (!inst) {
        qWarning() << "Cannot delete instance" << id << ". No such instance is present (deleted externally?).";
        return;
    }

    QString cachedGroupId = m_instanceGroupIndex[id];

    if (m_instanceGroupIndex.remove(id) != 0) {
        decreaseGroupCount(cachedGroupId);
        saveGroupList();
    }

    qDebug() << "Will delete instance" << id;
    if (!FS::deletePath(inst->instanceRoot())) {
        qWarning() << "Deletion of instance" << id << "has not been completely successful...";
        return;
    }

    qDebug() << "Instance" << id << "has been deleted by the launcher.";

    for (const auto& [name, filePath, target] : inst->shortcuts()) {
        if (!FS::deletePath(filePath)) {
            qWarning() << "Deletion of shortcut" << name << "at path" << filePath << "for instance" << id << "has not been successful...";
            continue;
        }
        qDebug() << "Shortcut" << name << "at path" << filePath << "for instance" << id << "has been deleted by the launcher.";
    }
}

bool InstanceList::removeInstance(const InstanceId& id, QString* error)
{
    const auto reject = [error](const QString& reason) {
        if (error) *error = reason;
        return false;
    };
    auto* instance = getInstanceById(id);
    if (isRemoving()) return reject(tr("Finish deleting the current instance first."));
    if (!instance) return reject(tr("This instance no longer exists."));
    if (instance->isManagerLinked()) return reject(tr("Manage this workspace's files in Awake Modpack Manager."));
    if (instance->isRunning()) return reject(tr("Stop the instance before deleting it."));
    m_removingId = id;
    m_removingName = instance->name();
    instance->saveNow();
    instance->settings()->suspendSave();
    instance->setDeleting(true);
    suspendWatch();
    auto* task = new InstanceRemovalTask({id, instance->instanceRoot(), {}, getInstanceGroup(id), {}}, instance->shortcuts());
    m_removalTask.reset(task);
    connect(task, &Task::finished, this, [this, id, task] {
        const auto result = task->result();
        if (result.removed) {
            const auto group = m_instanceGroupIndex.value(id);
            if (m_instanceGroupIndex.remove(id)) {
                decreaseGroupCount(group);
                saveGroupList();
            }
            m_trashHistory.push(result.history);
            if (m_globalSettings->get("SelectedInstance").toString() == id)
                m_globalSettings->set("SelectedInstance", QString());
        }
        if (!result.removed) {
            if (auto* remaining = getInstanceById(id)) {
                remaining->settings()->resumeSave();
                remaining->setDeleting(false);
                remaining->saveNow();
            }
        }
        m_removingId.clear();
        m_removingName.clear();
        m_removalTask.reset();
        emit instancesChanged();
        resumeWatch();
        emit removalFinished(id, result.error);
    });
    emit removalStarted(id, m_removingName);
    task->start();
    return true;
}

namespace {
QMap<InstanceId, InstanceLocator> getIdMapping(const std::vector<std::unique_ptr<MinecraftInstance>>& list)
{
    QMap<InstanceId, InstanceLocator> out;
    int i = 0;
    for (const auto& item : list) {
        auto id = item->id();
        if (out.contains(id)) {
            qWarning() << "Duplicate ID" << id << "in instance list";
        }
        out[id] = std::make_pair(item.get(), i);
        i++;
    }
    return out;
}
}  // namespace

QList<InstanceId> InstanceList::discoverInstances()
{
    QList<InstanceId> out;
    m_instanceRootDirMap.clear();
    for (const auto& rootDir : m_instDirs) {
        if (!QFileInfo(rootDir).isDir() || !QFileInfo(rootDir).isReadable()) {
            emit storageWarning(tr("An instance folder is unavailable. Reconnect its drive or check the folder in Settings, then refresh the library."));
            continue;
        }
        qInfo() << "Discovering instances in" << rootDir;
        for (const auto& dirInfo :
             QDirListing(rootDir, QDirListing::IteratorFlag::DirsOnly | QDirListing::IteratorFlag::ResolveSymlinks |
                                      QDirListing::IteratorFlag::IncludeHidden | QDirListing::IteratorFlag::FollowDirSymlinks)) {
            if (!QFileInfo::exists(FS::PathCombine(dirInfo.absoluteFilePath(), "instance.cfg"))) {
                continue;
            }
            // if it is a symlink, ignore it if it goes to ANY configured instance
            if (dirInfo.isSymLink()) {
                QFileInfo targetInfo(dirInfo.fileInfo().symLinkTarget());
                QString targetCanonical = targetInfo.canonicalFilePath();
                bool pointsIntoAnyRoot = std::ranges::any_of(m_instDirs, [&targetCanonical](const QString& otherRoot) {
                    const auto root = QFileInfo(otherRoot).canonicalFilePath();
                    return !root.isEmpty() && (root == targetCanonical || targetCanonical.startsWith(root + '/'));
                });
                if (pointsIntoAnyRoot) {
                    qDebug() << "Ignoring symlink" << dirInfo.filePath() << "that leads into a configured instance root";
                    continue;
                }
            }
            auto id = dirInfo.fileName();
            if (m_instanceRootDirMap.contains(id)) {
                qWarning() << "Duplicate instance ID" << id << "found in" << rootDir << "- already claimed by"
                           << m_instanceRootDirMap.value(id) << ". Skipping.";
                continue;
            }
            m_instanceRootDirMap[id] = rootDir;
            out.append(id);
            qInfo() << "Found instance ID" << id << "in" << rootDir;
        }
    }
#ifdef Q_OS_WIN
    m_managerLinks.clear();
    for (const auto& file : QDir("manager-links").entryInfoList({"*.json"}, QDir::Files)) {
        QFile record(file.absoluteFilePath());
        if (!record.open(QIODevice::ReadOnly) || record.size() > 16384) continue;
        const auto link = QJsonDocument::fromJson(record.readAll()).object();
        const auto path = link["path"].toString(), id = file.completeBaseName();
        const auto binding = Awake::Integration::managerWorkspaceBinding(path, link["physicalId"].toString());
        if (binding.isEmpty() || binding["registrationId"] != id) continue;
        if (out.contains(id)) {
            const auto discovered = FS::PathCombine(m_instanceRootDirMap.value(id), id);
            if (Awake::Integration::physicalIdentityV2(discovered) != link["physicalId"].toString()) continue;
            out.removeAll(id);
        }
        m_managerLinks[id] = link;
        m_instanceRootDirMap[id] = QFileInfo(path).dir().path();
        out.append(id);
    }
#endif
    m_instanceSet = QSet<QString>(out.begin(), out.end());
    m_instancesProbed = true;
    return out;
}

bool InstanceList::linkManagerWorkspace(const QString& path, QString* error)
{
#ifdef Q_OS_WIN
    using namespace Awake::Integration;
    const auto binding = managerWorkspaceBinding(path, {}, error);
    if (binding.isEmpty()) return false;
    const auto root = QFileInfo(path).canonicalFilePath(), id = binding["registrationId"].toString();
    if (auto* existing = getInstanceById(id); existing && existing->instanceRoot() != root) {
        if (error) *error = tr("Another instance already uses this name. Its files were preserved.");
        return false;
    }
    auto lease = acquireManagerWorkspace(root, binding["physicalId"].toString(), error);
    if (!lease) return false;
    const auto directory = QDir::current().filePath("manager-links");
    if (!createPrivateStorageDirectory(directory)) return false;
    const QJsonObject link{{"path", root}, {"physicalId", binding["physicalId"]}};
    if (!DurableIO::write(directory + '/' + id + ".json", QJsonDocument(link).toJson(QJsonDocument::Compact), error)) return false;
    lease.reset();
    loadList();
    if (!getInstanceById(id)) { if (error) *error = tr("The workspace could not be loaded. Open Manager and check its files."); return false; }
    emit instanceSelectRequest(id);
    return true;
#else
    if (error) *error = tr("Manager workspace linking currently requires Windows.");
    return false;
#endif
}

QString InstanceList::rootDirOf(const InstanceId& id) const
{
    return m_instanceRootDirMap.value(id, primaryDir());
}

InstanceList::InstListError InstanceList::loadList()
{
#ifdef Q_OS_WIN
    const Awake::Integration::InstanceAuthority::NativeLoadScope nativeLoadScope;
#endif
    auto existingIds = getIdMapping(m_instances);

    std::vector<std::unique_ptr<MinecraftInstance>> newList;

    const bool trace = qEnvironmentVariableIsSet("AWAKE_STARTUP_TIMING");
    QElapsedTimer timer;
    if (trace) timer.start();
    const auto discovered = discoverInstances();
    if (trace) qInfo() << "Startup phase: enumerate" << timer.restart() << "ms";
    if (!m_groupsLoaded) {
        loadGroupList();
        if (!m_groupsLoaded)
            emit storageWarning(tr("The instance groups could not be loaded. Group changes cannot be saved. Check instgroups.json and restart."));
    }
    QList<INISettingsObject*> pending;
    for (const auto& id : discovered) {
        auto* existing = existingIds.contains(id) ? existingIds[id].first : nullptr;
        const bool sameRoot = existing && QFileInfo(existing->instanceRoot()).canonicalFilePath() == QFileInfo(FS::PathCombine(rootDirOf(id), id)).canonicalFilePath();
        const bool wasLinked = existing && existing->isManagerLinked() && !existing->isManagerShared();
        const bool sameLink = existing && wasLinked == m_managerLinks.contains(id) &&
            (!wasLinked || existing->managerPhysicalId() == m_managerLinks[id]["physicalId"].toString());
        // Connecting or disconnecting in the Manager changes how this instance has to be loaded.
        const bool sameSharing = existing && (wasLinked || existing->isManagerShared() == QFileInfo::exists(rootDirOf(id) + "/" + id + "/.awake-integration/ownership.json"));
        if (sameRoot && sameLink && sameSharing) {
            existingIds.remove(id);
            qInfo() << "Should keep and soft-reload" << id;
        } else {
            std::unique_ptr<MinecraftInstance> instPtr = loadInstance(id, pending);
            if (instPtr) {
                newList.push_back(std::move(instPtr));
            }
        }
    }

    if (trace) qInfo() << "Startup phase: instance configs and models" << timer.restart() << "ms";
    INISettingsObject::resumeSaves(pending);
    if (trace) qInfo() << "Startup phase: initial settings writes" << timer.restart() << "ms";

    // TODO: looks like a general algorithm with a few specifics inserted. Do something about it.
    if (!existingIds.isEmpty()) {
        // get the list of removed instances and sort it by their original index, from last to first
        auto deadList = existingIds.values();
        auto orderSortPredicate = [](const InstanceLocator& a, const InstanceLocator& b) -> bool { return a.second > b.second; };
        std::ranges::sort(deadList, orderSortPredicate);
        // remove the contiguous ranges of rows
        int frontBookmark = -1;
        int backBookmark = -1;
        int currentItem = -1;
        auto removeNow = [this, &frontBookmark, &backBookmark, &currentItem]() {
            beginRemoveRows(QModelIndex(), frontBookmark, backBookmark);
            m_instances.erase(m_instances.begin() + frontBookmark, m_instances.begin() + backBookmark + 1);
            endRemoveRows();
            frontBookmark = -1;
            backBookmark = currentItem;
        };
        for (auto& removedItem : deadList) {
            auto* instPtr = removedItem.first;
            instPtr->invalidate();
            currentItem = removedItem.second;
            if (backBookmark == -1) {
                // no bookmark yet
                backBookmark = currentItem;
            } else if (currentItem == frontBookmark - 1) {
                // part of contiguous sequence, continue
            } else {
                // seam between previous and current item
                removeNow();
            }
            frontBookmark = currentItem;
        }
        if (backBookmark != -1) {
            removeNow();
        }
    }
    if (!newList.empty()) {
        add(newList);
    }
    if (trace) qInfo() << "Startup phase: publish instances" << timer.elapsed() << "ms";
    m_dirty = false;
    const bool complete = !m_instDirs.isEmpty() && std::cmp_equal(m_instances.size(), discovered.size()) &&
        std::ranges::all_of(m_instDirs, [](const auto& path) { return QFileInfo(path).isDir() && QFileInfo(path).isReadable(); });
    if (complete) migrateTotalPlayTime();
    return NoError;
}

void InstanceList::migrateTotalPlayTime()
{
    if (APPLICATION->playtimeSettings()->get("TotalPlayTimeMigrated").toBool()) {
        return;
    }

    qint64 existingTotal = 0;
    for (const auto& itr : m_instances) {
        if (itr->countTimePlayed()) {
            existingTotal += itr->totalTimePlayed();
        }
    }

    qint64 current = APPLICATION->playtimeSettings()->get("TotalPlayTime").toLongLong();
    SettingsObject::Lock lock(APPLICATION->playtimeSettings());
    APPLICATION->playtimeSettings()->set("TotalPlayTime", current + existingTotal);
    APPLICATION->playtimeSettings()->set("TotalPlayTimeMigrated", true);

    qDebug() << "Migrated" << existingTotal << "seconds of existing instance playtime into global TotalPlayTime.";
}

void InstanceList::saveNow()
{
    for (auto& item : m_instances) {
        item->saveNow();
    }
}

void InstanceList::add(std::vector<std::unique_ptr<MinecraftInstance>>& t)
{
    beginInsertRows(QModelIndex(), count(), static_cast<int>(count() + t.size() - 1));
    for (auto& ptr : t) {
        MinecraftInstance* inst = ptr.get();
        m_instances.push_back(std::move(ptr));
        connect(inst, &MinecraftInstance::propertiesChanged, this, [this, inst]() { propertiesChanged(inst); });
    }
    endInsertRows();
}

void InstanceList::resumeWatch()
{
    if (m_watchLevel > 0) {
        qWarning() << "Bad suspend level resume in instance list";
        return;
    }
    m_watchLevel++;
    if (m_watchLevel > 0 && m_dirty) {
        loadList();
    }
}

void InstanceList::suspendWatch()
{
    m_watchLevel--;
}

void InstanceList::providerUpdated()
{
    m_dirty = true;
    if (m_watchLevel == 1) {
        loadList();
    }
}

MinecraftInstance* InstanceList::getInstanceById(const QString& instId) const
{
    if (instId.isEmpty()) {
        return nullptr;
    }
    for (const auto& inst : m_instances) {
        if (inst->id() == instId || inst->uuid() == instId) {
            return inst.get();
        }
    }
    return nullptr;
}

MinecraftInstance* InstanceList::getInstanceByManagedName(const QString& managedName) const
{
    if (managedName.isEmpty()) {
        return {};
    }

    for (const auto& instance : m_instances) {
        if (instance->getManagedPackName() == managedName) {
            return instance.get();
        }
    }

    return {};
}

QModelIndex InstanceList::getInstanceIndexById(const QString& id) const
{
    return index(getInstIndex(getInstanceById(id)));
}

int InstanceList::getInstIndex(MinecraftInstance* inst) const
{
    int count = this->count();
    for (int i = 0; i < count; i++) {
        if (inst == m_instances.at(i).get()) {
            return i;
        }
    }
    return -1;
}

void InstanceList::propertiesChanged(MinecraftInstance* inst)
{
    int i = getInstIndex(inst);
    if (i != -1) {
        emit dataChanged(index(i), index(i));
    }
}

std::unique_ptr<MinecraftInstance> InstanceList::loadInstance(const InstanceId& id, QList<INISettingsObject*>& pending)
{
    auto instanceRoot = FS::PathCombine(rootDirOf(id), id);
#ifdef Q_OS_WIN
    const bool managerLinked = m_managerLinks.contains(id);
    QString sharedPhysicalId;
    const QDir ownership(FS::PathCombine(instanceRoot, ".awake-integration"));
    if (!managerLinked && ((ownership.exists() && !ownership.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot).isEmpty()) ||
        Awake::Integration::InstanceAuthority::blocksNativeLoad(instanceRoot))) {
        sharedPhysicalId = Awake::Integration::sharedInstanceBinding(instanceRoot)["physicalId"].toString();
        if (sharedPhysicalId.isEmpty() && !Awake::Integration::InstanceAuthority::clearAbandoned(instanceRoot)) {
            qWarning() << "Instance requires external ownership/recovery coordination:" << instanceRoot;
            return nullptr;
        }
    }
#endif
    auto instanceSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instanceRoot, "instance.cfg"));
#ifdef Q_OS_WIN
    if (managerLinked) {
        const auto local = QDir::current().filePath("manager-links/" + id + ".cfg");
        if (QFileInfo::exists(local)) instanceSettings = std::make_unique<INISettingsObject>(local);
        else {
            if (!instanceSettings->loadedSuccessfully()) {
                qWarning() << "Cannot read instance settings:" << instanceRoot;
                return nullptr;
            }
            if (!Awake::Integration::DurableIO::copy(instanceRoot + "/instance.cfg", local)) return nullptr;
            instanceSettings->setFilePath(local);
        }
    }
#endif

    if (!instanceSettings->loadedSuccessfully()) {
        qWarning() << "Cannot read instance settings:" << instanceSettings->filePath();
        return nullptr;
    }

    instanceSettings->registerSetting("InstanceType", "");

    const QString instType = instanceSettings->get("InstanceType").toString();
    if (!instType.isEmpty() && instType != "OneSix") {
        qDebug() << "Instance " << id << "has invalid type" << instType;
        return nullptr;
    }

    connect(instanceSettings.get(), &INISettingsObject::saveFailed, this, &InstanceList::storageWarning);
    // Batch first-time UUID writes only for ordinary local instances, never linked workspaces or aliases.
    const QFileInfo root(instanceRoot), config(instanceSettings->filePath());
    if (!m_managerLinks.contains(id) && !root.isSymLink() && !root.isJunction() && !config.isSymLink() && !config.isJunction()
#ifdef Q_OS_WIN
        && sharedPhysicalId.isEmpty()
#endif
    ) {
        instanceSettings->suspendSave();
        pending.append(instanceSettings.get());
    }
    auto inst = std::make_unique<MinecraftInstance>(m_globalSettings, std::move(instanceSettings), instanceRoot);
#ifdef Q_OS_WIN
    if (managerLinked) inst->setManagerLinked(m_managerLinks[id]["physicalId"].toString());
    if (!sharedPhysicalId.isEmpty()) inst->setManagerShared(sharedPhysicalId);
#endif
    qDebug() << "Loaded instance" << inst->name() << "from" << inst->instanceRoot();

    auto shortcut = inst->shortcuts();
    if (!shortcut.isEmpty()) {
        qDebug() << "Loaded" << shortcut.size() << "shortcut(s) for instance" << inst->name();
    }

    return inst;
}

void InstanceList::increaseGroupCount(const QString& group)
{
    if (group.isEmpty()) {
        return;
    }

    ++m_groupNameCache[group];
}

void InstanceList::decreaseGroupCount(const QString& group)
{
    if (group.isEmpty()) {
        return;
    }

    if (--m_groupNameCache[group] < 1) {
        m_groupNameCache.remove(group);
        m_collapsedGroups.remove(group);
    }
}

void InstanceList::saveGroupList()
{
    qDebug() << "Will save group list now.";
    if (!m_instancesProbed || !m_groupsLoaded) {
        qWarning() << "Cannot save groups until the instance list and groups have been read safely.";
        return;
    }

    QString groupFileName = QDir::current().filePath("instgroups.json");

    QMap<QString, QSet<QString>> reverseGroupMap;
    for (auto iter = m_instanceGroupIndex.begin(); iter != m_instanceGroupIndex.end(); iter++) {
        const QString& id = iter.key();
        const QString& group = iter.value();
        if (group.isEmpty()) {
            continue;
        }
        reverseGroupMap[group].insert(id);
    }

    QJsonObject toplevel;
    toplevel.insert("formatVersion", QJsonValue(QString("1")));
    QJsonObject groupsArr;
    for (auto iter = reverseGroupMap.begin(); iter != reverseGroupMap.end(); iter++) {
        auto list = iter.value();
        const auto& name = iter.key();
        QJsonObject groupObj;
        QJsonArray instanceArr;
        groupObj.insert("hidden", QJsonValue(m_collapsedGroups.contains(name)));
        for (const auto& item : list) {
            instanceArr.append(QJsonValue(item));
        }
        groupObj.insert("instances", instanceArr);
        groupsArr.insert(name, groupObj);
    }
    toplevel.insert("groups", groupsArr);
    // empty string represents ungrouped "group"
    if (m_collapsedGroups.contains("")) {
        QJsonObject ungrouped;
        ungrouped.insert("hidden", QJsonValue(true));
        toplevel.insert("ungrouped", ungrouped);
    }
    QJsonDocument doc(toplevel);
    auto res = FS::write(groupFileName, doc.toJson());
    if (!res) {
        qCritical() << "Failed to write instance group file :" << res.error();
        emit storageWarning(tr("Instance group changes could not be saved. Check folder access and available disk space."));
    } else {
        qDebug() << "Group list saved.";
    }
}

void InstanceList::loadGroupList()
{
    qDebug() << "Will load group list now.";

    QString groupFileName = QDir::current().filePath("instgroups.json");
    m_groupsLoaded = false;

    bool migratingLegacyGroups = false;

    // If there's no group file, try the legacy location.
    if (FS::isFileMissing(groupFileName)) {
        if (primaryDir().isEmpty()) return;
        QString legacyGroupFileName = FS::PathCombine(primaryDir(), "instgroups.json");
        if (FS::isFileMissing(legacyGroupFileName)) {
            m_instanceGroupIndex.clear();
            m_groupNameCache.clear();
            m_collapsedGroups.clear();
            m_groupsLoaded = true;
            return;
        }
        qInfo() << "Migrating instance groups from legacy location" << legacyGroupFileName;
        groupFileName = legacyGroupFileName;
        migratingLegacyGroups = true;
    }

    auto res = FS::read(groupFileName);
    if (!res) {
        qCritical() << "Failed to read instance group file :" << res.error();
        return;
    }
    const auto& jsonData = res.value();

    auto jsonDoc = Json::requireObject(jsonData);

    // if the json was bad, fail
    // if the root of the json wasn't an object, fail
    if (!jsonDoc) {
        qCritical() << QString("Failed to parse instance group file: %1").arg(jsonDoc.error()).toUtf8();
        return;
    }

    const auto& rootObj = jsonDoc.value();

    // Make sure the format version matches, otherwise fail.
    if (rootObj.value("formatVersion").toVariant().toInt() != g_GROUP_FILE_FORMAT_VERSION) {
        return;
    }

    // Get the groups. if it's not an object, fail
    if (!rootObj.value("groups").isObject()) {
        qWarning() << "Invalid group list JSON: 'groups' should be an object.";
        return;
    }

    QMap<InstanceId, GroupId> groupIndex;
    QSet<QString> collapsed;
    QJsonObject groupMapping = rootObj.value("groups").toObject();
    for (auto iter = groupMapping.begin(); iter != groupMapping.end(); iter++) {
        QString groupName = iter.key();
        if (groupName.isEmpty()) {
            qWarning() << "Redundant empty group found";
            return;
        }
        if (!iter.value().isObject()) {
            qWarning() << QString("Group '%1' in the group list should be an object").arg(groupName).toUtf8();
            return;
        }

        QJsonObject groupObj = iter.value().toObject();
        if (!groupObj.value("instances").isArray()) {
            qWarning() << QString("Group '%1' in the group list is invalid. It should contain an array called 'instances'.")
                              .arg(groupName)
                              .toUtf8();
            return;
        }

        if (groupObj.contains("hidden") && !groupObj.value("hidden").isBool()) return;
        auto hidden = groupObj.value("hidden").toBool(false);
        if (hidden) {
            collapsed.insert(groupName);
        }

        QJsonArray instancesArray = groupObj.value("instances").toArray();
        for (auto value : instancesArray) {
            if (!value.isString() || value.toString().isEmpty()) return;
            if (groupIndex.contains(value.toString())) return;
            groupIndex.insert(value.toString(), groupName);
        }
    }

    bool ungroupedHidden = false;
    if (rootObj.contains("ungrouped") && !rootObj.value("ungrouped").isObject()) return;
    if (rootObj.value("ungrouped").isObject()) {
        const auto ungrouped = rootObj.value("ungrouped").toObject();
        if (ungrouped.contains("hidden") && !ungrouped.value("hidden").isBool()) return;
        ungroupedHidden = rootObj.value("ungrouped").toObject().value("hidden").toBool(false);
    }
    if (ungroupedHidden) {
        // empty string represents ungrouped "group"
        collapsed.insert("");
    }
    m_instanceGroupIndex.swap(groupIndex);
    m_collapsedGroups.swap(collapsed);
    m_groupNameCache.clear();
    for (const auto& group : std::as_const(m_instanceGroupIndex)) increaseGroupCount(group);
    m_groupsLoaded = true;
    qDebug() << "Group list loaded.";

    if (migratingLegacyGroups) {
        saveGroupList();
    }
}

void InstanceList::instanceDirContentsChanged(const QString& path)
{
    Q_UNUSED(path);
    emit instancesChanged();
}

void InstanceList::on_InstFolderChanged([[maybe_unused]] const Setting& setting, [[maybe_unused]] const QVariant& value)
{
    QString instDir = m_globalSettings->get("InstanceDir").toString();
    QStringList additionalDirs = m_globalSettings->get("AdditionalInstanceDirs").toStringList();

    const auto newDirs = instanceDirectories(QStringList{instDir} + additionalDirs);

    if (newDirs != m_instDirs) {
        if (m_groupsLoaded) {
            saveGroupList();
        }
        for (const auto& dir : m_instDirs) {
            m_watcher->removePath(dir);
        }
        m_instDirs = newDirs;
        for (const auto& dir : m_instDirs) {
            if (QDir(dir).exists()) {
                m_watcher->addPath(dir);
            }
        }
        m_groupsLoaded = false;
        if (count()) {
            beginRemoveRows(QModelIndex(), 0, count() - 1);
            m_instances.clear();
            endRemoveRows();
        }
        emit instancesChanged();
    }
}

void InstanceList::on_GroupStateChanged(const QString& group, bool collapsed)
{
    qDebug() << "Group" << group << (collapsed ? "collapsed" : "expanded");
    if (collapsed) {
        m_collapsedGroups.insert(group);
    } else {
        m_collapsedGroups.remove(group);
    }
    saveGroupList();
}

namespace {

class InstanceStaging : public Task {
    Q_OBJECT
    const unsigned m_minBackoff = 1;
    const unsigned m_maxBackoff = 16;

   public:
    InstanceStaging(InstanceList* parent, InstanceTask* child, SettingsObject* settings)
        : m_parent(parent), m_backoff(m_minBackoff, m_maxBackoff)
    {
        m_stagingPath = parent->getStagedInstancePath(child->targetDir());

        m_child.reset(child);

        m_child->setStagingPath(m_stagingPath);
        m_child->setParentSettings(settings);

        connect(child, &Task::succeeded, this, &InstanceStaging::childSucceeded);
        connect(child, &Task::failed, this, &InstanceStaging::childFailed);
        connect(child, &Task::aborted, this, &InstanceStaging::childAborted);
        connect(child, &Task::abortStatusChanged, this, &InstanceStaging::setAbortable);
        connect(child, &Task::abortButtonTextChanged, this, &InstanceStaging::setAbortButtonText);
        connect(child, &Task::status, this, &InstanceStaging::setStatus);
        connect(child, &Task::details, this, &InstanceStaging::setDetails);
        connect(child, &Task::progress, this, &InstanceStaging::setProgress);
        connect(child, &Task::stepProgress, this, &InstanceStaging::propagateStepProgress);
        connect(&m_backoffTimer, &QTimer::timeout, this, &InstanceStaging::childSucceeded);
    }

    ~InstanceStaging() override = default;

    // FIXME/TODO: add ability to abort during instance commit retries
    bool abort() override
    {
        if (!canAbort()) {
            return false;
        }

        return m_child->abort();
    }
    bool canAbort() const override { return (m_child && m_child->canAbort()); }

   protected:
    void executeTask() override
    {
        if (m_stagingPath.isNull()) {
            emitFailed(tr("Could not create staging folder"));
            return;
        }

        m_child->start();
    }
    QStringList warnings() const override { return m_child->warnings(); }

   private slots:
    void childSucceeded()
    {
        const unsigned sleepTime = m_backoff();
        if (m_parent->commitStagedInstance(m_stagingPath, *m_child, m_child->group())) {
            m_backoffTimer.stop();
            emitSucceeded();
            return;
        }
        // we actually failed, retry?
        if (sleepTime == m_maxBackoff) {
            m_backoffTimer.stop();
            emitFailed(tr("Failed to commit instance, even after multiple retries. It is being blocked by something."));
            return;
        }
        qDebug() << "Failed to commit instance" << m_child->name() << "Initiating backoff:" << sleepTime;
        m_backoffTimer.start(static_cast<int>(sleepTime * 500));
    }
    void childFailed(const QString& reason)
    {
        m_backoffTimer.stop();
        FS::deletePath(m_stagingPath);
        emitFailed(reason);
    }

    void childAborted()
    {
        m_backoffTimer.stop();
        FS::deletePath(m_stagingPath);
        emitAborted();
    }

   private:
    InstanceList* m_parent;
    /*
     * WHY: the whole reason why this uses an exponential backoff retry scheme is antivirus on Windows.
     * Basically, it starts messing things up while the launcher is extracting/creating instances
     * and causes that horrible failure that is NTFS to lock files in place because they are open.
     */
    ExponentialSeries m_backoff;
    QString m_stagingPath;
    std::unique_ptr<InstanceTask> m_child;
    QTimer m_backoffTimer;
};
}  // namespace

Task* InstanceList::wrapInstanceTask(InstanceTask* task)
{
    return new InstanceStaging(this, task, m_globalSettings);
}

QString InstanceList::getStagedInstancePath(const QString& targetDir)
{
    QString root = primaryDir();
    if (!targetDir.isEmpty()) {
        if (!m_instDirs.contains(targetDir) || !QDir(targetDir).exists()) {
            qCritical() << "Requested instance directory" << targetDir << "is no longer configured or accessible on disk";
            return {};
        }
        root = targetDir;
    }
    if (root.isEmpty() || !QFileInfo(root).isDir()) return {};
    const QString tempRoot = FS::PathCombine(root, ".tmp");
    const QFileInfo staging(tempRoot);
    if (staging.isSymLink() || staging.isJunction()) return {};

    QString result;
    int tries = 0;

    do {
        if (++tries > 256) {
            return {};
        }

        const QString key = QUuid::createUuid().toString(QUuid::Id128).left(6);
        result = FS::PathCombine(tempRoot, key);
    } while (QFileInfo::exists(result));

    if (!QDir::current().mkpath(result)) {
        return {};
    }
#ifdef Q_OS_WIN32
    SetFileAttributesA(tempRoot.toStdString().c_str(), FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED);
#endif
    return result;
}

bool InstanceList::commitStagedInstance(const QString& path, const InstanceTask& instanceTask, QString groupName)
{
    if (groupName.isEmpty() && !groupName.isNull()) {
        groupName = QString();
    }

    QString instID;

    auto shouldOverride = instanceTask.shouldOverride();

    QString targetDir = instanceTask.targetDir();
    if (!targetDir.isEmpty() && !m_instDirs.contains(targetDir)) {
        qCritical() << "Target directory" << targetDir << "for instance is no longer configured or accessible";
        return false;
    }
    if (targetDir.isEmpty()) {
        targetDir = primaryDir();
    }

    if (targetDir.isEmpty() || !QFileInfo(targetDir).isDir()) return false;
    if (shouldOverride) {
        instID = instanceTask.originalInstanceID();
    } else {
        instID = FS::DirNameFromString(instanceTask.modifiedName(), m_instDirs);
    }

    Q_ASSERT(!instID.isEmpty());

    {
        WatchLock lock(m_watcher, targetDir);
        QString destination = FS::PathCombine(targetDir, instID);

        if (shouldOverride) {
            const auto root = QFileInfo(destination).canonicalFilePath();
            for (const auto& relative : instanceTask.postCommitRemovals()) {
                const auto file = QFileInfo(destination + '/' + relative);
                if (root.isEmpty() || relative.isEmpty() || QDir::isAbsolutePath(relative) || relative.contains('\\') ||
                    relative.contains(':') || relative.split('/').contains("..") || QDir::cleanPath(relative) != relative ||
                    file.isSymLink() || file.isJunction() ||
                    (file.exists() && (!file.isFile() || !file.canonicalFilePath().startsWith(root + '/'))) ||
                    QFileInfo::exists(path + '/' + relative)) {
                    qCritical() << "Invalid obsolete file in staged update:" << relative;
                    return false;
                }
            }
            if (!FS::overrideFolder(destination, path)) {
                qWarning() << "Failed to override" << path << "to" << destination;
                return false;
            }
            for (const auto& relative : instanceTask.postCommitRemovals()) {
                if (QFileInfo::exists(destination + '/' + relative) && !QFile::remove(destination + '/' + relative)) {
                    qWarning() << "Failed to remove obsolete pack file:" << relative;
                    return false;
                }
            }
        } else {
            if (!FS::move(path, destination)) {
                qWarning() << "Failed to move" << path << "to" << destination;
                return false;
            }

            m_instanceGroupIndex[instID] = groupName;
            increaseGroupCount(groupName);
            m_instanceRootDirMap[instID] = targetDir;
        }

        m_instanceSet.insert(instID);

        emit instancesChanged();
        emit instanceSelectRequest(instID);
    }

    saveGroupList();
    return true;
}

#include "InstanceList.moc"
