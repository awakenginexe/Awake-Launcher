// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "FileSystem.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

namespace Awake {
inline QString installedDataPath(const QString& installDir, const QString& normalPath)
{
    QFile config(QDir(installDir).filePath("data-location.txt"));
    if (FS::isFileMissing(config.fileName())) return normalPath;
    const QFileInfo marker(config.fileName());
    if (marker.isSymLink() || marker.isJunction() || !marker.isFile()) return {};
    if (!config.open(QIODevice::ReadOnly) || config.size() > 65536) return {};
    QTextStream text(&config);
    const auto mode = text.readLine();
    if (config.error() != QFile::NoError || text.status() != QTextStream::Ok) return {};
    const auto second = text.atEnd() ? QString() : text.readLine();
    if (config.error() != QFile::NoError || text.status() != QTextStream::Ok) return {};
    if (!text.atEnd() && !text.readAll().trimmed().isEmpty()) return {};
    if (mode == "normal") return normalPath;
    if (mode != "compact" && mode != "custom") return {};
    const auto path = mode == "compact" ? QDir(installDir).filePath("AwakeLauncherData") : QDir::fromNativeSeparators(second);
    // Setup creates the chosen directory. A missing location on upgrade must not become a new empty profile.
    if (path.contains(QChar::Null) || !QDir::isAbsolutePath(path) || path.startsWith(':') || !QFileInfo(path).isDir()) return {};
    return QDir::cleanPath(path);
}
}
