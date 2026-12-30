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
    QString putImage(const QByteArray& png);
    void removeImage(const QString& url);
    void fetch(const QUrl& url, const Reply& reply);
private:
    QHash<QString, QByteArray> m_images;
};
}  // namespace Awake::Web
