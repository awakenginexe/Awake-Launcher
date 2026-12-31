// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QCache>
#include <QHash>
#include <QImage>
#include <QThreadPool>
#include <QTimer>
#include <atomic>
#include <memory>
#include "AwakeWebAssets.h"

namespace Awake::Web {
// Library covers: the image the player chose, else the newest screenshot, else a landscape drawn from the instance's id.
//
// Originals are only ever read. Thumbnails are made on a few background threads when the page asks for one, and kept in a
// bounded folder that holds nothing else, so clearing it costs only the time to make them again.
class Covers final : public QObject {
    Q_OBJECT
public:
    struct Cover {
        QString url;  // append "/320.webp", "/640.webp" or "/1280.webp"
        bool custom = false;
    };
    static constexpr qint64 maxCacheSize = 200 * 1024 * 1024;
    static constexpr auto customFile = "awake-cover.webp";

    explicit Covers(const QString& cacheFolder, QObject* parent = nullptr);
    ~Covers() override;
    // Cheap enough for every snapshot: an instance's folders are looked at only the first time and after refresh().
    Cover cover(const QString& id, const QString& instanceRoot, const std::function<QString()>& gameRoot);
    // The artwork may have changed, so the cover gets a new address.
    void refresh(const QString& id) { m_ids.remove(m_entries.take(id).key); }
    void fetch(const QString& path, const Assets::Reply& reply);

    // Stores a copy of the image in the instance folder; reset() removes only that copy.
    static bool setCustom(const QString& instanceRoot, const QString& imageFile);
    static bool reset(const QString& instanceRoot);
    static QImage landscape(const QString& seed);
    static void trim(const QString& cacheFolder, qint64 limit = maxCacheSize);

private:
    struct Entry {
        QString key, instanceRoot, gameRoot;
        int revision = 0;
        bool custom = false;
    };
    QString m_cacheFolder;
    QHash<QString, Entry> m_entries;
    QHash<QString, QString> m_ids;
    QHash<QString, QList<Assets::Reply>> m_waiting;
    QCache<QString, QByteArray> m_recent;
    std::shared_ptr<std::atomic_bool> m_stopping = std::make_shared<std::atomic_bool>(false);
    int m_order = 0, m_revision = 0;
    QTimer m_trim;
    QThreadPool m_workers;  // last, so that it is destroyed first
};
}  // namespace Awake::Web
