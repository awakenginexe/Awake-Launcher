// SPDX-License-Identifier: GPL-3.0-only
#include "AwakeWebAssets.h"
#include "AwakeWebPolicy.h"
#include <QFile>
#include <QMimeDatabase>
#include <QUuid>

namespace Awake::Web {
const char Assets::contentSecurityPolicy[] =
    "default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' data:; font-src 'self'; connect-src 'none'; object-src 'none'; "
    "base-uri 'none'; form-action 'none'; frame-ancestors 'none'";

QString Assets::putImage(const QByteArray& png)
{
    if (png.isEmpty() || png.size() > 16 * 1024 * 1024)
        return {};
    const auto path = "/images/" + QUuid::createUuid().toString(QUuid::Id128) + ".png";
    m_images.insert(path, png);
    return "awake://ui" + path;
}

void Assets::removeImage(const QString& url) { m_images.remove(QUrl(url).path()); }

void Assets::fetch(const QUrl& url, const Reply& reply)
{
    if (!internalUrl(url)) return reply({}, {});
    const auto resource = resourcePath(url);
    if (resource.isEmpty()) {
        const auto image = m_images.value(url.path());
        return reply(image.isEmpty() ? QByteArray() : QByteArray("image/png"), image);
    }
    QFile file(resource);
    if (!file.open(QIODevice::ReadOnly)) return reply({}, {});
    auto mime = QMimeDatabase().mimeTypeForFile(resource, QMimeDatabase::MatchExtension).name().toUtf8();
    if (resource.endsWith(".js"))
        mime = "text/javascript";
    if (resource == ":/backgrounds/awake-minecraft")
        mime = "image/png";
    reply(mime, file.readAll());
}
}  // namespace Awake::Web
