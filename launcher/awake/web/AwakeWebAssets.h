// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QHash>
#include <QObject>
#include <QUrl>
#include <functional>

namespace Awake::Web {
// Everything the bundled page may load, whichever browser engine asks for it.
class Assets final : public QObject {
    Q_OBJECT
public:
    // An empty mime type means the resource does not exist.
    using Reply = std::function<void(const QByteArray& mime, const QByteArray& bytes)>;
    static const char contentSecurityPolicy[];
    using QObject::QObject;
    static QByteArray imageType(const QByteArray& bytes);
    // PNG or WebP
    QString putImage(const QByteArray& image);
    void removeImage(const QString& url);
    void fetch(const QUrl& url, const Reply& reply);
    // Answers "/covers/..."; it may reply later.
    void setCovers(std::function<void(const QString& path, const Reply& reply)> covers) { m_covers = std::move(covers); }
private:
    std::function<void(const QString&, const Reply&)> m_covers;
    QHash<QString, QByteArray> m_images;
};
}  // namespace Awake::Web
