// SPDX-License-Identifier: GPL-3.0-only
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <filesystem>
#include "awake/web/AwakeCovers.h"

using namespace Awake::Web;

class AwakeCoversTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_folder;
    QString m_instance, m_game, m_cache;

    static void picture(const QString& path, QColor color, QSize size = {1920, 1080})
    {
        QImage image(size, QImage::Format_RGB32);
        image.fill(color);
        QVERIFY(image.save(path));
    }
    static QByteArray contents(const QString& path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    Covers::Cover cover(Covers& covers) { return covers.cover("pack", m_instance, [this] { return m_game; }); }
    // The bytes the page would receive, or nothing when the address is refused.
    static QByteArray load(Covers& covers, const QString& url)
    {
        std::optional<QByteArray> result;
        covers.fetch(QUrl(url).path(), [&](const QByteArray&, const QByteArray& bytes) { result = bytes; });
        [&] { QTRY_VERIFY_WITH_TIMEOUT(result, 10000); }();
        return result.value_or(QByteArray());
    }
    static bool shows(const QByteArray& bytes, QColor color)
    {
        const auto pixel = QImage::fromData(bytes).pixelColor(20, 20);
        return qAbs(pixel.red() - color.red()) < 12 && qAbs(pixel.green() - color.green()) < 12 && qAbs(pixel.blue() - color.blue()) < 12;
    }
    QFileInfoList cached() const { return QDir(m_cache).entryInfoList(QDir::Files); }

private slots:
    void init()
    {
        const auto root = m_folder.filePath(QString::fromUtf8("ชุด ม็อด ") + QTest::currentTestFunction());
        m_instance = root + "/instance";
        m_game = m_instance + "/minecraft";
        m_cache = root + "/cache";
        QVERIFY(QDir().mkpath(m_game + "/screenshots"));
    }

    void newestScreenshotIsUsedAndNeverChanged()
    {
        const auto older = m_game + "/screenshots/z.png", newer = m_game + "/screenshots/a.png";
        picture(older, Qt::red);
        picture(newer, Qt::blue);
        QFile file(older);
        QVERIFY(file.open(QIODevice::ReadWrite) && file.setFileTime(QDateTime::currentDateTime().addDays(-2), QFileDevice::FileModificationTime));
        file.close();
        const auto original = contents(newer);
        const auto modified = QFileInfo(newer).lastModified();
        Covers covers(m_cache);
        const auto shown = cover(covers);
        QVERIFY(!shown.custom);
        const auto bytes = load(covers, shown.url + "/320.webp");
        QCOMPARE(QImage::fromData(bytes).size(), QSize(320, 180));
        QVERIFY(shows(bytes, Qt::blue));
        QCOMPARE(contents(newer), original);
        QCOMPARE(QFileInfo(newer).lastModified(), modified);
        QCOMPARE(QDir(m_game + "/screenshots").entryList(QDir::Files).size(), 2);
        QCOMPARE(cached().size(), 1);
    }

    void damagedCacheAndDamagedScreenshotRecover()
    {
        picture(m_game + "/screenshots/good.png", Qt::green);
        { Covers covers(m_cache); load(covers, cover(covers).url + "/640.webp"); }
        QCOMPARE(cached().size(), 1);
        const auto file = cached().first().absoluteFilePath();
        const auto good = contents(file);
        QVERIFY(QFile::resize(file, good.size() / 2));
        {
            Covers covers(m_cache);
            QCOMPARE(load(covers, cover(covers).url + "/640.webp"), good);
        }
        QCOMPARE(contents(file), good);
        QFile broken(m_game + "/screenshots/newest.png");
        QVERIFY(broken.open(QIODevice::WriteOnly) && broken.write("not a picture"));
        broken.setFileTime(QDateTime::currentDateTime().addDays(1), QFileDevice::FileModificationTime);
        broken.close();
        Covers covers(m_cache);
        QVERIFY(shows(load(covers, cover(covers).url + "/640.webp"), Qt::green));
    }

    void changedArtworkGetsANewAddress()
    {
        picture(m_game + "/screenshots/shot.png", Qt::red);
        Covers covers(m_cache);
        const auto before = cover(covers).url;
        QCOMPARE(cover(covers).url, before);
        QVERIFY(shows(load(covers, before + "/320.webp"), Qt::red));
        picture(m_game + "/screenshots/shot.png", Qt::blue, {1920, 1088});
        covers.refresh("pack");
        const auto after = cover(covers).url;
        QVERIFY(after != before);
        QVERIFY(shows(load(covers, after + "/320.webp"), Qt::blue));
        QVERIFY(load(covers, before + "/320.webp").isEmpty());
    }

    void refreshRejectsAnInFlightThumbnail()
    {
        picture(m_game + "/screenshots/shot.png", Qt::red);
        Covers covers(m_cache);
        const auto before = QUrl(cover(covers).url + "/320.webp").path();
        std::optional<QByteArray> result;
        covers.fetch(before, [&](const QByteArray&, const QByteArray& bytes) { result = bytes; });
        covers.refresh("pack");
        QTRY_VERIFY_WITH_TIMEOUT(result.has_value(), 10000);
        QVERIFY(result->isEmpty());
        QVERIFY(shows(load(covers, cover(covers).url + "/320.webp"), Qt::red));
    }

    void redirectedCacheParentCannotModifySourceFiles()
    {
        picture(m_game + "/screenshots/shot.png", Qt::cyan);
        const auto elsewhere = m_folder.filePath("elsewhere");
        QVERIFY(QDir().mkpath(elsewhere + "/covers"));
        const auto original = elsewhere + "/covers/" + QString(40, 'a') + ".webp";
        picture(original, Qt::blue);
        const auto before = contents(original);
        std::error_code error;
        std::filesystem::create_directory_symlink(elsewhere.toStdWString(), m_cache.toStdWString(), error);
        if (error) QSKIP("This account may not create directory symlinks");
        Covers covers(m_cache + "/covers");
        QVERIFY(shows(load(covers, cover(covers).url + "/320.webp"), Qt::cyan));
        Covers::trim(m_cache + "/covers", 0);
        QCOMPARE(contents(original), before);
        QCOMPARE(QDir(elsewhere + "/covers").entryList(QDir::Files).size(), 1);
    }

    void aLinkedCopyNeverChangesTheOriginalCover()
    {
        const auto red = m_folder.filePath("red.png"), blue = m_folder.filePath("blue.png");
        picture(red, Qt::red, {640, 360});
        picture(blue, Qt::blue, {640, 360});
        QVERIFY(Covers::setCustom(m_instance, red));
        const auto original = m_instance + '/' + Covers::customFile;
        const auto before = contents(original);
        const auto copy = m_folder.filePath("copy");
        QVERIFY(QDir().mkpath(copy));
        std::error_code error;
        std::filesystem::create_symlink(original.toStdWString(), (copy + '/' + Covers::customFile).toStdWString(), error);
        if (error) QSKIP("This account may not create symbolic links");
        QVERIFY(Covers::setCustom(copy, blue));
        QCOMPARE(contents(original), before);
        QVERIFY(!QFileInfo(copy + '/' + Covers::customFile).isSymLink());
        QVERIFY(contents(copy + '/' + Covers::customFile) != before);
    }

    void chosenCoverIsACopyAndResetRemovesOnlyIt()
    {
        const auto chosen = m_folder.filePath("my picture.png");
        picture(chosen, Qt::magenta, {900, 1600});
        const auto original = contents(chosen);
        QVERIFY(Covers::setCustom(m_instance, chosen));
        QCOMPARE(contents(chosen), original);
        Covers covers(m_cache);
        QVERIFY(cover(covers).custom);
        QVERIFY(shows(load(covers, cover(covers).url + "/320.webp"), Qt::magenta));
        // An unusable file leaves the present cover alone.
        const auto stored = contents(m_instance + '/' + Covers::customFile);
        QFile text(m_folder.filePath("notes.png"));
        QVERIFY(text.open(QIODevice::WriteOnly) && text.write("words"));
        text.close();
        QVERIFY(!Covers::setCustom(m_instance, text.fileName()));
        QCOMPARE(contents(m_instance + '/' + Covers::customFile), stored);
        QVERIFY(Covers::reset(m_instance));
        QVERIFY(Covers::reset(m_instance));
        QCOMPARE(QDir(m_instance).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList{"minecraft"});
        QCOMPARE(contents(chosen), original);
    }

    void withoutArtworkALandscapeIsDrawn()
    {
        Covers covers(m_cache);
        const auto bytes = load(covers, cover(covers).url + "/640.webp");
        QCOMPARE(QImage::fromData(bytes).size(), QSize(640, 360));
        QCOMPARE(Covers::landscape("pack"), Covers::landscape("pack"));
        QVERIFY(Covers::landscape("pack") != Covers::landscape("other"));
        QVERIFY(cached().isEmpty());
        // A folder that is away for now must not be created.
        covers.cover("away", m_folder.filePath("away"), [this] { return m_folder.filePath("away/minecraft"); });
        load(covers, covers.cover("away", m_folder.filePath("away"), {}).url + "/320.webp");
        QVERIFY(!QFileInfo::exists(m_folder.filePath("away")));
    }

    void onlyKnownAddressesAreAnswered()
    {
        Covers covers(m_cache);
        const auto url = cover(covers).url;
        for (const auto& bad : {url, url + "/319.webp", url + "/320.png", url + "/../320.webp", url + "0/320.webp", QString("awake://ui/covers/%1-1/320.webp").arg(QString(32, 'a'))})
            QVERIFY2(load(covers, bad).isEmpty(), qPrintable(bad));
    }

    void equalRequestsShareOneAnswer()
    {
        picture(m_game + "/screenshots/shot.png", Qt::cyan);
        Covers covers(m_cache);
        const auto path = QUrl(cover(covers).url + "/1280.webp").path();
        QList<QByteArray> answers;
        for (int i = 0; i < 20; ++i) covers.fetch(path, [&](const QByteArray& mime, const QByteArray& bytes) { QCOMPARE(mime, QByteArray("image/webp")); answers.append(bytes); });
        QTRY_COMPARE_WITH_TIMEOUT(answers.size(), 20, 10000);
        // One shared buffer means the picture was made once.
        for (const auto& answer : answers) QCOMPARE(answer.constData(), answers.first().constData());
    }

    void trimmingRemovesTheOldestOfItsOwnFilesOnly()
    {
        QVERIFY(QDir().mkpath(m_cache + "/folder"));
        const auto put = [this](const QString& name, int age) {
            QFile file(m_cache + '/' + name);
            QVERIFY(file.open(QIODevice::WriteOnly) && file.write(QByteArray(1000, 'x')) && file.setFileTime(QDateTime::currentDateTime().addDays(-age), QFileDevice::FileModificationTime));
        };
        for (int i = 0; i < 5; ++i) put(QString(39, 'a') + QString::number(i) + ".webp", i);
        put("holiday.webp", 400);
        put("folder/keep.webp", 400);
        Covers::trim(m_cache, 3000);
        const auto left = QDir(m_cache).entryList(QDir::Files);
        QCOMPARE(left.size(), 4);
        QVERIFY(left.contains("holiday.webp") && left.contains(QString(39, 'a') + "2.webp") && !left.contains(QString(39, 'a') + "3.webp"));
        QVERIFY(QFileInfo::exists(m_cache + "/folder/keep.webp"));
    }

    void closingWithWorkQueuedIsSafe()
    {
        for (int i = 0; i < 12; ++i) picture(m_game + QString("/screenshots/%1.png").arg(i), QColor::fromHsv(i * 20, 200, 200));
        for (int round = 0; round < 5; ++round) {
            Covers covers(m_cache + QString::number(round));
            for (int i = 0; i < 12; ++i)
                covers.fetch(QUrl(covers.cover(QString::number(i), m_instance, [this] { return m_game; }).url + "/1280.webp").path(), [](const QByteArray&, const QByteArray&) {});
        }
    }
};

QTEST_GUILESS_MAIN(AwakeCoversTest)
#include "AwakeCovers_test.moc"
