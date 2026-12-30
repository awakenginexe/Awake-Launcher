// SPDX-License-Identifier: GPL-3.0-only
#include "AwakeCovers.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QImageReader>
#include <QPainter>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QThread>
#include <QTimer>
#include <QtEndian>
#include <algorithm>
#include <array>
#include "awake/InstanceArtwork.h"

namespace Awake::Web {
namespace {
// Part of every cache name; raise it when thumbnails should look different.
constexpr auto cacheVersion = "1";

QString digest(const QString& text) { return QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha1).toHex()); }

// The largest centered 16:9 part, never enlarged.
QImage crop(const QImage& image, int width)
{
    const auto part = QSize(16, 9).scaled(image.size(), Qt::KeepAspectRatio);
    const auto cropped = image.copy(QRect(QPoint((image.width() - part.width()) / 2, (image.height() - part.height()) / 2), part));
    return part.width() <= width ? cropped : cropped.scaled(width, width * 9 / 16, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

QImage readImage(const QString& path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    reader.setDecideFormatFromContent(true);
    const auto size = reader.size();
    if (!size.isValid() || qMax(size.width(), size.height()) > 16384 || qMin(size.width(), size.height()) < 16 || qint64(size.width()) * size.height() > 64'000'000) return {};
    return reader.read();
}

QByteArray encode(const QImage& image, int quality)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    // Some Linux systems lack Qt's WebP plugin; the page accepts either.
    if (!image.save(&buffer, "WEBP", quality)) image.save(&buffer, "PNG");
    return bytes;
}

// WebP states its own length, which exposes a file that was cut short.
bool intact(const QByteArray& webp)
{
    return webp.size() > 16 && webp.startsWith("RIFF") && webp.sliced(8, 4) == "WEBP" && qFromLittleEndian<quint32>(webp.constData() + 4) + 8 == quint32(webp.size());
}

bool safeCache(const QString& folder)
{
    const auto cleaned = QDir::cleanPath(folder);
    const QFileInfo cache(cleaned), parent(cache.absolutePath());
    return !folder.isEmpty() && !cache.isSymLink() && !cache.isJunction() && !parent.isSymLink() && !parent.isJunction();
}

QByteArray thumbnail(const QString& source, int width, const QString& cacheFolder)
{
    const QFileInfo info(source);
    if (!info.isFile()) return {};
    const auto name = digest(QString("%1|%2|%3|%4|%5").arg(cacheVersion, info.absoluteFilePath()).arg(info.lastModified().toMSecsSinceEpoch()).arg(info.size()).arg(width));
    QFile cached(cacheFolder + '/' + name + ".webp");
    const QFileInfo target(cached);
    const bool cacheable = safeCache(cacheFolder) && !target.isSymLink() && !target.isJunction();
    constexpr qint64 maxBytes = 8 * 1024 * 1024;
    const auto fileSize = target.size();
    if (cacheable && target.isFile() && fileSize > 16 && fileSize <= maxBytes && cached.open(QIODevice::ReadOnly)) {
        auto bytes = cached.read(fileSize);
        const bool eof = cached.atEnd();
        cached.close();
        if (eof && bytes.size() == fileSize && intact(bytes)) {
            bytes.squeeze();
            return bytes;
        }
    }
    const auto image = readImage(source);
    if (image.isNull()) return {};
    const auto bytes = encode(crop(image, width), 82);
    if (cacheable && intact(bytes) && QDir().mkpath(cacheFolder) && safeCache(cacheFolder) && !QFileInfo(cached).isSymLink() && !QFileInfo(cached).isJunction()) {
        QSaveFile file(cached.fileName());
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) qWarning() << "Cover cache write failed:" << file.errorString();
    }
    return bytes;
}

QByteArray render(const QString& id, const QString& instanceRoot, const QString& gameRoot, int width, const QString& cacheFolder)
{
    if (const auto bytes = thumbnail(instanceRoot + '/' + Covers::customFile, width, cacheFolder); !bytes.isEmpty()) return bytes;
    QList<std::pair<QDateTime, QString>> screenshots;
    for (const auto& path : Awake::screenshotFiles(gameRoot)) screenshots.append({QFileInfo(path).lastModified(), path});
    std::ranges::sort(screenshots, std::ranges::greater());
    // A damaged newest screenshot should not cost the instance its cover, nor a folder full of them a long search.
    for (const auto& [time, path] : screenshots.first(qMin<qsizetype>(3, screenshots.size())))
        if (const auto bytes = thumbnail(path, width, cacheFolder); !bytes.isEmpty()) return bytes;
    return encode(Covers::landscape(id).scaled(width, width * 9 / 16), 100);
}
}

Covers::Covers(const QString& cacheFolder, QObject* parent) : QObject(parent), m_cacheFolder(cacheFolder), m_recent(16 * 1024 * 1024)
{
    m_workers.setMaxThreadCount(qBound(1, QThread::idealThreadCount() / 4, 3));
    m_workers.setThreadPriority(QThread::LowPriority);
    m_trim.setSingleShot(true);
    m_trim.setInterval(30'000);
    connect(&m_trim, &QTimer::timeout, this, [this] { m_workers.start([folder = m_cacheFolder] { trim(folder); }, -1); });
    m_trim.start();
}

Covers::~Covers()
{
    m_stopping->store(true);
    m_workers.clear();
    m_workers.waitForDone();
}

Covers::Cover Covers::cover(const QString& id, const QString& instanceRoot, const std::function<QString()>& gameRoot)
{
    auto& entry = m_entries[id];
    if (entry.instanceRoot != instanceRoot) {
        entry = {digest(id).left(32), instanceRoot, gameRoot(), ++m_revision, QFileInfo(instanceRoot + '/' + customFile).isFile()};
        m_ids.insert(entry.key, id);
    }
    return {QString("awake://ui/covers/%1-%2").arg(entry.key).arg(entry.revision), entry.custom};
}

void Covers::fetch(const QString& path, const Assets::Reply& reply)
{
    static const QRegularExpression address("^/covers/([a-f0-9]{32})-([0-9]{1,9})/(320|640|1280)\\.webp$");
    const auto match = address.match(path);
    const auto id = m_ids.value(match.captured(1));
    const auto entry = m_entries.constFind(id);
    if (!match.hasMatch() || entry == m_entries.cend() || entry->revision != match.captured(2).toInt()) return reply({}, {});
    if (const auto* bytes = m_recent.object(path)) return reply(Assets::imageType(*bytes), *bytes);
    auto& waiting = m_waiting[path];
    waiting.append(reply);
    if (waiting.size() > 1) return;
    // The newest request goes first: while the player scrolls, that is what is on screen.
    m_workers.start([this, path, id, source = *entry, width = match.captured(3).toInt(), folder = m_cacheFolder, stopping = m_stopping] {
        if (stopping->load()) return;
        const auto bytes = render(id, source.instanceRoot, source.gameRoot, width, folder);
        QMetaObject::invokeMethod(this, [this, path, id, revision = source.revision, bytes] {
            if (!m_trim.isActive()) m_trim.start();
            const auto entry = m_entries.constFind(id);
            const bool current = entry != m_entries.cend() && entry->revision == revision;
            if (current && !bytes.isEmpty()) m_recent.insert(path, new QByteArray(bytes), bytes.size());
            for (const auto& answer : m_waiting.take(path)) {
                if (current) answer(Assets::imageType(bytes), bytes);
                else answer({}, {});
            }
        }, Qt::QueuedConnection);
    }, ++m_order);
}

bool Covers::setCustom(const QString& instanceRoot, const QString& imageFile)
{
    const auto image = readImage(imageFile);
    if (image.isNull() || !QFileInfo(instanceRoot).isDir()) return false;
    const auto bytes = encode(crop(image, 1920), 90);
    const auto path = instanceRoot + '/' + customFile;
    // A copy made with symbolic links shares the cover of the original, and QSaveFile would write through the link.
    if (bytes.isEmpty() || (QFileInfo(path).isSymLink() && !QFile::remove(path))) return false;
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

bool Covers::reset(const QString& instanceRoot)
{
    const auto file = instanceRoot + '/' + customFile;
    return !QFileInfo::exists(file) || QFile::remove(file);
}

void Covers::trim(const QString& cacheFolder, qint64 limit)
{
    if (!safeCache(cacheFolder)) return;
    static const QRegularExpression ours("^[0-9a-f]{40}\\.webp$");
    qint64 total = 0;
    for (const auto& file : QDir(cacheFolder).entryInfoList({"*.webp"}, QDir::Files | QDir::NoSymLinks, QDir::Time)) {
        if (!ours.match(file.fileName()).hasMatch()) continue;
        total += file.size();
        if (total > limit) QFile::remove(file.absoluteFilePath());
    }
}

QImage Covers::landscape(const QString& seed)
{
    struct Palette { QRgb top, bottom, far, middle, near, light; };
    static constexpr std::array palettes{
        Palette{0xff1d2b4a, 0xff6f8fb3, 0xff4b6484, 0xff33485c, 0xff1d2b33, 0xfff3e6c8},  // clear morning
        Palette{0xff2a2140, 0xffc77b5b, 0xff6d4a5c, 0xff43304a, 0xff221a2c, 0xffffd9a0},  // sunset
        Palette{0xff0d1424, 0xff27405a, 0xff22364a, 0xff182735, 0xff0d161e, 0xffdfe9f2},  // night
        Palette{0xff223a35, 0xff8fae8a, 0xff56796a, 0xff365648, 0xff1c3029, 0xfff1efcf},  // forest haze
        Palette{0xff3a2a24, 0xffd0a878, 0xff9a7350, 0xff6b4c38, 0xff38271f, 0xfffff0cf},  // desert
        Palette{0xff243447, 0xffb9cbd6, 0xff8ea5b5, 0xff64798a, 0xff3a4a58, 0xffffffff},  // snow
        Palette{0xff2b1416, 0xff8e3b2c, 0xff5b2523, 0xff3c1a1c, 0xff1e0e11, 0xffffa65a},  // embers
        Palette{0xff171a33, 0xff5d5b93, 0xff43426f, 0xff2d2d50, 0xff181830, 0xffd9d2ff},  // dusk
    };
    const auto hash = QCryptographicHash::hash(seed.toUtf8(), QCryptographicHash::Sha256);
    QRandomGenerator random(qFromLittleEndian<quint32>(hash.constData()));
    const auto& colors = palettes[random.bounded(int(palettes.size()))];
    constexpr int width = 160, height = 90, block = 2;
    QImage image(width, height, QImage::Format_RGB32);
    QPainter painter(&image);
    const auto mix = [](QRgb a, QRgb b, double part) {
        return QColor::fromRgbF(float(qRed(a) + (qRed(b) - qRed(a)) * part) / 255, float(qGreen(a) + (qGreen(b) - qGreen(a)) * part) / 255, float(qBlue(a) + (qBlue(b) - qBlue(a)) * part) / 255);
    };
    for (int y = 0; y < height; y += 6) painter.fillRect(0, y, width, 6, mix(colors.top, colors.bottom, double(y) / height));
    const int size = 8 + 2 * random.bounded(4), x = 2 * random.bounded(10, 65), y = 2 * random.bounded(4, 14);
    painter.fillRect(x, y, size, size, QColor(colors.light));
    for (int cloud = 0; cloud < 4; ++cloud) {
        auto shade = QColor(colors.light);
        shade.setAlpha(34);
        const int left = 2 * random.bounded(-6, 74), above = 2 * random.bounded(4, 20), length = 2 * random.bounded(8, 18);
        painter.fillRect(left, above, length, 4, shade);
        painter.fillRect(left + 4, above - 2, length / 2, 2, shade);
    }
    int layer = 0;
    for (const auto color : {colors.far, colors.middle, colors.near}) {
        const double base = 46 + 14 * layer, rise = 11 - 2.5 * layer;
        const double phase = random.generateDouble() * 6.28, detail = random.generateDouble() * 6.28, stretch = 0.03 + random.generateDouble() * 0.02;
        int untilTree = 6 + random.bounded(10);
        for (int column = 0; column < width; column += block) {
            const int ground = block * qRound((base - rise * std::sin(column * stretch + phase) - rise * 0.45 * std::sin(column * stretch * 2.7 + detail)) / block);
            painter.fillRect(column, ground, block, height - ground, QColor(color));
            painter.fillRect(column, ground, block, block, mix(color, colors.light, 0.16));
            if (layer == 0 || --untilTree > 0) continue;
            untilTree = 7 + random.bounded(12);
            const int tall = 2 * random.bounded(2, 4 + layer);
            const auto leaves = mix(color, layer == 1 ? colors.near : colors.top, 0.45);
            painter.fillRect(column, ground - tall, block, tall, mix(color, colors.top, 0.6));
            painter.fillRect(column - 4, ground - tall - 4, 10, 4, leaves);
            painter.fillRect(column - 2, ground - tall - 8, 6, 4, leaves);
        }
        ++layer;
    }
    return image;
}
}  // namespace Awake::Web
