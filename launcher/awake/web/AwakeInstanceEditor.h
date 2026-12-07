// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QVariantMap>
#include "tasks/Task.h"

class QAbstractItemModel;
class MinecraftInstance;
class ResourceFolderModel;
class LogModel;
namespace Awake::Web {
class Assets;
QString editorLogTail(LogModel* model, int limit);
class InstanceEditor final : public QObject {
    Q_OBJECT
public:
    explicit InstanceEditor(Assets* assets, QObject* parent = nullptr);
    QVariantMap details(const QString& instanceId, const QString& section);
    QVariantMap command(const QString& instanceId, const QString& command, const QVariant& payload);
signals:
    void changed(QString instanceId, QString section);
    void failed(QString detail);
    void modalChanged(bool active);
private:
    void observe(QAbstractItemModel* model, const QString& id, const QString& section);
    void changeGameVersion(const QString& instanceId, const QString& minecraft, const QString& loaderUid);
    QPointer<Assets> m_assets;
    QSet<QAbstractItemModel*> m_observed;
    Task::Ptr m_versionLoad;
    bool m_contentDialogActive = false;
    bool m_versionChange = false;
};
}
