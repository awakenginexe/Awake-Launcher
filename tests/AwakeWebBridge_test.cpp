// SPDX-License-Identifier: GPL-3.0-only
#include <QBuffer>
#include <QLocalSocket>
#include <QElapsedTimer>
#include <QtEndian>
#include "awake/integration/Protocol.h"
#ifdef Q_OS_WIN
#include "awake/integration/DurableIO.h"
#include "awake/integration/InstanceDiscovery.h"
#include "awake/integration/InstanceAuthority.h"
#include "awake/integration/InstanceOperationScope.h"
#include "awake/integration/ProfileAccess.h"
#include "awake/integration/PhysicalInstanceLease.h"
#include "awake/integration/ManagerWorkspaceLink.h"
#endif
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QPushButton>
#include <QFontDatabase>
#include <QFontInfo>
#include <QRawFont>
#include <QTextLayout>
#include <QLabel>
#include <QCryptographicHash>
#include <QTimer>
#include <QThread>
#include <QComboBox>
#include <QPlainTextEdit>
#include <QGroupBox>
#include <QDialogButtonBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QTcpServer>
#include "archive/ArchiveWriter.h"
#include <QTcpSocket>
#include <memory>
#include "Application.h"
#include "InstanceList.h"
#include "awake/web/AwakeWebAssets.h"
#include "awake/web/AwakeSkinManager.h"
#include "awake/AwakeTheme.h"
#include "awake/DataLocation.h"
#include "awake/GpuSelection.h"
#include "awake/web/AwakeWebBridge.h"
#include "awake/web/AwakeWebTransport.h"
#include "awake/web/AwakePackCatalog.h"
#include "awake/web/AwakeModCatalog.h"
#include "minecraft/mod/tasks/GetModDependenciesTask.h"
#include "InstanceImportTask.h"
#include "awake/LocalInstanceImportTask.h"
#include "modplatform/atlauncher/ATLPackInstallTask.h"
#include "modplatform/ftb/FTBPackInstallTask.h"
#include "modplatform/import_ftb/PackInstallTask.h"
#include "modplatform/legacy_ftb/PackInstallTask.h"
#include "modplatform/technic/SingleZipPackInstallTask.h"
#include "modplatform/technic/SolderPackInstallTask.h"
#include "minecraft/MinecraftInstance.h"
#include "settings/SettingsObject.h"
#include "settings/INISettingsObject.h"
#include "translations/TranslationsModel.h"
#include "ui/MainWindow.h"
#include "ui/InstanceWindow.h"
#include "ui/widgets/PageContainer.h"
#include "minecraft/PackProfile.h"
#include "minecraft/Component.h"
#include "ui/widgets/JavaSettingsWidget.h"
#include "ui/dialogs/BlockedModsDialog.h"
#include <QStandardPaths>
#include <QTemporaryFile>
#include "ui/dialogs/AwakePopupDialog.h"
#include "java/RuntimeSelection.h"
#include "minecraft/launch/AutoInstallJava.h"
#include "launch/LaunchTask.h"
#include "launch/LogModel.h"
#include "awake/web/AwakeInstanceEditor.h"
#include "java/JavaUtils.h"
#include "SysInfo.h"
#include "FileSystem.h"
#include "java/download/ArchiveDownloadTask.h"
#include "net/HttpMetaCache.h"
#include "minecraft/auth/AccountList.h"
#include "minecraft/auth/Parsers.h"
#include <QScopeGuard>

#if defined(Q_OS_WIN) && !defined(Q_MOC_RUN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace Awake::Web;
#ifdef Q_OS_WIN
class IntegrationPlainEventProbe : public QObject {
   public:
    bool isolated = false;
    void customEvent(QEvent*) override { isolated = !Awake::Integration::InstanceOperationScope::current(); }
};
class IntegrationTaskEventProbe : public Task {
   public:
    QString identity;
    void executeTask() override { emitSucceeded(); }
    void customEvent(QEvent*) override
    {
        const auto lease = Awake::Integration::InstanceOperationScope::current();
        identity = lease ? lease->physicalId() : QString{};
    }
};
#endif
class AwakeWebBridgeTest : public QObject {
    Q_OBJECT
private slots:
#ifdef Q_OS_WIN
    void integrationNestedEventsDoNotBorrowUnrelatedOwnership()
    {
        using namespace Awake::Integration;
        QTemporaryDir temporary;
        const auto root = temporary.path() + "/instance";
        QVERIFY(QDir().mkdir(root)); QVERIFY(DurableIO::write(root + "/instance.cfg", "fixture"));
        const auto id = physicalIdentityV2(root);
        QVERIFY(InstanceAuthority::enroll(root, id, temporary.path() + "/leases", "event-scope-fixture", QUuid::createUuid().toString(QUuid::WithoutBraces)));
        auto lease = PhysicalInstanceLease::acquire(root, id, temporary.path() + "/leases"); QVERIFY(lease);
        InstanceOperationScope scope(lease);
        IntegrationPlainEventProbe plain;
        IntegrationTaskEventProbe task;
        QEvent event(QEvent::User);
        QCoreApplication::sendEvent(&plain, &event); QVERIFY(plain.isolated);
        QCOMPARE(InstanceOperationScope::current()->physicalId(), id);
        QCoreApplication::sendEvent(&task, &event); QCOMPARE(task.identity, id);
        QCOMPARE(InstanceOperationScope::current()->physicalId(), id);
    }
#endif
    void integrationReadOnlyDiscovery()
    {
        QCOMPARE(APPLICATION->dataRoot(), QDir::currentPath());
#ifndef Q_OS_WIN
        QSKIP("Experimental IPC is Windows-only.");
#endif
        using namespace Awake::Integration;
        QFile file(QDir::current().filePath("integration/v1/endpoint.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto endpoint = QJsonDocument::fromJson(file.readAll()).object();
        QLocalSocket socket;
        socket.connectToServer(endpoint["serverName"].toString());
        QVERIFY(socket.waitForConnected());
        const auto call = [&socket](const QString& method, const QJsonObject& params = QJsonObject{}) {
            socket.write(frame({{"protocol", version()}, {"requestId", "native"}, {"method", method}, {"params", params}}));
            QByteArray bytes;
            QElapsedTimer deadline; deadline.start();
            while (deadline.elapsed() < 5000) {
                QCoreApplication::processEvents(); bytes += socket.readAll();
                if (bytes.size() >= 4 && quint32(bytes.size() - 4) >= qFromBigEndian<quint32>(bytes.constData()))
                    return QJsonDocument::fromJson(bytes.mid(4)).object();
                QTest::qWait(1);
            }
            return QJsonObject{};
        };
        const auto greeting = call("hello", {{"versions", QJsonArray{version()}},
                              {"client", QJsonObject{{"name", "fixture"}, {"version", "dev"}}}});
        QVERIFY(greeting.contains("result"));
        const auto infoResponse = call("launcher.info");
        auto info = infoResponse["result"].toObject();
        QCOMPARE(info["dataRoot"].toString(), QFileInfo(QDir::currentPath()).canonicalFilePath());
        QVERIFY(!info["backgroundStartup"].toBool());
        QCOMPARE(info["launcherState"].toString(), QString("ready"));

        auto* fixture = APPLICATION->instances()->at(0);
        const auto modsRoot = fixture->modsRoot();
        QVERIFY(QDir().mkpath(modsRoot + "/.index"));
        const auto jarPath = modsRoot + "/integration-fixture.jar";
        const auto metadataPath = modsRoot + "/.index/integration-fixture.pw.toml";
        auto cleanup = qScopeGuard([&] { QFile::remove(jarPath); QFile::remove(metadataPath); });
        QFile jar(jarPath);
        QVERIFY(jar.open(QIODevice::WriteOnly)); jar.write("fixture"); jar.close();
        QFile metadata(metadataPath);
        QVERIFY(metadata.open(QIODevice::WriteOnly));
        metadata.write(R"(name="Indexed fixture"
filename="integration-fixture.jar"
side="both"
x-prismlauncher-version-number="1.0"
[download]
mode="url"
url="https://user:never-export-this@example.invalid/mod.jar"
hash-format="sha512"
hash="fixture-hash"
[update.modrinth]
mod-id="fixture-project"
version="fixture-version"
)");
        metadata.close();

        const auto listResponse = call("instances.list");
        const auto list = listResponse["result"].toObject();
        QCOMPARE(list["total"].toInt(), APPLICATION->instances()->count());
        QVERIFY(!list["instanceRevision"].toString().isEmpty());
        QVERIFY(!list["instances"].toArray().isEmpty());

        QString id;
        for (const auto& entry : list["instances"].toArray())
            if (entry.toObject()["instanceId"].toString() == fixture->id()) id = entry.toObject()["physicalId"].toString();
        QVERIFY(!id.isEmpty());
        const auto inventoryResponse = call("mods.list", {{"physicalId", id}});
        QVERIFY(inventoryResponse.contains("result"));
        bool indexed = false;
        for (const auto& item : inventoryResponse["result"].toObject()["items"].toArray()) {
            const auto row = item.toObject();
            if (row["fileName"].toString() != "integration-fixture.jar") continue;
            indexed = true;
            QCOMPARE(row["metadataState"].toString(), QString("indexed"));
            QCOMPARE(row["metadata"].toObject()["projectId"].toString(), QString("fixture-project"));
            QCOMPARE(row["metadata"].toObject()["versionId"].toString(), QString("fixture-version"));
        }
        QVERIFY(indexed);
        QVERIFY(!QJsonDocument(inventoryResponse).toJson().contains("never-export-this"));
        QFile schemaFile(QFINDTESTDATA("../docs/modpack-manager/requests.schema.json"));
        QVERIFY(schemaFile.open(QIODevice::ReadOnly));
        const auto definitions = QJsonDocument::fromJson(schemaFile.readAll()).object()["$defs"].toObject();
        const auto declaresFields = [&definitions](const QString& name, const QJsonObject& payload) {
            const auto definition = definitions[name].toObject();
            const auto properties = definition["properties"].toObject();
            for (auto it = payload.begin(); it != payload.end(); ++it)
                if (!properties.contains(it.key())) return false;
            for (const auto& required : definition["required"].toArray())
                if (!payload.contains(required.toString())) return false;
            return true;
        };
        QVERIFY(declaresFields("helloResult", greeting["result"].toObject()));
        QVERIFY(declaresFields("launcherInfoResult", info));
        QVERIFY(declaresFields("instanceListResult", list));
        QVERIFY(declaresFields("inventoryResult", inventoryResponse["result"].toObject()));
        for (const auto& entry : list["instances"].toArray())
            QVERIFY(declaresFields("instance", entry.toObject()));
        for (const auto& item : inventoryResponse["result"].toObject()["items"].toArray()) {
            QVERIFY(declaresFields("inventoryItem", item.toObject()));
            if (item.toObject()["metadataState"].toString() == "indexed")
                QVERIFY(declaresFields("indexedMetadata", item.toObject()["metadata"].toObject()));
        }
        const auto contractOutput = qEnvironmentVariable("AWAKE_INTEGRATION_CONTRACT_OUTPUT");
        if (!contractOutput.isEmpty()) {
            QFile capture(contractOutput);
            QVERIFY(capture.open(QIODevice::WriteOnly));
            const auto bytes = QJsonDocument(QJsonObject{{"hello", greeting}, {"info", infoResponse},
                {"instances", listResponse}, {"inventory", inventoryResponse}}).toJson();
            QCOMPARE(capture.write(bytes), bytes.size());
        }

        auto restoreRunning = qScopeGuard([fixture] { fixture->setRunning(false); });
        fixture->setRunning(true);
        const auto active = call("instances.list")["result"].toObject()["instances"].toArray();
        for (const auto& entry : active) {
            const auto row = entry.toObject();
            if (row["physicalId"].toString() != id) continue;
            QCOMPARE(row["nativeActivity"].toString(), QString("launch_active"));
            QCOMPARE(row["gameState"].toString(), QString("unknown"));
        }
        fixture->setRunning(false);
        QVERIFY(metadata.open(QIODevice::ReadOnly));
        auto invalidIndex = metadata.readAll();
        metadata.close();
        invalidIndex.replace("fixture-project", "");
        QVERIFY(metadata.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(metadata.write(invalidIndex), invalidIndex.size());
        metadata.close();
        const auto invalidInventory = call("mods.list", {{"physicalId", id}})["result"].toObject()["items"].toArray();
        for (const auto& item : invalidInventory) {
            const auto row = item.toObject();
            if (row["fileName"].toString() != "integration-fixture.jar") continue;
            QCOMPARE(row["metadataState"].toString(), QString("unindexed"));
            QVERIFY(row["metadata"].isNull());
        }

        QCOMPARE(call("mods.list", {{"physicalId", id}, {"path", "arbitrary"}})["error"].toObject()["code"].toString(),
                 QString("INVALID_REQUEST"));
        QCOMPARE(call("instances.list", {{"offset", 1}})["error"].toObject()["code"].toString(), QString("INVALID_REQUEST"));
        QCOMPARE(call("transactions.apply")["error"].toObject()["code"].toString(), QString("UNSUPPORTED_CAPABILITY"));
    }

    void editorConsoleTailIsBounded()
    {
        LogModel log;
        log.append(MessageLevel::Message, QString(100000, 'a'));
        log.append(MessageLevel::Message, "last line");
        QCOMPARE(editorLogTail(&log, 16), log.toPlainText().right(16));
        QCOMPARE(editorLogTail(&log, 200000), log.toPlainText());
        log.clear();
        QCOMPARE(editorLogTail(&log, 16), QString());
        log.setMaxLines(3);
        for (const auto* line : {"one", "two", "three", "four"}) log.append(MessageLevel::Message, line);
        QCOMPARE(editorLogTail(&log, 7), log.toPlainText().right(7));
        QCOMPARE(editorLogTail(&log, 0), QString());
    }
    void playtimeDoesNotCountPreparingOrCompletedSessionsTwice()
    {
        class TimedInstance : public MinecraftInstance {
        public:
            using MinecraftInstance::MinecraftInstance;
            void startedAt(const QDateTime& started) { m_timeStarted = started; }
        };
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        TimedInstance instance(APPLICATION->settings(), std::make_unique<INISettingsObject>(directory.filePath("instance.cfg")), directory.path());
        auto* settings = instance.settings();
        settings->set("OverrideGameTime", true);
        settings->set("RecordGameTime", true);
        settings->set("CountGameTime", false);
        settings->set("totalTimePlayed", 100);
        settings->set("lastTimePlayed", 20);
        instance.setRunning(true);
        QCOMPARE(instance.totalTimePlayed(), 100LL);
        QCOMPARE(instance.lastTimePlayed(), 20LL);
        instance.setMinecraftRunning(true);
        instance.startedAt(QDateTime::currentDateTime().addSecs(-10));
        QVERIFY(instance.lastTimePlayed() >= 10);
        instance.setMinecraftRunning(false);
        const auto session = settings->get("lastTimePlayed").toLongLong();
        const auto total = settings->get("totalTimePlayed").toLongLong();
        QVERIFY(session >= 10);
        QCOMPARE(total, 100 + session);
        QCOMPARE(instance.totalTimePlayed(), total);
        QCOMPARE(instance.lastTimePlayed(), session);
        instance.setMinecraftRunning(false);
        QCOMPARE(instance.totalTimePlayed(), total);
        instance.startedAt(QDateTime::currentDateTime().addSecs(10));
        QCOMPARE(instance.totalTimePlayed(), total);
        QCOMPARE(instance.lastTimePlayed(), 0LL);
        instance.setMinecraftRunning(false);
        QCOMPARE(instance.totalTimePlayed(), total);
        settings->set("RecordGameTime", false);
        instance.startedAt(QDateTime::currentDateTime().addSecs(-60));
        QCOMPARE(instance.totalTimePlayed(), total);
        instance.setMinecraftRunning(false);
        QCOMPARE(settings->get("totalTimePlayed").toLongLong(), total);
        instance.setRunning(false);
    }
    void playtimeRefreshStopsWhenInactiveOrNoInstancesAreRunning()
    {
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        auto* instance = APPLICATION->instances()->getInstanceById("one");
        QVERIFY(instance);
        const auto wasRunning = instance->isRunning();
        const auto restore = qScopeGuard([&] { instance->setRunning(wasRunning); });
        auto* timer = bridge.findChild<QTimer*>("awakePlaytimeTimer");
        QVERIFY(timer);
        QVERIFY(timer->isSingleShot());
        instance->setRunning(true);
        auto rows = bridge.snapshot().value("instances").toList();
        for (const auto& row : rows) {
            if (row.toMap().value("id").toString() == "one")
                QCOMPARE(row.toMap().value("lastTimePlayed").toLongLong(), instance->lastTimePlayed());
        }
        QVERIFY(timer->isActive());
        bridge.setActive(false);
        QVERIFY(!timer->isActive());
        bridge.setActive(true);
        QTRY_VERIFY(timer->isActive());
        instance->setRunning(false);
        bridge.snapshot();
        QVERIFY(!timer->isActive());
    }
    void pendingPinnedDependenciesAreDeduplicated()
    {
        auto* instance = dynamic_cast<MinecraftInstance*>(APPLICATION->instances()->getInstanceById("one"));
        QVERIFY(instance);
        instance->getPackProfile()->buildingFromScratch();
        instance->getPackProfile()->setComponentVersion("net.minecraft", "1.21.8", true);
        instance->getPackProfile()->setComponentVersion("net.fabricmc.fabric-loader", "0.16.14");
        auto makeSelection = [](QString project, QString requiredFile) {
            auto pack = std::make_shared<ModPlatform::IndexedPack>();
            pack->addonId = project;
            pack->provider = ModPlatform::ResourceProvider::MODRINTH;
            ModPlatform::IndexedVersion version;
            version.dependencies.append({{"shared-project"}, ModPlatform::DependencyType::REQUIRED, requiredFile});
            return std::make_shared<GetModDependenciesTask::PackDependency>(pack, version);
        };
        GetModDependenciesTask same(instance, instance->loaderModList(),
            {makeSelection("first", "shared-file"), makeSelection("second", "shared-file")}, false);
        QCOMPARE(same.getDependecies().size(), 1);
        GetModDependenciesTask conflicting(instance, instance->loaderModList(),
            {makeSelection("first", "shared-file"), makeSelection("second", "different-file")}, false);
        QCOMPARE(conflicting.getDependecies().size(), 2);
    }
    void pinnedDependenciesMatchProviderFileIds()
    {
        const ModPlatform::Dependency pinned{{"project"}, ModPlatform::DependencyType::REQUIRED, "file-2"};
        QVERIFY(GetModDependenciesTask::matchesDependencyVersion(pinned, "project", "file-2"));
        QVERIFY(!GetModDependenciesTask::matchesDependencyVersion(pinned, "project", "file-1"));
        QVERIFY(!GetModDependenciesTask::matchesDependencyVersion(pinned, "other", "file-2"));
        const ModPlatform::Dependency versionOnly{{""}, ModPlatform::DependencyType::REQUIRED, "file-2"};
        QVERIFY(GetModDependenciesTask::matchesDependencyVersion(versionOnly, "project", "file-2"));
        QVERIFY(!GetModDependenciesTask::matchesDependencyVersion(versionOnly, "project", "2.0.0"));
        const ModPlatform::Dependency projectOnly{{"project"}, ModPlatform::DependencyType::REQUIRED, {}};
        QVERIFY(GetModDependenciesTask::matchesDependencyVersion(projectOnly, "project", "file-1"));
        QVERIFY(!GetModDependenciesTask::matchesDependencyVersion(projectOnly, "other", "file-1"));
    }
    void modVersionValidationRejectsIncompatibleAndUnsafeDownloads()
    {
        ModPlatform::IndexedVersion version;
        version.fileId = "version-1";
        version.fileName = "fixture.jar";
        version.downloadUrl = "https://cdn.modrinth.com/data/fixture.jar";
        version.mcVersion = {"1.21.8"};
        version.loaders = ModPlatform::Fabric;
        QVERIFY(ModCatalog::safeVersion(version, "1.21.8", ModPlatform::Fabric));
        QVERIFY(!ModCatalog::safeVersion(version, "1.20.1", ModPlatform::Fabric));
        QVERIFY(!ModCatalog::safeVersion(version, "1.21.8", ModPlatform::Forge));
        QVERIFY(!ModCatalog::safeVersion(version, "1.21.8", ModPlatform::ModLoaderTypes(0)));
        for (const auto& filename : {"../escape.jar", "..\\escape.jar", "C:escape.jar", "fixture.jar:stream", "fixture.exe", "fixture.jar "}) {
            version.fileName = filename;
            QVERIFY(!ModCatalog::safeVersion(version, "1.21.8", ModPlatform::Fabric));
        }
        version.fileName = "fixture.jar";
        for (const auto& url : {"file:///C:/fixture.jar", "http://cdn.modrinth.com/fixture.jar", "https://user:pass@example.com/fixture.jar"}) {
            version.downloadUrl = url;
            QVERIFY(!ModCatalog::safeVersion(version, "1.21.8", ModPlatform::Fabric));
        }
    }
    void snapshotsDoNotRewriteComponentsOrRepeatTheInitialState()
    {
        auto* instance = APPLICATION->instances()->getInstanceById("one");
        QVERIFY(instance);
        auto* profile = instance->getPackProfile();
        QVERIFY(profile);
        QFile pack(instance->instanceRoot() + "/mmc-pack.json");
        QVERIFY(pack.open(QIODevice::ReadOnly));
        const auto before = pack.readAll();
        pack.close();
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{}; });
        QSignalSpy changes(&bridge, &Bridge::stateChanged);
        QVERIFY(!bridge.snapshot().value("instances").toList().isEmpty());
        bridge.frontendReady();
        bridge.setActive(true);
        QCoreApplication::processEvents();
        QCOMPARE(changes.count(), 0);
        profile->saveNow();
        QVERIFY(pack.open(QIODevice::ReadOnly));
        QCOMPARE(pack.readAll(), before);
        bridge.setActive(false);
        bridge.setActive(true);
        QTRY_COMPARE(changes.count(), 1);
    }

    void messageProtocolChecksEveryCall()
    {
        Assets assets;
        QStringList selected;
        Bridge bridge(&assets, [&](const QString& id) { selected << id; return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        QList<QJsonObject> sent;
        Transport transport(&bridge, [&](const QString& json) { sent << QJsonDocument::fromJson(json.toUtf8()).object(); });
        const auto receive = [&](const QJsonObject& message) {
            sent.clear();
            transport.receive(QJsonDocument(message).toJson());
            return sent.isEmpty() ? QJsonObject() : sent.first();
        };
        const auto call = [&](const QString& session, int id, const QString& method, const QJsonArray& args) {
            return receive({{"type", "call"}, {"session", session}, {"id", id}, {"method", method}, {"args", args}});
        };
        // Nothing works before the handshake, and an unknown protocol version is refused.
        QVERIFY(call("", 1, "selectInstance", {"one"}).isEmpty());
        emit bridge.modalChanged(true);
        QVERIFY(sent.isEmpty());
        QCOMPARE(receive({{"v", 99}, {"type", "hello"}}).value("code").toString(), QString("version"));
        const auto welcome = receive({{"v", Transport::version}, {"type", "hello"}, {"id", 4294967295.0}});
        QCOMPARE(welcome.value("id").toDouble(), 4294967295.0);
        const auto session = welcome.value("session").toString();
        QCOMPARE(session.size(), 32);
        QVERIFY(welcome.value("methods").toArray().contains("snapshot"));
        QVERIFY(!welcome.value("methods").toArray().contains("deleteLater"));
        // Every signal the page may subscribe to is forwarded by hand, so a new one must be added there too.
        QCOMPARE(welcome.value("signals").toArray(), (QJsonArray{"stateChanged", "modalChanged", "operationFailed", "ready",
            "catalogFinished", "modProgress", "editorChanged", "editorRequested", "accountsRequested"}));

        QCOMPARE(receive({{"type", "call"}, {"session", session}, {"id", 1.5}, {"method", "snapshot"}, {"args", QJsonArray{}}})
                     .value("code").toString(), QString("arguments"));
        auto reply = call(session, 1, "selectInstance", {"one"});
        QCOMPARE(reply.value("type").toString(), QString("result"));
        QCOMPARE(reply.value("id").toInt(), 1);
        QVERIFY(reply.value("value").toObject().contains("ok"));
        QCOMPARE(selected, QStringList{"one"});
        QCOMPARE(call(session, 1, "selectInstance", {"one"}).value("code").toString(), QString("duplicate"));
        QCOMPARE(selected.size(), 1);
        // Exact argument types and counts only, and only methods declared for the page.
        int id = 1;
        for (const auto& [method, args, code] : QList<std::tuple<QString, QJsonArray, QString>>{
                 {"selectInstance", {5}, "arguments"}, {"selectInstance", {QJsonValue::Null}, "arguments"}, {"selectInstance", {}, "method"},
                 {"selectInstance", {"one", "two"}, "method"}, {"setAutomaticUpdates", {"true"}, "arguments"},
                 {"searchPacks", {"r", "modrinth", "q", 1.5}, "arguments"}, {"searchPacks", {"r", "modrinth", "q", 1e12}, "arguments"},
                 {"deleteLater", {}, "method"}, {"setObjectName", {"x"}, "method"}, {"stateChanged", {QJsonObject()}, "method"}, {"scheduleState", {}, "method"}})
            QCOMPARE(call(session, ++id, method, args).value("code").toString(), code);
        QCOMPARE(selected.size(), 1);
        QCOMPARE(receive({{"type", "call"}, {"session", session}, {"id", ++id}, {"method", "snapshot"}, {"args", QJsonObject{}}})
                     .value("code").toString(), QString("arguments"));
        QVERIFY(call("another-session", ++id, "selectInstance", {"one"}).isEmpty());
        sent.clear();
        transport.receive(QString(Transport::maxMessageSize + 1, ' '));
        transport.receive("not json");
        QVERIFY(sent.isEmpty());

        // While paused, results and one-off events wait in order and only the newest state survives.
        transport.setPaused(true);
        emit bridge.stateChanged({{"n", 1}});
        emit bridge.operationFailed("a", "b");
        emit bridge.stateChanged({{"n", 2}});
        QVERIFY(sent.isEmpty());
        transport.setPaused(false);
        QCOMPARE(sent.size(), 2);
        QCOMPARE(sent.at(0).value("name").toString(), QString("operationFailed"));
        QCOMPARE(sent.at(1).value("args").toArray().at(0).toObject().value("n").toInt(), 2);
        QCOMPARE(sent.at(1).value("session").toString(), session);

        // A reloaded page gets a new session and the old one ends.
        const auto next = receive({{"v", Transport::version}, {"type", "hello"}}).value("session").toString();
        QVERIFY(next != session);
        QVERIFY(call(session, ++id, "selectInstance", {"one"}).isEmpty());
        QCOMPARE(call(next, 1, "selectInstance", {"one"}).value("type").toString(), QString("result"));
    }
    void modCatalogRequiresTrustedSelectionAndReview()
    {
        Assets assets;
        ModCatalog catalog(&assets);
        QSignalSpy completed(&catalog, &ModCatalog::finished);
        catalog.prepare("untrusted-selection", "one", {QVariantMap{{"provider", "modrinth"}, {"projectId", "invented"}, {"versionId", "invented"}}});
        QCOMPARE(completed.size(), 1);
        QCOMPARE(completed.first().first().toString(), QString("untrusted-selection"));
        QVERIFY(!completed.first().at(1).toMap().value("ok").toBool());
        QVERIFY(!catalog.busy());
        completed.clear();
        catalog.install("untrusted-review", "one", "invented-review");
        QCOMPARE(completed.size(), 1);
        QVERIFY(!completed.first().at(1).toMap().value("ok").toBool());
        QVERIFY(!catalog.busy());
        QVERIFY(!catalog.cancel("already-finished"));
        QVERIFY(!catalog.hasRequest("untrusted-review"));
    }
    void modCatalogRejectsRunningInstanceAndUnknownProvider()
    {
        Assets assets;
        ModCatalog catalog(&assets);
        QSignalSpy completed(&catalog, &ModCatalog::finished);
        auto* instance = APPLICATION->instances()->getInstanceById("one");
        QVERIFY(instance);
        instance->setRunning(true);
        const auto restore = qScopeGuard([instance] { instance->setRunning(false); });
        catalog.search("running-mods", "one", "modrinth", {}, {}, 0);
        QCOMPARE(completed.size(), 1);
        QVERIFY(!completed.first().at(1).toMap().value("ok").toBool());
        instance->setRunning(false);
        completed.clear();
        catalog.search("unknown-provider", "one", "invented", {}, {}, 0);
        QCOMPARE(completed.size(), 1);
        QVERIFY(!completed.first().at(1).toMap().value("ok").toBool());
    }
    void packDetailsRejectsInvalidRequests()
    {
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return false; }, [](const QString&, const QString&) { return QVariantMap{}; });
        QVERIFY(!bridge.packDetails("", "modrinth", "abc").value("ok").toBool());
        QVERIFY(!bridge.packDetails("req-1", "unknown", "abc").value("ok").toBool());
        QVERIFY(!bridge.packDetails("req-2", "modrinth", "").value("ok").toBool());
    }
    void installedDataLocationsPreservePortableAndCustomPaths()
    {
        QTemporaryDir install;
        const QString normal = "C:/Users/Fixture/AppData/Roaming/AwakeLauncher";
        QCOMPARE(Awake::installedDataPath(install.path(), normal), normal);
        const auto configure = [&](QString mode, QString path = {}) {
            QFile config(install.filePath("data-location.txt"));
            QVERIFY(config.open(QIODevice::WriteOnly));
            QTextStream text(&config);
            text.setEncoding(QStringConverter::Utf16LE);
            text.setGenerateByteOrderMark(true);
            text << mode << '\n' << path << '\n';
        };
        configure("compact");
        QVERIFY(Awake::installedDataPath(install.path(), normal).isEmpty());
        QVERIFY(QDir(install.path()).mkdir("AwakeLauncherData"));
        QCOMPARE(Awake::installedDataPath(install.path(), normal), install.filePath("AwakeLauncherData"));
        const auto custom = install.filePath("Minecraft Data/我的实例");
        configure("custom", QDir::toNativeSeparators(custom));
        QVERIFY(Awake::installedDataPath(install.path(), normal).isEmpty());
        QVERIFY(!QFileInfo::exists(custom));
        QVERIFY(QDir().mkpath(custom));
        QCOMPARE(Awake::installedDataPath(install.path(), normal), custom);
        configure("custom", install.filePath("data-location.txt"));
        QVERIFY(Awake::installedDataPath(install.path(), normal).isEmpty());
        configure("custom");
        QVERIFY(Awake::installedDataPath(install.path(), normal).isEmpty());
        configure("corrupt");
        QVERIFY(Awake::installedDataPath(install.path(), normal).isEmpty());
        configure("custom", "../relative");
        QVERIFY(Awake::installedDataPath(install.path(), normal).isEmpty());
        configure("normal");
        QCOMPARE(Awake::installedDataPath(install.path(), normal), normal);
        configure("compact", "ignored\nextra-line");
        QVERIFY(Awake::installedDataPath(install.path(), normal).isEmpty());
    }
    void profileRefreshKeepsCapeImagesOnlyForUnchangedUrls()
    {
        MinecraftProfile profile;
        profile.capes.insert("cape", Cape{"cape", "https://textures.minecraft.net/texture/old", "Pan", "cached-png"});
        QByteArray response = R"({"id":"0123456789abcdef0123456789abcdef","name":"Fixture","skins":[],"capes":[{"id":"cape","state":"ACTIVE","url":"http://textures.minecraft.net/texture/old","alias":"Pan"}]})";
        QVERIFY(Parsers::parseMinecraftProfile(response, profile));
        QCOMPARE(profile.capes["cape"].data, QByteArray("cached-png"));
        response.replace("texture/old", "texture/new");
        QVERIFY(Parsers::parseMinecraftProfile(response, profile));
        QVERIFY(profile.capes["cape"].data.isEmpty());
    }
    void skinsUseLocalImagesAndRejectUntrustedCommands()
    {
        auto accounts = APPLICATION->accounts();
        auto previous = accounts->defaultAccount();
        auto account = MinecraftAccount::createBlankMSA();
        account->accountData()->minecraftProfile.name = "Skin fixture";
        account->accountData()->minecraftProfile.id = "0123456789abcdef0123456789abcdef";
        account->accountData()->yggdrasilToken.token = "private-skin-test-token";
        account->accountData()->minecraftProfile.skin.variant = "SLIM";
        QImage skin(64, 64, QImage::Format_ARGB32);
        skin.fill(Qt::transparent);
        skin.setPixelColor(8, 8, Qt::red);
        QBuffer bytes(&account->accountData()->minecraftProfile.skin.data);
        QVERIFY(bytes.open(QIODevice::WriteOnly));
        QVERIFY(skin.save(&bytes, "PNG"));
        accounts->addAccount(account);
        accounts->setDefaultAccount(account);
        auto cleanup = qScopeGuard([&] {
            for (int i = 0; i < accounts->count(); ++i)
                if (accounts->at(i) == account) { accounts->removeAccount(accounts->index(i, 0)); break; }
            accounts->setDefaultAccount(previous);
        });
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        QVariantMap result;
        QVERIFY(QMetaObject::invokeMethod(&bridge, "skinState", Qt::DirectConnection,
            Q_RETURN_ARG(QVariantMap, result), Q_ARG(QString, account->internalId())));
        QVERIFY(result.value("ok").toBool());
        QCOMPARE(result.value("defaults").toList().size(), 18);
        QCOMPARE(result.value("minecraftDefault").toMap().value("id").toString(), QString("default/alex/SLIM"));
        account->accountData()->minecraftProfile.id = "ffffffff000000000000000000000000";
        QCOMPARE(bridge.skinState(account->internalId()).value("minecraftDefault").toMap().value("id").toString(), QString("default/zuri/CLASSIC"));
        account->accountData()->minecraftProfile.id = "0123456789abcdef0123456789abcdef";
        QCOMPARE(result.value("current").toMap().value("textureHash").toString().size(), 64);
        QVERIFY(result.value("current").toMap().value("textureUrl").toString().startsWith("awake://ui/images/"));
        const auto snapshot = bridge.snapshot();
        const auto exposed = QJsonDocument::fromVariant(snapshot).toJson();
        QVERIFY(!exposed.contains("private-skin-test-token"));
        bool foundHead = false;
        for (const auto& item : snapshot.value("accounts").toList())
            if (item.toMap().value("id") == account->internalId())
                foundHead = item.toMap().value("headUrl").toString().startsWith("awake://ui/images/");
        QVERIFY(foundHead);
        const QVariantMap payload{{"id", "../../secret.png"}, {"variant", "CLASSIC"}, {"capeId", ""}};
        QVERIFY(QMetaObject::invokeMethod(&bridge, "skinCommand", Qt::DirectConnection,
            Q_RETURN_ARG(QVariantMap, result), Q_ARG(QString, QString("skin-test")),
            Q_ARG(QString, account->internalId()), Q_ARG(QString, QString("apply")),
            Q_ARG(QVariantMap, payload)));
        QVERIFY(!result.value("ok").toBool());
        QVERIFY(!bridge.skinCommand("skin-lookup-test", account->internalId(), "lookup", {{"username", "../../private"}}).value("ok").toBool());
        QVERIFY(!bridge.skinCommand("skin-cape-test", account->internalId(), "apply", {{"id", "default/steve/CLASSIC"}, {"variant", "CLASSIC"}, {"capeId", "someone-elses-cape"}}).value("ok").toBool());
        QVERIFY(!bridge.skinCommand("skin-reset-cape-test", account->internalId(), "reset", {{"capeId", "someone-elses-cape"}}).value("ok").toBool());
        QTemporaryDir library;
        const auto original = account->accountData()->minecraftProfile.skin.data;
        const auto originalVariant = account->accountData()->minecraftProfile.skin.variant;
        account->accountData()->yggdrasilToken.token.clear();
        QString savedId;
        {
            Awake::Web::Skins skins(&assets, nullptr, library.path());
            skins.state(account->internalId());
            QSignalSpy finished(&skins, &Awake::Web::Skins::finished);
            QVERIFY(!skins.command("save-invalid", account->internalId(), "saveLocal", {{"id", "../../private"}, {"variant", "SLIM"}, {"name", "Local"}}).value("ok").toBool());
            QVERIFY(skins.command("save-local", account->internalId(), "saveLocal", {{"id", "current/" + account->internalId()}, {"variant", "CLASSIC"}, {"name", "My local skin 我的"}}).value("ok").toBool());
            QTRY_COMPARE(finished.count(), 1);
            const auto saved = finished.last().at(1).toMap().value("saved").toList();
            QCOMPARE(saved.size(), 1);
            savedId = saved.first().toMap().value("id").toString();
            QCOMPARE(saved.first().toMap().value("name").toString(), QString("My local skin 我的"));
            QCOMPARE(saved.first().toMap().value("variant").toString(), QString("CLASSIC"));
            QVERIFY(saved.first().toMap().value("textureUrl").toString().startsWith("awake://ui/images/"));
            QCOMPARE(account->accountData()->minecraftProfile.skin.data, original);
            QCOMPARE(account->accountData()->minecraftProfile.skin.variant, originalVariant);
        }
        Awake::Web::Skins reopened(&assets, nullptr, library.path());
        const auto restored = reopened.state("").value("saved").toList();
        QCOMPARE(restored.size(), 1);
        QCOMPARE(restored.first().toMap().value("id").toString(), savedId);
        QCOMPARE(restored.first().toMap().value("name").toString(), QString("My local skin 我的"));
        QVERIFY(!reopened.state("").value("editable").toBool());
    }
    void liveSkinLookup()
    {
        if (!qEnvironmentVariableIsSet("AWAKE_SKIN_LIVE")) QSKIP("Live public skin lookup was not requested");
        auto accounts = APPLICATION->accounts();
        auto account = MinecraftAccount::createOffline("Skin lookup fixture");
        accounts->addAccount(account);
        const auto proxy = APPLICATION->network()->proxy();
        APPLICATION->network()->setProxy(QNetworkProxy::NoProxy);
        auto cleanup = qScopeGuard([&] {
            APPLICATION->network()->setProxy(proxy);
            for (int i = 0; i < accounts->count(); ++i)
                if (accounts->at(i) == account) { accounts->removeAccount(accounts->index(i, 0)); break; }
        });
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        QSignalSpy finished(&bridge, &Bridge::catalogFinished);
        const auto result = bridge.skinCommand("live-skin-check", account->internalId(), "lookup", {{"username", "ChronogenEx"}});
        QVERIFY(result.value("ok").toBool());
        QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 90000);
        const auto response = finished.first().at(1).toMap();
        QVERIFY2(response.value("ok").toBool(), qPrintable(response.value("error").toString()));
        QVERIFY(response.value("preview").toMap().value("textureUrl").toString().startsWith("awake://ui/images/"));
        account->accountData()->minecraftProfile.capes.insert("public-pan-fixture", Cape{
            "public-pan-fixture", "https://textures.minecraft.net/texture/28de4a81688ad18b49e735a273e086c18f1e3966956123ccb574034c06f5d336", "Pan", {}});
        finished.clear();
        QVERIFY(bridge.skinCommand("live-cape-check", account->internalId(), "capes", {}).value("ok").toBool());
        QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 35000);
        const auto capeResponse = finished.first().at(1).toMap();
        QVERIFY2(capeResponse.value("ok").toBool(), qPrintable(capeResponse.value("error").toString()));
        QVERIFY(capeResponse.value("capes").toList().first().toMap().value("textureUrl").toString().startsWith("awake://ui/images/"));
    }
    void managerWorkspaceLinksUseTheOriginalDirectoryAndKeepItsMetadata()
    {
        using namespace Awake::Integration;
        QTemporaryDir profile; QVERIFY(profile.isValid());
        const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const auto root = profile.path() + "/workspaces/" + id;
        QVERIFY(createPrivateStorageDirectory(profile.path() + "/workspaces"));
        QVERIFY(createPrivateStorageDirectory(root));
        QVERIFY(createPrivateStorageDirectory(profile.path() + "/catalog"));
        const auto physical = physicalIdentityV2(root);
        QVERIFY(InstanceAuthority::enroll(root, physical, profile.path() + "/ownership", physicalIdentityV2(profile.path()), id));
        const QByteArray config("InstanceType=OneSix\nname=Manager link fixture\nuuid=" + id.toUtf8() + "\n");
        const QByteArray pack(R"({"formatVersion":1,"components":[{"uid":"net.minecraft","version":"1.20.1"},{"uid":"net.minecraftforge","version":"47.4.0"}]})");
        QVERIFY(DurableIO::write(root + "/instance.cfg", config));
        QVERIFY(DurableIO::write(root + "/mmc-pack.json", pack));
        auto* instances = APPLICATION->instances(); QString error;
        QVERIFY(!instances->linkManagerWorkspace(root, &error)); // creation not yet published
        QJsonObject body{{"format", 1}, {"workspaceId", id}, {"physicalId", physical}};
        auto digest = QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(body).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
        QVERIFY(DurableIO::write(profile.path() + "/catalog/" + id + ".json", QJsonDocument(QJsonObject{{"body", body}, {"sha256", digest}}).toJson()));
        QVERIFY2(instances->linkManagerWorkspace(root, &error), qPrintable(error));
        auto* instance = instances->getInstanceById(id); QVERIFY(instance);
        QCOMPARE(QFileInfo(instance->instanceRoot()).canonicalFilePath(), QFileInfo(root).canonicalFilePath());
        QVERIFY(instance->isManagerLinked()); QVERIFY(!instance->canEdit()); QVERIFY(!instance->canExport());
        instance->settings()->set("name", "Local launch preference");
        QVERIFY(instance->getPackProfile()->reload(Net::Mode::Offline));
        instance->saveNow();
        QCOMPARE(DurableIO::hash(root + "/instance.cfg"), QString::fromLatin1(QCryptographicHash::hash(config, QCryptographicHash::Sha256).toHex()));
        QCOMPARE(DurableIO::hash(root + "/mmc-pack.json"), QString::fromLatin1(QCryptographicHash::hash(pack, QCryptographicHash::Sha256).toHex()));
        QVERIFY(!instances->removeInstance(id, &error));
        auto lease = PhysicalInstanceLease::acquire(root, physical, profile.path() + "/ownership", &error);
        QVERIFY(lease);
        QVERIFY(!instances->linkManagerWorkspace(root, &error));
        QVERIFY(DurableIO::write(root + "/.awake-integration/recovery.json", "{}"));
        lease.reset();
        QVERIFY(!acquireManagerWorkspace(root, physical, &error));
        QVERIFY(DurableIO::remove(root + "/.awake-integration/recovery.json"));
        QVERIFY(instances->linkManagerWorkspace(root, &error));
        {
            auto launchLease = acquireManagerWorkspace(root, physical, &error); QVERIFY(launchLease);
            InstanceOperationScope scope(launchLease);
            instance->loaderModList();
            instance->coreModList();
            instance->nilModList();
        }
        QVERIFY2(acquireManagerWorkspace(root, physical, &error), qPrintable(error));
        InstanceList restarted(APPLICATION->settings(), instances->instanceDirs());
        restarted.loadList();
        QVERIFY(restarted.getInstanceById(id));
        QCOMPARE(restarted.getInstanceById(id)->instanceRoot(), instance->instanceRoot());
        InstanceList parentDiscovered(APPLICATION->settings(), {profile.path() + "/workspaces"});
        parentDiscovered.loadList();
        QVERIFY(parentDiscovered.getInstanceById(id));
        QVERIFY(parentDiscovered.getInstanceById(id)->isManagerLinked());
        QVERIFY(QFile::remove(QDir::current().filePath("manager-links/" + id + ".json")));
        instances->loadList();
    }
    void externallyOwnedInstancesAreNotLoadedForNativeMutation()
    {
        auto* instances = APPLICATION->instances();
        const QString id = "core-owned-fixture";
        const auto root = instances->primaryDir() + '/' + id;
        QVERIFY(QDir().mkpath(root + "/.awake-integration"));
        const QByteArray original("InstanceType=OneSix\nname=Owned fixture\n");
        QFile config(root + "/instance.cfg"); QVERIFY(config.open(QIODevice::WriteOnly)); config.write(original); config.close();
        QFile marker(root + "/.awake-integration/ownership.json"); QVERIFY(marker.open(QIODevice::WriteOnly)); marker.write("ownership fixture"); marker.close();
        instances->loadList();
        QVERIFY(!instances->getInstanceById(id));
        QVERIFY(config.open(QIODevice::ReadOnly)); QCOMPARE(config.readAll(), original); config.close();
        QVERIFY(QDir(root).removeRecursively());
    }
    void missingLocalOwnershipMarkerCannotRestoreNativeWriteAccess()
    {
        auto* instances = APPLICATION->instances();
        QTemporaryDir fixture(instances->primaryDir() + "/lost-ownership-XXXXXX"); QVERIFY(fixture.isValid());
        const auto root = fixture.path(), id = QFileInfo(root).fileName();
        QFile config(root + "/instance.cfg"); QVERIFY(config.open(QIODevice::WriteOnly)); config.write("InstanceType=OneSix\nname=Owned fixture\n"); config.close();
        QVERIFY(Awake::Integration::InstanceAuthority::enroll(root, Awake::Integration::physicalIdentityV2(root), root + "/registry", "native-guard-fixture", QUuid::createUuid().toString(QUuid::WithoutBraces)));
        QVERIFY(Awake::Integration::DurableIO::remove(root + "/.awake-integration/ownership.json"));
        QVERIFY(QDir().rmdir(root + "/.awake-integration"));
        instances->loadList();
        QVERIFY(!instances->getInstanceById(id));
    }
    void sharedStorageIsCheckedOncePerListWithoutChangingPerInstanceVerdicts()
    {
        namespace Authority = Awake::Integration::InstanceAuthority;
        auto* instances = APPLICATION->instances();
        QTemporaryDir plain(instances->primaryDir() + "/scoped-plain-XXXXXX"), owned(instances->primaryDir() + "/scoped-owned-XXXXXX");
        QVERIFY(plain.isValid() && owned.isValid());
        for (const auto& root : {plain.path(), owned.path()}) {
            QFile config(root + "/instance.cfg"); QVERIFY(config.open(QIODevice::WriteOnly)); config.write("InstanceType=OneSix\nname=Scoped fixture\n"); config.close();
        }
        const auto ownedRoot = owned.path(), physical = Awake::Integration::physicalIdentityV2(ownedRoot), registration = QUuid::createUuid().toString(QUuid::WithoutBraces);
        QVERIFY(Authority::enroll(ownedRoot, physical, ownedRoot + "/registry", "scope-fixture", registration));
        QVERIFY(Awake::Integration::DurableIO::remove(ownedRoot + "/.awake-integration/ownership.json"));
        QVERIFY(QDir().rmdir(ownedRoot + "/.awake-integration"));
        const auto verdicts = [&] { QVERIFY(!Authority::blocksNativeLoad(plain.path())); QVERIFY(Authority::blocksNativeLoad(ownedRoot)); };
        verdicts();
        {
            const Authority::NativeLoadScope outer;
            verdicts();
            { const Authority::NativeLoadScope inner; verdicts(); }
            verdicts();
        }
        verdicts();
        instances->loadList();
        QVERIFY(instances->getInstanceById(QFileInfo(plain.path()).fileName()));
        QVERIFY(!instances->getInstanceById(QFileInfo(ownedRoot).fileName()));
        QVERIFY(Authority::unenroll(ownedRoot, physical, registration));
    }
    void deletingInstanceReturnsToTheEventLoopAndPublishesStatus()
    {
        auto* instances = APPLICATION->instances();
        QTemporaryDir recycleProbe(instances->primaryDir() + "/recycle-probe-XXXXXX");
        QVERIFY(recycleProbe.isValid());
        QString recycledProbe;
        if (!FS::trash(recycleProbe.path(), &recycledProbe) && !FS::moveToLocalTrash(recycleProbe.path(), &recycledProbe))
            QSKIP("Instance recycling and local trash are unavailable on this volume.");
        QVERIFY(QFile(recycledProbe).rename(recycleProbe.path()));
        const QString id = "async-delete-fixture";
        const auto path = instances->primaryDir() + "/" + id;
        QVERIFY(QDir().mkpath(path));
        QFile config(path + "/instance.cfg");
        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write("InstanceType=OneSix\nname=Async delete fixture\niconKey=grass\n");
        config.close();
        QFile pack(path + "/mmc-pack.json");
        QVERIFY(pack.open(QIODevice::WriteOnly));
        pack.write(R"({"formatVersion":1,"components":[{"uid":"net.minecraft","version":"1.21.8","important":true},{"uid":"net.fabricmc.fabric-loader","version":"0.16.14"}]})");
        pack.close();
        instances->loadList();
        QVERIFY(instances->getInstanceById(id));
        instances->setInstanceGroup(id, "Deletion fixture group");
        QPointer<InstanceWindow> editor = new InstanceWindow(instances->getInstanceById(id));
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        auto* window = APPLICATION->showMainWindow();
        QVERIFY(window);
        QVERIFY(QMetaObject::invokeMethod(window, "instanceSelectRequest", Qt::DirectConnection, Q_ARG(QString, id)));
        QTimer confirmation;
        confirmation.setInterval(10);
        connect(&confirmation, &QTimer::timeout, this, [] {
            if (auto* dialog = QApplication::activeModalWidget(); dialog && dialog->objectName() == "awakeDeleteConfirmation")
                if (auto* button = dialog->findChild<QPushButton*>("deleteInstance")) button->click();
        });
        confirmation.start();
        QVERIFY(QMetaObject::invokeMethod(window, "on_actionDeleteInstance_triggered", Qt::DirectConnection));
        confirmation.stop();
        const auto deletion = bridge.snapshot().value("deletion").toMap();
        QVERIFY2(deletion.value("active").toBool(), "Deletion must remain asynchronous after confirmation returns");
        QCOMPARE(deletion.value("id").toString(), id);
        QCOMPARE(deletion.value("name").toString(), QString("Async delete fixture"));
        QVERIFY(instances->getInstanceById(id));
        QVERIFY(!instances->getInstanceById(id)->canLaunch());
        QVERIFY(editor);
        QVERIFY(!editor->saveAll());
        instances->getInstanceById(id)->settings()->set("notes", "Never flush to the removed root");
        bool eventLoopRan = false;
        QTimer::singleShot(0, this, [&] { eventLoopRan = true; });
        QTRY_VERIFY_WITH_TIMEOUT(!bridge.snapshot().value("deletion").toMap().value("active").toBool(), 15000);
        QVERIFY(eventLoopRan);
        QVERIFY(!QFileInfo::exists(path));
        QVERIFY(!instances->getInstanceById(id));
        QTRY_VERIFY(editor.isNull());
        QVERIFY(!QFileInfo::exists(path));
        if (instances->trashedSomething()) QVERIFY(instances->undoTrashInstance());
        QVERIFY(QDir(path).removeRecursively());
        instances->loadList();
    }
    void failedDeletionPreservesTheInstanceGroupAndReportsTheError()
    {
#ifdef Q_OS_WIN
        auto* instances = APPLICATION->instances();
        const QString id = "locked-delete-fixture";
        const auto path = instances->primaryDir() + "/" + id;
        QVERIFY(QDir().mkpath(path));
        QFile config(path + "/instance.cfg");
        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write("InstanceType=OneSix\nname=Locked delete fixture\niconKey=grass\n");
        config.close();
        QFile pack(path + "/mmc-pack.json");
        QVERIFY(pack.open(QIODevice::WriteOnly));
        pack.write(R"({"formatVersion":1,"components":[{"uid":"net.minecraft","version":"1.21.8","important":true},{"uid":"net.fabricmc.fabric-loader","version":"0.16.14"}]})");
        pack.close();
        const auto world = path + "/.minecraft/saves/Keep World";
        QVERIFY(QDir().mkpath(world));
        const QByteArray lockedContent("Locked world fixture data");
        const QByteArray preservedContent("World fixture data to preserve");
        QFile lockedPayload(world + "/z-locked-level.dat");
        QVERIFY(lockedPayload.open(QIODevice::WriteOnly));
        lockedPayload.write(lockedContent);
        lockedPayload.close();
        QFile preservedPayload(world + "/a-preserved-region.dat");
        QVERIFY(preservedPayload.open(QIODevice::WriteOnly));
        preservedPayload.write(preservedContent);
        preservedPayload.close();
        instances->loadList();
        auto* instance = instances->getInstanceById(id);
        QVERIFY(instance);
        instances->setInstanceGroup(id, "Keep this group");
        instance->setRunning(true);
        QString error;
        QVERIFY(!instances->removeInstance(id, &error));
        QVERIFY(!error.isEmpty());
        instance->setRunning(false);
        QPointer<InstanceWindow> editor = new InstanceWindow(instance);
        auto* pages = editor->findChild<PageContainer*>();
        QVERIFY(pages);
        QVERIFY(pages->isEnabled());
        QVERIFY(config.open(QIODevice::ReadOnly));
        const auto originalConfig = config.readAll();
        config.close();
        const auto previousSelection = APPLICATION->settings()->get("SelectedInstance");
        APPLICATION->settings()->set("SelectedInstance", id);
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        QSignalSpy failures(&bridge, &Bridge::operationFailed);
        const auto nativePath = QDir::toNativeSeparators(world + "/z-locked-level.dat").toStdWString();
        const HANDLE handle = CreateFileW(nativePath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        QVERIFY(handle != INVALID_HANDLE_VALUE);
        auto closeHandle = [](void* value) { CloseHandle(value); };
        std::unique_ptr<void, decltype(closeHandle)> locked(handle, closeHandle);
        QVERIFY(instances->removeInstance(id, &error));
        QVERIFY(pack.open(QIODevice::ReadOnly));
        const auto originalPack = pack.readAll();
        pack.close();
        QVERIFY(!pages->isEnabled());
        QVERIFY(!editor->saveAll());
        QVERIFY(!pages->saveAll());
        QVERIFY(!pages->prepareToClose());
        QVERIFY(!editor->requestClose());
        QCloseEvent closeEvent;
        QApplication::sendEvent(editor, &closeEvent);
        QVERIFY(!closeEvent.isAccepted());
        instance->settings()->set("notes", "Deferred while deleting");
        QVERIFY(config.open(QIODevice::ReadOnly));
        QCOMPARE(config.readAll(), originalConfig);
        config.close();
        auto component = instance->getPackProfile()->getComponent("net.minecraft");
        QVERIFY(component);
        component->m_version = "1.21.9";
        instance->getPackProfile()->buildingFromScratch();
        instance->getPackProfile()->saveNow();
        QVERIFY(pack.open(QIODevice::ReadOnly));
        QCOMPARE(pack.readAll(), originalPack);
        pack.close();
        QVERIFY(!instances->removeInstance(id, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!bridge.launchInstance(id).value("ok").toBool());
        failures.clear();
        QTRY_VERIFY_WITH_TIMEOUT(!instances->isRemoving(), 15000);
        QVERIFY(QFileInfo::exists(path + "/instance.cfg"));
        QVERIFY(config.open(QIODevice::ReadOnly));
        QVERIFY(config.readAll().contains("InstanceType=OneSix"));
        config.close();
        QVERIFY(lockedPayload.open(QIODevice::ReadOnly));
        QCOMPARE(lockedPayload.readAll(), lockedContent);
        lockedPayload.close();
        QVERIFY(preservedPayload.open(QIODevice::ReadOnly));
        QCOMPARE(preservedPayload.readAll(), preservedContent);
        preservedPayload.close();
        QVERIFY(instances->getInstanceById(id));
        QVERIFY(!instances->getInstanceById(id)->isDeleting());
        QVERIFY(editor);
        QVERIFY(pages->isEnabled());
        QVERIFY(QFileInfo::exists(path + "/mmc-pack.json"));
        QVERIFY(pack.open(QIODevice::ReadOnly));
        QVERIFY(pack.readAll().contains("1.21.9"));
        pack.close();
        QVERIFY(config.open(QIODevice::ReadOnly));
        QVERIFY(config.readAll().contains("Deferred while deleting"));
        config.close();
        instance->settings()->set("notes", "Settings save recovered");
        QVERIFY(config.open(QIODevice::ReadOnly));
        QVERIFY(config.readAll().contains("Settings save recovered"));
        config.close();
        QCOMPARE(instances->getInstanceGroup(id), QString("Keep this group"));
        QCOMPARE(APPLICATION->settings()->get("SelectedInstance").toString(), id);
        QCOMPARE(failures.count(), 1);
        QCOMPARE(failures.first().first().toString(), QString("delete"));
        QVERIFY(!failures.first().at(1).toString().isEmpty());
        locked.reset();
        editor->close();
        QTRY_VERIFY(editor.isNull());
        APPLICATION->settings()->set("SelectedInstance", previousSelection);
        QVERIFY(QDir(path).removeRecursively());
        instances->loadList();
#else
        QSKIP("Windows file-sharing lock regression");
#endif
    }
    void gpuChoiceIsSavedOnceAndCancelDoesNotChangeIt() {
        auto* config = APPLICATION->settings();
        const auto previousMode = config->get("AwakeGpuPreference");
        const auto previousSeen = config->get("AwakeGpuChoiceSeen");
        const QVariantMap hardware{{"supported", true}, {"devices", QVariantList{QVariantMap{{"name", "GPU one fixture"}}, QVariantMap{{"name", "GPU two fixture"}}}}};
        config->set("AwakeGpuChoiceSeen", false);
        QTimer cancel;
        cancel.setInterval(20);
        connect(&cancel, &QTimer::timeout, this, [] {
            if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) dialog->reject();
        });
        cancel.start();
        QVERIFY(!Awake::Gpu::confirmBeforeLaunch(nullptr, hardware));
        cancel.stop();
        QVERIFY(!config->get("AwakeGpuChoiceSeen").toBool());
        QCOMPARE(config->get("AwakeGpuPreference"), previousMode);
        QTimer accept;
        accept.setInterval(20);
        connect(&accept, &QTimer::timeout, this, [] {
            if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
                auto* choice = dialog->findChild<QComboBox*>("gpuPreferenceChoice");
                if (!choice) return;
                choice->setCurrentIndex(choice->findData("highPerformance"));
                dialog->accept();
            }
        });
        accept.start();
        QVERIFY(Awake::Gpu::confirmBeforeLaunch(nullptr, hardware));
        accept.stop();
        QVERIFY(config->get("AwakeGpuChoiceSeen").toBool());
        QCOMPARE(config->get("AwakeGpuPreference").toString(), QString("highPerformance"));
        QVERIFY(Awake::Gpu::confirmBeforeLaunch(nullptr, hardware));
        config->set("AwakeGpuPreference", previousMode);
        config->set("AwakeGpuChoiceSeen", previousSeen);
    }
    void gpuPreferenceTargetsTheResolvedJavaExecutable() {
#ifdef Q_OS_WIN
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QFile java(directory.filePath("javaw.exe"));
        QVERIFY(java.open(QIODevice::WriteOnly));
        java.close();
        const auto valueName = QDir::toNativeSeparators(QFileInfo(java).canonicalFilePath()).toStdWString();
        HKEY key = nullptr;
        QCOMPARE(RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\DirectX\\UserGpuPreferences", 0, nullptr, 0, KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr, &key, nullptr), LSTATUS(ERROR_SUCCESS));
        const std::wstring previous = L"AutoHDREnable=1;";
        QCOMPARE(RegSetValueExW(key, valueName.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE*>(previous.c_str()), static_cast<DWORD>((previous.size() + 1) * sizeof(wchar_t))), LSTATUS(ERROR_SUCCESS));
        auto* config = APPLICATION->settings();
        const auto previousMode = config->get("AwakeGpuPreference");
        const auto previousSeen = config->get("AwakeGpuChoiceSeen");
        config->set("AwakeGpuChoiceSeen", true);
        QString error;
        for (const auto& mode : {QString("highPerformance"), QString("powerSaving"), QString("automatic")}) {
            config->set("AwakeGpuPreference", mode);
            QVERIFY2(Awake::Gpu::applyBeforeJava(java.fileName(), error), qPrintable(error));
            wchar_t buffer[256]{};
            DWORD size = sizeof(buffer);
            QCOMPARE(RegQueryValueExW(key, valueName.c_str(), nullptr, nullptr, reinterpret_cast<BYTE*>(buffer), &size), LSTATUS(ERROR_SUCCESS));
            QCOMPARE(QString::fromWCharArray(buffer), Awake::Gpu::preferenceValue("AutoHDREnable=1;", mode));
        }
        RegDeleteValueW(key, valueName.c_str());
        RegCloseKey(key);
        config->set("AwakeGpuPreference", previousMode);
        config->set("AwakeGpuChoiceSeen", previousSeen);
#endif
    }
    void deletingInstancesRejectJavaChanges()
    {
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        auto* instance = APPLICATION->instances()->getInstanceById("one");
        const auto previous = instance->settings()->get("AwakeJavaProfile");
        instance->setDeleting(true);
        QVERIFY(!bridge.setJavaProfile("one", "oracle").value("ok").toBool());
        QVERIFY(!bridge.browseJava("delete-guard", "one").value("ok").toBool());
        QCOMPARE(instance->settings()->get("AwakeJavaProfile"), previous);
        instance->setDeleting(false);
    }
    void gpuDiscoveryRunsOffUiThreadAndIsReused()
    {
        Assets assets;
        std::atomic_int detections{0};
        std::atomic_bool release{false};
        auto detector = [&] {
            ++detections;
            while (!release.load()) QThread::msleep(1);
            return QVariantMap{{"ok", true}, {"supported", true}, {"devices", QVariantList{QVariantMap{{"name", "GPU fixture"}}}}};
        };
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; }, nullptr, detector);
        QSignalSpy replies(&bridge, &Bridge::catalogFinished);
        QVERIFY(bridge.gpuSettings("gpu-one").value("ok").toBool());
        bool uiResponsive = false;
        QTimer::singleShot(0, &bridge, [&] { uiResponsive = true; release.store(true); });
        QTRY_COMPARE(replies.size(), 1);
        QVERIFY(uiResponsive);
        QCOMPARE(detections.load(), 1);
        QVERIFY(bridge.gpuSettings("gpu-two").value("ok").toBool());
        QTRY_COMPARE(replies.size(), 2);
        QCOMPARE(detections.load(), 1);
        QVERIFY(bridge.setGpuPreference("automatic").value("ok").toBool());
        QCOMPARE(detections.load(), 1);
    }
    void globalGpuPolicyPreservesOtherGraphicsSettings() {
        using namespace Awake::Gpu;
        QVERIFY(needsPrompt(false, 2));
        QVERIFY(!needsPrompt(true, 3));
        QVERIFY(!needsPrompt(false, 1));
        QCOMPARE(preferenceValue("AutoHDREnable=1;GpuPreference=1;", "highPerformance"), QString("AutoHDREnable=1;GpuPreference=2;"));
        QCOMPARE(preferenceValue("GpuPreference=2;SwapEffectUpgradeEnable=0;", "powerSaving"), QString("SwapEffectUpgradeEnable=0;GpuPreference=1;"));
        QCOMPARE(preferenceValue("AutoHDREnable=1;GpuPreference=2;", "automatic"), QString("AutoHDREnable=1;"));
        QVERIFY(preferenceValue("GpuPreference=2;", "automatic").isEmpty());
        QVERIFY(!validMode("nvidia"));
        QVERIFY(!validMode("inherit"));
    }
    void initTestCase() {
        QTRY_COMPARE_WITH_TIMEOUT(APPLICATION->status(), Application::Initialized, 15000);
        QVERIFY(QFontDatabase::families().contains("K2D"));
        const auto font = QRawFont::fromFont(QFont("K2D", 12, QFont::Normal));
        QCOMPARE(font.familyName(), QString("K2D"));
        QCOMPARE(font.styleName(), QString("Regular"));
        QVERIFY(font.supportsCharacter(0x0e20));
        QVERIFY(font.supportsCharacter('A'));
    }
    void localImportBuildsNativeInstanceAndRejectsUnscannedPaths()
    {
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        QString error;
        QVERIFY(!bridge.localImportTask("C:/private/arbitrary", &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!bridge.localInstances("request", "unknown", false).value("ok").toBool());
        QTemporaryDir source, destination;
        QFile metadata(source.path() + "/minecraftinstance.json");
        QVERIFY(metadata.open(QIODevice::WriteOnly));
        metadata.write(R"({"name":"Original","gameVersion":"1.21.1","baseModLoader":{"name":"neoforge-21.1.248"},"isMemoryOverride":true,"allocatedMemory":6000,"installedModpack":{"addonID":123,"fileID":456,"name":"Online pack"}})");
        metadata.close();
        QVERIFY(QDir().mkpath(source.path() + "/saves/world"));
        QFile world(source.path() + "/saves/world/level.dat"); QVERIFY(world.open(QIODevice::WriteOnly)); world.write("world"); world.close();
        auto* settings = APPLICATION->settings();
        const auto previous = settings->get("DownloadGameFilesDuringInstanceCreation");
        const auto restore = qScopeGuard([&] { settings->set("DownloadGameFilesDuringInstanceCreation", previous); });
        settings->set("DownloadGameFilesDuringInstanceCreation", false);
        Awake::LocalImport::ImportTask task(Awake::LocalImport::inspect(source.path()));
        task.setParentSettings(settings);
        task.setStagingPath(destination.path() + "/new");
        task.setName("Imported name");
        task.start();
        QTRY_VERIFY_WITH_TIMEOUT(task.isFinished(), 10000);
        QVERIFY2(task.wasSuccessful(), qPrintable(task.failReason()));
        MinecraftInstance imported(settings, std::make_unique<INISettingsObject>(destination.path() + "/new/instance.cfg"), destination.path() + "/new");
        QCOMPARE(imported.name(), "Imported name");
        QCOMPARE(imported.getManagedPackType(), QString("flame"));
        QCOMPARE(imported.getManagedPackID(), QString("123"));
        QCOMPARE(imported.getManagedPackVersionID(), QString("456"));
        QVERIFY(imported.settings()->get("AwakePackLinkRequired").toBool());
        QCOMPARE(imported.settings()->get("MaxMemAlloc").toInt(), 6000);
        QVERIFY(imported.settings()->get("OverrideMemory").toBool());
        QVERIFY(imported.getPackProfile()->reload(Net::Mode::Offline).has_value());
        QVERIFY(imported.getPackProfile()->getComponent("net.minecraft"));
        QCOMPARE(imported.getPackProfile()->getComponent("net.minecraft")->m_version, "1.21.1");
        QVERIFY(imported.getPackProfile()->getComponent("net.neoforged"));
        QCOMPARE(imported.getPackProfile()->getComponent("net.neoforged")->m_version, "21.1.248");
        QVERIFY(QFile::exists(imported.gameRoot() + "/saves/world/level.dat"));
        QVERIFY(QFile::exists(source.path() + "/saves/world/level.dat"));
    }
    void localPrismImportPinsVersionAndPreservesSource()
    {
        QTemporaryDir source, destination;
        QFile config(source.path() + "/instance.cfg");
        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write("InstanceType=OneSix\nname=Original\nUseLatestMinecraftVersion=true\nMaxMemAlloc=6000\nOverrideMemory=true\n"); config.close();
        QFile manifest(source.path() + "/mmc-pack.json"); QVERIFY(manifest.open(QIODevice::WriteOnly));
        manifest.write(R"({"formatVersion":1,"components":[{"uid":"net.minecraft","version":"1.21.1"},{"uid":"net.fabricmc.fabric-loader","version":"0.16.14"}]})"); manifest.close();
        QVERIFY(QDir().mkpath(source.path() + "/.minecraft"));
        auto* settings = APPLICATION->settings();
        const auto previous = settings->get("DownloadGameFilesDuringInstanceCreation");
        const auto restore = qScopeGuard([&] { settings->set("DownloadGameFilesDuringInstanceCreation", previous); });
        settings->set("DownloadGameFilesDuringInstanceCreation", false);
        Awake::LocalImport::ImportTask task(Awake::LocalImport::inspect(source.path()));
        task.setParentSettings(settings); task.setStagingPath(destination.path() + "/new"); task.setName("Imported");
        task.start(); QTRY_VERIFY_WITH_TIMEOUT(task.isFinished(), 10000);
        QVERIFY2(task.wasSuccessful(), qPrintable(task.failReason()));
        MinecraftInstance imported(settings, std::make_unique<INISettingsObject>(destination.path() + "/new/instance.cfg"), destination.path() + "/new");
        QVERIFY(!imported.settings()->get("UseLatestMinecraftVersion").toBool());
        QCOMPARE(imported.settings()->get("MaxMemAlloc").toInt(), 6000);
        QVERIFY(imported.getPackProfile()->reload(Net::Mode::Offline).has_value());
        QVERIFY(imported.getPackProfile()->getComponent("net.minecraft"));
        QCOMPARE(imported.getPackProfile()->getComponent("net.minecraft")->m_version, "1.21.1");
        QVERIFY(config.open(QIODevice::ReadOnly)); QVERIFY(config.readAll().contains("UseLatestMinecraftVersion=true"));
    }
    void localScanRejectsVersionChanges()
    {
        QTemporaryDir data;
        const auto previous = qgetenv("APPDATA");
        const auto restore = qScopeGuard([&] { if (previous.isNull()) qunsetenv("APPDATA"); else qputenv("APPDATA", previous); });
        qputenv("APPDATA", data.path().toUtf8());
        const auto path = data.path() + "/ATLauncher/Instances/one";
        QVERIFY(QDir().mkpath(path));
        QFile metadata(path + "/instance.json"); QVERIFY(metadata.open(QIODevice::WriteOnly));
        metadata.write(R"({"id":"1.21.1","launcher":{"name":"Original"}})"); metadata.close();
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        QSignalSpy finished(&bridge, &Bridge::catalogFinished);
        QVERIFY(bridge.localInstances("scan-request", "atlauncher", false).value("ok").toBool());
        QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 10000);
        const auto rows = finished.first().at(1).toMap().value("localInstances").toList();
        QCOMPARE(rows.size(), 1);
        const auto id = rows.first().toMap().value("id").toString();
        QString error;
        std::unique_ptr<InstanceTask> valid(bridge.localImportTask(id, &error)); QVERIFY2(valid != nullptr, qPrintable(error));
        QVERIFY(metadata.open(QIODevice::WriteOnly | QIODevice::Truncate));
        metadata.write(R"({"id":"1.21.4","launcher":{"name":"Original"}})"); metadata.close();
        QVERIFY(!bridge.localImportTask(id, &error));
        QVERIFY(error.contains("changed"));
    }
    void editorUsesRealDataAndRejectsUnsafeCommands()
    {
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        QVERIFY(!bridge.instanceDetails("missing", "notes").value("ok").toBool());
        QVERIFY(!bridge.instanceDetails("one", "../").value("ok").toBool());
        const auto versions = bridge.instanceDetails("one", "versions").value("rows").toList();
        QVERIFY(!versions.isEmpty());
        QVERIFY(bridge.instanceCommand("one", "saveNotes", "A real saved note").value("ok").toBool());
        QCOMPARE(bridge.instanceDetails("one", "notes").value("text").toString(), QString("A real saved note"));
        QVERIFY(!bridge.instanceCommand("one", "executeCommand", "whoami").value("ok").toBool());
        QVERIFY(!bridge.instanceCommand("one", "removeFile", QVariantMap{{"section", "mods"}, {"id", "../../instance.cfg"}}).value("ok").toBool());
        auto settings = bridge.instanceDetails("one", "settings").value("settings").toMap();
        settings["minMemory"] = 512;
        settings["maxMemory"] = 2048;
        settings["width"] = 1280;
        settings["height"] = 720;
        settings["overrideMemory"] = true;
        settings["overrideWindow"] = true;
        settings["fullscreen"] = false;
        QVERIFY(bridge.instanceCommand("one", "saveSettings", settings).value("ok").toBool());
        QCOMPARE(APPLICATION->instances()->getInstanceById("one")->settings()->get("MaxMemAlloc").toInt(), 2048);
        settings["minMemory"] = 4096;
        QVERIFY(!bridge.instanceCommand("one", "saveSettings", settings).value("ok").toBool());
        auto* instance = APPLICATION->instances()->getInstanceById("one");
        instance->setRunning(true);
        settings["minMemory"] = 512;
        QVERIFY(!bridge.instanceCommand("one", "saveSettings", settings).value("ok").toBool());
        QVERIFY(!bridge.instanceCommand("one", "toggleMod", QVariantMap{{"id", "file.jar"}, {"enabled", false}}).value("ok").toBool());
        instance->setRunning(false);
    }
    void persistedInstanceSettingsCanChangeOnlyMemory()
    {
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        auto* instance = APPLICATION->instances()->getInstanceById("two");
        auto* config = instance->settings();
        config->set("OverrideMemory", QString("true"));
        config->set("OverrideWindow", QString("false"));
        config->set("LaunchMaximized", QString("false"));
        config->set("MaxMemAlloc", QString("16834"));
        auto options = bridge.instanceDetails("two", "settings").value("settings").toMap();
        for (const auto& key : {"overrideMemory", "overrideWindow", "fullscreen", "useGlobalJvmArgs"})
            QCOMPARE(options.value(key).metaType().id(), QMetaType::Bool);
        QCOMPARE(options.value("maxMemory").metaType().id(), QMetaType::Int);
        options["maxMemory"] = 12000;
        QVERIFY(bridge.instanceCommand("two", "saveSettings", options).value("ok").toBool());
        QCOMPARE(config->get("MaxMemAlloc").toInt(), 12000);
        options["maxMemory"] = 127;
        auto rejected = bridge.instanceCommand("two", "saveSettings", options);
        QVERIFY(!rejected.value("ok").toBool());
        QCOMPARE(rejected.value("field").toString(), QString("maxMemory"));
        QCOMPARE(config->get("MaxMemAlloc").toInt(), 12000);
        instance->setRunning(true);
        options["maxMemory"] = 11000;
        QVERIFY(!bridge.instanceCommand("two", "saveSettings", options).value("ok").toBool());
        instance->setRunning(false);
        QCOMPARE(config->get("MaxMemAlloc").toInt(), 12000);
        config->set("OverrideMemory", false);
        config->set("OverrideWindow", false);
    }
    void gameVersionChangeRejectsInvalidRequests()
    {
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        auto* instance = APPLICATION->instances()->getInstanceById("two");
        const QVariantMap request{{"minecraft", "1.21.1"}, {"loader", "Fabric"}};
        instance->setRunning(true);
        QVERIFY(!bridge.instanceCommand("two", "setGameVersion", request).value("ok").toBool());
        instance->setRunning(false);
        QVERIFY(!bridge.instanceCommand("two", "setGameVersion", QVariantMap{{"minecraft", "1.21.1"}, {"loader", "LiteLoader"}}).value("ok").toBool());
        QVERIFY(!bridge.instanceCommand("two", "setGameVersion", QVariantMap{{"minecraft", "not-a-version"}, {"loader", "Vanilla"}}).value("ok").toBool());
        QVERIFY(!bridge.instanceCommand("two", "setGameVersion", "1.21.1").value("ok").toBool());
        QVERIFY(bridge.instanceCommand("two", "saveNotes", "After version checks").value("ok").toBool());
    }
    void nativeJvmEditsActivateCustomPreset()
    {
        auto* global = APPLICATION->settings();
        const auto previousArgs = global->get("JvmArgs");
        const auto previousPreset = global->get("AwakeJvmPreset");
        global->set("AwakeJvmPreset", "balanced");
        JavaSettingsWidget widget;
        widget.saveSettings();
        QCOMPARE(global->get("AwakeJvmPreset").toString(), QString("balanced"));
        widget.findChild<QPlainTextEdit*>("jvmArgsTextBox")->setPlainText("-Dnative.global=true");
        widget.saveSettings();
        QCOMPARE(global->get("AwakeJvmPreset").toString(), QString("custom"));
        auto* instance = APPLICATION->instances()->getInstanceById("one");
        instance->settings()->set("OverrideJavaArgs", true);
        instance->settings()->set("AwakeJvmPreset", "performance");
        JavaSettingsWidget local(instance);
        local.findChild<QPlainTextEdit*>("jvmArgsTextBox")->setPlainText("-Dnative.instance=true");
        local.saveSettings();
        QCOMPARE(instance->jvmPreset(), QString("custom"));
        QVERIFY(instance->extraArguments().contains("-Dnative.instance=true"));
        global->set("JvmArgs", previousArgs);
        global->set("AwakeJvmPreset", previousPreset);
    }
    void customJvmArgumentsUseGlobalOrInstanceSettings()
    {
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        auto* global = APPLICATION->settings();
        const auto previous = global->get("JvmArgs");
        const auto previousPreset = global->get("AwakeJvmPreset");
        QVERIFY(bridge.setPreference("jvmPreset", "custom").value("ok").toBool());
        QVERIFY(bridge.setPreference("jvmArgs", "-Dawake.global=true").value("ok").toBool());
        QCOMPARE(bridge.snapshot().value("launcherSettings").toMap().value("jvmArgs").toString(), QString("-Dawake.global=true"));
        QVERIFY(!bridge.setPreference("jvmArgs", QString(8193, 'x')).value("ok").toBool());
        auto* instance = APPLICATION->instances()->getInstanceById("one");
        instance->settings()->set("OverrideJavaArgs", false);
        QCOMPARE(instance->extraArguments().first(), QString("-Dawake.global=true"));
        auto options = bridge.instanceDetails("one", "settings").value("settings").toMap();
        options["useGlobalJvmArgs"] = false;
        options["jvmPreset"] = "custom";
        options["jvmArgs"] = "-Dawake.instance=true -Xmx128m";
        QVERIFY(bridge.instanceCommand("one", "saveSettings", options).value("ok").toBool());
        QCOMPARE(instance->extraArguments().first(), QString("-Dawake.instance=true"));
        const auto arguments = instance->javaArguments();
        QVERIFY(arguments.contains("-Dawake.instance=true"));
        const auto heapLimit = QString("-Xmx%1m").arg(instance->settings()->get("MaxMemAlloc").toInt());
        QVERIFY(arguments.lastIndexOf(heapLimit) > arguments.indexOf("-Xmx128m"));
        QCOMPARE(global->get("JvmArgs").toString(), QString("-Dawake.global=true"));
        options["jvmArgs"] = 42;
        QVERIFY(!bridge.instanceCommand("one", "saveSettings", options).value("ok").toBool());
        QCOMPARE(instance->extraArguments().first(), QString("-Dawake.instance=true"));
        options["jvmArgs"] = "-Dawake.instance=true";
        options["useGlobalJvmArgs"] = true;
        QVERIFY(bridge.instanceCommand("one", "saveSettings", options).value("ok").toBool());
        QCOMPARE(instance->extraArguments().first(), QString("-Dawake.global=true"));
        global->set("JvmArgs", previous);
        global->set("AwakeJvmPreset", previousPreset);
    }
    void jvmPresetInheritanceAndCustomTextRetention()
    {
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        auto* global = APPLICATION->settings();
        const auto previousPreset = global->get("AwakeJvmPreset");
        auto* instance = APPLICATION->instances()->getInstanceById("one");
        auto* settings = instance->settings();
        settings->set("OverrideJavaArgs", false);
        for (const auto& preset : {"compatible", "balanced", "performance", "custom"}) {
            QVERIFY(bridge.setPreference("jvmPreset", preset).value("ok").toBool());
            QCOMPARE(instance->jvmPreset(), QString(preset));
        }
        QVERIFY(!bridge.setPreference("jvmPreset", "maximum-fps").value("ok").toBool());
        auto options = bridge.instanceDetails("one", "settings").value("settings").toMap();
        options["useGlobalJvmArgs"] = false;
        options["jvmPreset"] = "custom";
        options["jvmArgs"] = "-Dawake.preserved=true";
        QVERIFY(bridge.instanceCommand("one", "saveSettings", options).value("ok").toBool());
        QVERIFY(instance->extraArguments().contains("-Dawake.preserved=true"));
        options["jvmPreset"] = "performance";
        QVERIFY(bridge.instanceCommand("one", "saveSettings", options).value("ok").toBool());
        QCOMPARE(instance->jvmPreset(), QString("performance"));
        QVERIFY(!instance->extraArguments().contains("-Dawake.preserved=true"));
        QCOMPARE(settings->get("JvmArgs").toString(), QString("-Dawake.preserved=true"));
        QVERIFY(bridge.setPreference("jvmPreset", "compatible").value("ok").toBool());
        QCOMPARE(instance->jvmPreset(), QString("performance"));
        options["jvmPreset"] = "maximum-fps";
        QVERIFY(!bridge.instanceCommand("one", "saveSettings", options).value("ok").toBool());
        QCOMPARE(instance->jvmPreset(), QString("performance"));
        options["jvmPreset"] = "custom";
        QVERIFY(bridge.instanceCommand("one", "saveSettings", options).value("ok").toBool());
        QVERIFY(instance->extraArguments().contains("-Dawake.preserved=true"));
        options["useGlobalJvmArgs"] = true;
        QVERIFY(bridge.instanceCommand("one", "saveSettings", options).value("ok").toBool());
        QCOMPARE(instance->jvmPreset(), QString("compatible"));
        const auto inherited = bridge.instanceDetails("one", "settings");
        const auto local = inherited.value("jvmConfig").toMap().value("local").toMap();
        QCOMPARE(local.value("jvmPreset").toString(), QString("custom"));
        QCOMPARE(local.value("jvmArgs").toString(), QString("-Dawake.preserved=true"));
        options = inherited.value("settings").toMap();
        options["useGlobalJvmArgs"] = false;
        options["jvmPreset"] = local.value("jvmPreset");
        options["jvmArgs"] = local.value("jvmArgs");
        QVERIFY(bridge.instanceCommand("one", "saveSettings", options).value("ok").toBool());
        QCOMPARE(instance->jvmPreset(), QString("custom"));
        QVERIFY(instance->extraArguments().contains("-Dawake.preserved=true"));
        global->set("AwakeJvmPreset", previousPreset);
    }
    void javaInheritanceAndLaunchPrecedence()
    {
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        auto* global = APPLICATION->settings();
        auto* instance = APPLICATION->instances()->getInstanceById("one");
        auto* settings = instance->settings();
        QVERIFY(bridge.setJavaProfile({}, "awake").value("ok").toBool());
        QVERIFY(bridge.setJavaProfile("one", "inherit").value("ok").toBool());
        QVERIFY(bridge.javaSettings("one").value("inherited").toBool());
        QVERIFY(bridge.setJavaProfile({}, "microsoft").value("ok").toBool());
        QCOMPARE(bridge.javaSettings("one").value("profile").toString(), QString("microsoft"));
        QVERIFY(bridge.setJavaProfile("one", "minecraft").value("ok").toBool());
        QVERIFY(bridge.setJavaProfile({}, "graalvm").value("ok").toBool());
        QCOMPARE(bridge.javaSettings("one").value("profile").toString(), QString("minecraft"));
        QVERIFY(!bridge.setJavaProfile("one", "maximum-fps").value("ok").toBool());
        QVERIFY(!bridge.setJavaProfile("missing", "awake").value("ok").toBool());
        instance->setRunning(true);
        QVERIFY(!bridge.setJavaProfile("one", "zulu").value("ok").toBool());
        instance->setRunning(false);
        QVERIFY(bridge.setJavaProfile("one", "inherit").value("ok").toBool());
        settings->set("OverrideJavaLocation", true);
        settings->set("AutomaticJava", false);
        settings->set("JavaPath", "C:/existing-user-java/bin/java.exe");
        QCOMPARE(bridge.javaSettings("one").value("profile").toString(), QString("custom"));
        QVERIFY(!bridge.javaSettings("one").value("inherited").toBool());
        QVERIFY(!bridge.setJavaProfile("one", "custom").value("ok").toBool());

        global->set("JavaPath", "C:/global-custom/bin/java.exe");
        global->set("AutomaticJavaSwitch", false);
        global->set("AwakeJavaProfile", "custom");
        settings->set("AutomaticJava", true);
        settings->set("JavaPath", "C:/previous-managed/bin/java.exe");
        QCOMPARE(bridge.javaSettings("one").value("path").toString(), QString("C:/global-custom/bin/java.exe"));
        auto launch = LaunchTask::create(instance);
        instance->setRunning(false);
        AutoInstallJava step(launch.get());
        QObject::disconnect(&step, nullptr, launch.get(), nullptr);
        step.start();
        QVERIFY(step.wasSuccessful());
        QVERIFY(!settings->get("OverrideJavaLocation").toBool());
        QCOMPARE(settings->get("JavaPath").toString(), QString("C:/global-custom/bin/java.exe"));
        QVERIFY(bridge.setJavaProfile({}, "awake").value("ok").toBool());
        QVERIFY(bridge.setJavaProfile("one", "inherit").value("ok").toBool());
    }
    void runtimeMetadataRejectsIncompatibleAndUntrustedPackages()
    {
        QJsonObject p{{"distribution", "temurin"}, {"major_version", 21}, {"operating_system", "windows"},
            {"architecture", "x64"}, {"archive_type", "zip"}, {"release_status", "ga"}, {"package_type", "jdk"},
            {"directly_downloadable", true}, {"javafx_bundled", false}, {"id", "0123456789abcdef0123456789abcdef"}};
        QVERIFY(!Java::selectRuntimePackage({p}, "temurin", 21, "windows", "x64").isEmpty());
        QVERIFY(Java::selectRuntimePackage({p}, "microsoft", 21, "windows", "x64").isEmpty());
        QVERIFY(Java::selectRuntimePackage({p}, "temurin", 17, "windows", "x64").isEmpty());
        QVERIFY(Java::selectRuntimePackage({p}, "temurin", 21, "windows", "aarch64").isEmpty());
        p["release_status"] = "ea";
        QVERIFY(Java::selectRuntimePackage({p}, "temurin", 21, "windows", "x64").isEmpty());
        QVERIFY(Java::runtimeDownloadUrlAllowed(QUrl("https://aka.ms/download-jdk/java.zip"), "microsoft"));
        QVERIFY(!Java::runtimeDownloadUrlAllowed(QUrl("https://aka.ms.evil.test/download-jdk/java.zip"), "microsoft"));
        QVERIFY(!Java::runtimeDownloadUrlAllowed(QUrl("http://aka.ms/download-jdk/java.zip"), "microsoft"));
        QVERIFY(!Java::runtimeDownloadUrlAllowed(QUrl("https://github.com/other/java.zip"), "temurin"));
        const QByteArray hash(64, 'a');
        QCOMPARE(Java::runtimeChecksum(hash + " *jdk.zip\n"), QString::fromLatin1(hash));
        QVERIFY(Java::runtimeChecksum("not a checksum").isEmpty());
        Java::RuntimeDownloadTask task("graalvm", {}, "windows-x64", {});
        task.start();
        QVERIFY(task.isFinished());
        QVERIFY(!task.wasSuccessful());
        QCOMPARE(Java::runtimeDistribution("awake"), QString("temurin"));
        QVERIFY(Java::runtimeDistribution("minecraft").isEmpty());
    }
    void jvmPresetsRespectRuntimeAndLoaderChoices()
    {
        const QString vm = "OpenJDK 64-Bit Server VM";
        const QStringList balanced{"-XX:+UseG1GC", "-XX:MaxGCPauseMillis=100"};
        const QStringList performance{"-XX:+UseG1GC", "-XX:MaxGCPauseMillis=50"};
        for (const auto& preset : {"compatible", "balanced", "performance", "custom"}) QVERIFY(Java::jvmPresetAllowed(preset));
        QVERIFY(!Java::jvmPresetAllowed("maximum-fps"));
        QCOMPARE(Java::jvmPresetArguments("balanced", 21, "64", vm, {}), balanced);
        QCOMPARE(Java::jvmPresetArguments("performance", 17, "64", vm, {}), performance);
        QCOMPARE(Java::jvmPresetArguments("balanced", 8, "64", vm, {}),
                 (QStringList{"-XX:+UseG1GC", "-XX:MaxGCPauseMillis=200"}));
        QCOMPARE(Java::jvmPresetArguments("performance", 8, "64", vm, {}), balanced);
        QVERIFY(Java::jvmPresetArguments("balanced", 7, "64", vm, {}).isEmpty());
        QVERIFY(Java::jvmPresetArguments("balanced", 21, "32", vm, {}).isEmpty());
        QVERIFY(Java::jvmPresetArguments("balanced", 21, "64", "Eclipse OpenJ9 VM", {}).isEmpty());
        QVERIFY(Java::jvmPresetArguments("balanced", 21, "64", "", {}).isEmpty());
        QVERIFY(Java::jvmPresetArguments("custom", 21, "64", vm, {}).isEmpty());
        QVERIFY(Java::jvmPresetArguments("compatible", 21, "64", vm, {}).isEmpty());
        for (const auto& arg : {"-XX:+UseZGC", "-XX:+UseG1GC", "-XX:-UseG1GC"})
            QVERIFY(Java::jvmPresetArguments("performance", 21, "64", vm, {arg}).isEmpty());
        QCOMPARE(Java::jvmPresetArguments("balanced", 21, "64", vm, {"-XX:MaxGCPauseMillis=75"}),
                 (QStringList{"-XX:+UseG1GC"}));
    }
    void liveJavaDownloadAndOfflineReuse()
    {
        if (!qEnvironmentVariableIsSet("AWAKE_TEST_JAVA_LIVE")) QSKIP("Live Java installation is opt-in.");
        QTemporaryDir runtimes;
        QVERIFY(runtimes.isValid());
        QVERIFY(!JavaUtils::getJavaCheckPath().isEmpty());
        const auto previousProxy = APPLICATION->network()->proxy();
        APPLICATION->network()->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        Java::RuntimeDownloadTask download("temurin", {21}, SysInfo::getSupportedJavaArchitecture(), runtimes.path());
        download.start();
        QTRY_VERIFY_WITH_TIMEOUT(download.isFinished(), 180000);
        APPLICATION->network()->setProxy(previousProxy);
        QVERIFY2(download.wasSuccessful(), qPrintable(download.failReason()));
        QVERIFY(QFileInfo(download.javaPath()).isFile());
        QFile marker(QDir(QFileInfo(download.javaPath()).absolutePath()).filePath("../awake-runtime.json"));
        QVERIFY(marker.open(QIODevice::ReadOnly));
        const auto info = QJsonDocument::fromJson(marker.readAll()).object();
        QCOMPARE(info["distribution"].toString(), QString("temurin"));
        QCOMPARE(info["major"].toInt(), 21);
        Java::RuntimeDownloadTask cached("awake", {21}, SysInfo::getSupportedJavaArchitecture(), runtimes.path());
        cached.start();
        QTRY_VERIFY_WITH_TIMEOUT(cached.isFinished(), 20000);
        QVERIFY(cached.wasSuccessful());
        QCOMPARE(cached.javaPath(), download.javaPath());
    }
    void newRuntimeDownloadsCannotSkipChecksumUsingOldCache()
    {
        QTemporaryDir stage;
        QVERIFY(stage.isValid());
        const auto entry = APPLICATION->metacache()->resolveEntry("java", "awake-java-integrity-test.zip");
        QDir().mkpath(QFileInfo(entry->getFullPath()).absolutePath());
        QFile cached(entry->getFullPath());
        QVERIFY(cached.open(QIODevice::WriteOnly));
        cached.write("old cached content"); cached.close();
        entry->setStale(false); entry->makeEternal(true);
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        int requests = 0;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto* socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                const auto request = socket->readAll();
                if (!request.contains("GET")) return;
                ++requests;
                socket->write("HTTP/1.1 200 OK\r\nContent-Length: 16\r\nConnection: close\r\n\r\nuntrusted bytes!");
                socket->disconnectFromHost();
            });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        });
        struct ProxyRestore {
            QNetworkAccessManager* network;
            QNetworkProxy proxy;
            ~ProxyRestore() { network->setProxy(proxy); }
        } restore{APPLICATION->network(), APPLICATION->network()->proxy()};
        APPLICATION->network()->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        Java::ArchiveDownloadTask download(QUrl(QString("http://127.0.0.1:%1/awake-java-integrity-test.zip").arg(server.serverPort())),
                                           stage.path(), "sha256", QString(64, 'a'), false);
        download.start();
        QTRY_VERIFY_WITH_TIMEOUT(download.isFinished(), 30000);
        QVERIFY(requests > 0);
        QVERIFY(!download.wasSuccessful());
        QVERIFY(!QFileInfo(QDir(stage.path()).filePath("bin/javaw.exe")).exists());
        QVERIFY(!QFileInfo(QDir(stage.path()).filePath(".awake-java-download")).exists());
    }
    void blockedModsAlsoWatchSystemDownloads()
    {
        QTemporaryDir configured;
        QVERIFY(QDir().mkpath(BlockedModsDialog::systemDownloads()));
        QTemporaryFile download(BlockedModsDialog::systemDownloads() + "/awake-download-test-XXXXXX.jar");
        QVERIFY(download.open());
        download.write("verified-file");
        download.flush();
        const auto previous = APPLICATION->settings()->get("DownloadsDir");
        APPLICATION->settings()->set("DownloadsDir", configured.path());
        QList<BlockedMod> mods{{QFileInfo(download.fileName()).fileName(), {},
            QString::fromLatin1(QCryptographicHash::hash("verified-file", QCryptographicHash::Sha1).toHex()), false, {}, "mods"}};
        BlockedModsDialog popup(nullptr, {}, {}, mods);
        popup.show();
        QTRY_VERIFY_WITH_TIMEOUT(mods.first().matched, 5000);
        APPLICATION->settings()->set("DownloadsDir", previous);
    }
    void blockedModsRetryFileThatFinishesWriting()
    {
        QTemporaryDir downloads;
        const auto previous = APPLICATION->settings()->get("DownloadsDir");
        APPLICATION->settings()->set("DownloadsDir", downloads.path());
        QFile file(downloads.path() + "/required.jar");
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("partial");
        file.close();
        QList<BlockedMod> mods{{"required.jar", {},
            QString::fromLatin1(QCryptographicHash::hash("verified-file", QCryptographicHash::Sha1).toHex()), false, {}, "mods"}};
        BlockedModsDialog popup(nullptr, {}, {}, mods);
        popup.show();
        QTest::qWait(500);
        QVERIFY(!mods.first().matched);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("verified-file");
        file.close();
        QTRY_VERIFY_WITH_TIMEOUT(mods.first().matched, 5000);
        QTRY_COMPARE(popup.result(), static_cast<int>(QDialog::Accepted));
        APPLICATION->settings()->set("DownloadsDir", previous);
    }
    void downloadPopupFitsAboveASmallDetachedProgressWindow()
    {
        auto* window = APPLICATION->showMainWindow(false);
        window->resize(1320, 780);
        window->show();
        QTemporaryDir downloads;
        const auto previousDownloads = APPLICATION->settings()->get("DownloadsDir");
        APPLICATION->settings()->set("DownloadsDir", downloads.path());
        const auto restore = qScopeGuard([&] { APPLICATION->settings()->set("DownloadsDir", previousDownloads); });
        QDialog progress;
        progress.resize(600, 360);
        progress.show();
        for (int count : {1, 12}) {
            QList<BlockedMod> missing;
            for (int i = 0; i < count; ++i)
                missing.append({QString("Required file %1.zip").arg(i), "https://www.curseforge.com/minecraft/texture-packs", "abcd", false, {}, "resourcepacks"});
            BlockedModsDialog popup(&progress, {}, {}, missing);
            popup.show();
            QCoreApplication::processEvents();
            QCOMPARE(popup.size(), window->size());
            const auto output = QDir(QCoreApplication::applicationDirPath()).filePath(".validation");
            QDir().mkpath(output);
            QVERIFY(popup.grab().save(output + QString("/download-small-progress-%1.png").arg(count)));
            QVERIFY2(popup.panel()->height() >= 600, "Download popup was squeezed into the progress window");
            auto* rows = popup.findChild<QWidget*>("downloadRows");
            QVERIFY(rows);
            for (auto* button : popup.findChildren<QPushButton*>()) {
                if (button->isVisible()) {
                    QVERIFY2(button->height() >= button->sizeHint().height(), qPrintable(button->text()));
                    if (!rows->isAncestorOf(button))
                        QVERIFY(popup.panel()->rect().contains(QRect(button->mapTo(popup.panel(), QPoint(0, 0)), button->size())));
                }
            }
            QVERIFY(rows->parentWidget()->height() >= 120);
            if (count > 1) {
                auto* scroll = popup.findChild<QScrollArea*>();
                QVERIFY(scroll->verticalScrollBar()->maximum() > 0);
                auto* last = rows->findChildren<QPushButton*>().last();
                scroll->ensureWidgetVisible(last);
                QVERIFY(!last->visibleRegion().isEmpty());
            }
            auto* buttons = popup.findChild<QDialogButtonBox*>();
            QVERIFY(buttons);
            for (auto* button : buttons->buttons()) {
                if (buttons->buttonRole(button) == QDialogButtonBox::RejectRole) button->click();
            }
            QVERIFY(!popup.isVisible());
            QCOMPARE(popup.result(), static_cast<int>(QDialog::Rejected));
        }
    }
    void nativePopupsShowActionsAndKeepHashMatching()
    {
        auto* window = APPLICATION->showMainWindow(false);
        window->resize(1200, 800);
        window->show();
        APPLICATION->settings()->set("AwakeReduceMotion", true);
        const auto output = QDir(QCoreApplication::applicationDirPath()).filePath(".validation");
        QDir().mkpath(output);
        QTemporaryDir downloads;
        const auto previousDownloads = APPLICATION->settings()->get("DownloadsDir");
        APPLICATION->settings()->set("DownloadsDir", downloads.path());
        QList<BlockedMod> mods{{"Required-resource-pack.zip", "https://www.curseforge.com/minecraft/texture-packs",
            QString::fromLatin1(QCryptographicHash::hash("verified-file", QCryptographicHash::Sha1).toHex()), false, {}, "resourcepacks"}};
        BlockedModsDialog popup(window, "Download required files", {}, mods);
        popup.show();
        QCoreApplication::processEvents();
        QVERIFY(popup.windowFlags().testFlag(Qt::FramelessWindowHint));
        bool hasDownloadButton = false;
        for (auto* button : popup.findChildren<QPushButton*>()) if (button->text() == "Download") hasDownloadButton = true;
        QVERIFY(hasDownloadButton);
        QVERIFY(popup.grab().save(output + "/download-popup-current.png"));
        QFile correct(downloads.path() + "/Required-resource-pack.zip");
        QVERIFY(correct.open(QIODevice::WriteOnly));
        correct.write("verified-file");
        correct.close();
        QTRY_VERIFY_WITH_TIMEOUT(mods.first().matched, 5000);
        QTRY_VERIFY(!popup.isVisible());
        QCOMPARE(popup.result(), static_cast<int>(QDialog::Accepted));
        APPLICATION->settings()->set("DownloadsDir", previousDownloads);
        QMetaObject::invokeMethod(window, "instanceSelectRequest", Qt::DirectConnection, Q_ARG(QString, QString("one")));
        bool captured = false;
        QTimer::singleShot(0, window, [&captured, output] {
            auto* confirmation = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (confirmation && confirmation->objectName() == "awakeDeleteConfirmation") {
                captured = confirmation->grab().save(output + "/delete-popup-current.png");
                if (auto* keep = confirmation->findChild<QPushButton*>("keepInstance")) keep->click();
            }
        });
        QMetaObject::invokeMethod(window, "on_actionDeleteInstance_triggered", Qt::DirectConnection);
        QVERIFY(captured);
        QVERIFY(APPLICATION->instances()->getInstanceById("one"));
    }
    void languagesSwitchInTheNativeTranslatorAndSnapshot()
    {
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        for (const auto& locale : QStringList{"zh-CN", "zh-TW", "th", "en"}) {
            QVERIFY(bridge.setPreference("language", locale).value("ok").toBool());
            QCOMPARE(bridge.snapshot().value("locale").toString(), locale);
            QCOMPARE(APPLICATION->settings()->get("Language").toString(),
                locale == "zh-CN" ? QString("zh_CN") : locale == "zh-TW" ? QString("zh_TW") : locale == "en" ? QString("en_US") : locale);
            QCOMPARE(Awake::useRegularUiFont(), locale == "en" || locale == "th");
            if (locale != "en") {
                QVERIFY(QCoreApplication::translate("MainWindow", "Delete this instance?") != "Delete this instance?");
                QVERIFY(QCoreApplication::translate("BlockedModsDialog", "Download required files") != "Download required files");
                QVERIFY(QCoreApplication::translate("AwakePopupDialog", "Close dialog") != "Close dialog");
                QVERIFY(QCoreApplication::translate("Awake::Web::InstanceEditor", "This instance no longer exists.") != "This instance no longer exists.");
            }
            auto* parent = APPLICATION->showMainWindow(false);
            QList<BlockedMod> missing{{"Test.zip", "https://www.curseforge.com/minecraft/texture-packs", "abcd", false, {}, "resourcepacks"}};
            BlockedModsDialog popup(parent, {}, {}, missing);
            popup.show();
            QCoreApplication::processEvents();
            const auto proceedText = QCoreApplication::translate("BlockedModsDialog", "Continue without missing files");
            const auto cancelText = QCoreApplication::translate("BlockedModsDialog", "Cancel installation");
            bool proceedFound = false, cancelFound = false;
            for (auto* button : popup.findChildren<QPushButton*>()) {
                proceedFound |= button->text() == proceedText;
                cancelFound |= button->text() == cancelText;
            }
            QVERIFY(proceedFound);
            QVERIFY(cancelFound);
            if (locale.startsWith("zh")) {
                QTextLayout text(QStringLiteral("中文"), QFont("K2D", 12));
                text.beginLayout();
                text.createLine();
                text.endLayout();
                QVERIFY(!text.glyphRuns().isEmpty());
                for (const auto& run : text.glyphRuns())
                    for (const auto glyph : run.glyphIndexes()) QVERIFY(glyph != 0);
            }
            auto* close = popup.findChild<QPushButton*>("awakePopupClose");
            QVERIFY(close);
            QVERIFY(close->text().isEmpty());
            QVERIFY(!close->icon().isNull());
            QCOMPARE(close->size(), QSize(36, 36));
            if (locale == "en" || locale == "th") {
                QCOMPARE(QFontInfo(close->font()).family(), QString("K2D"));
                QCOMPARE(close->font().weight(), QFont::Normal);
            }
            const auto output = QDir(QCoreApplication::applicationDirPath()).filePath(".validation");
            QVERIFY(popup.grab().save(output + "/download-popup-" + locale + ".png"));
            popup.reject();
            for (const auto* source : {"Add an account to play", "Sign in with the Microsoft account that owns Minecraft. You can add it in the Accounts menu, then come back and press Play.", "Not now", "Add account"}) {
                if (locale != "en") QVERIFY(QCoreApplication::translate("AwakePopupDialog", source) != source);
            }
            bool accountCaptured = false;
            QTimer::singleShot(50, parent, [&] {
                auto* account = qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if (!account || account->objectName() != "awakeAccountRequired") return;
                QCoreApplication::processEvents();
                account->repaint();
                accountCaptured = account->grab().save(output + "/account-required-" + locale + ".png");
                account->findChild<QPushButton*>("accountSetupLater")->click();
            });
            QVERIFY(!AwakePopupDialog::confirmAccountSetup(parent));
            QVERIFY(accountCaptured);
        }
        QVERIFY(!bridge.setPreference("language", "invalid").value("ok").toBool());
        QCOMPARE(bridge.snapshot().value("locale").toString(), QString("en"));
    }
    void realDtoAndNativeSelection()
    {
        auto* window = APPLICATION->showMainWindow(false);
        Assets assets;
        int actions = 0;
        QString lastAction, lastId;
        APPLICATION->settings()->set("InstSortMode", "Playtime");
        Bridge bridge(&assets, [window](const QString& id) {
            QMetaObject::invokeMethod(window, "instanceSelectRequest", Qt::DirectConnection, Q_ARG(QString, id));
            return APPLICATION->settings()->get("SelectedInstance").toString() == id;
        }, [&actions, &lastAction, &lastId](const QString& action, const QString& id) {
            ++actions; lastAction = action; lastId = id; return QVariantMap{{"ok", true}};
        });
        auto state = bridge.snapshot();
        QCOMPARE(state.value("sortMode").toString(), QString("TotalTimePlayed"));
        QVERIFY(bridge.setPreference("sortMode", "TotalTimePlayed").value("ok").toBool());
        QCOMPARE(APPLICATION->settings()->get("InstSortMode").toString(), QString("Playtime"));
        const auto instances = state.value("instances").toList();
        QCOMPARE(instances.size(), 2);
        QVariantMap dto;
        for (const auto& item : instances)
            if (item.toMap().value("id").toString() == "one") dto = item.toMap();
        QCOMPARE(dto.value("minecraftVersion").toString(), QString("1.21.8"));
        QCOMPARE(dto.value("loader").toString(), QString("Fabric"));
        QCOMPARE(dto.value("loaderVersion").toString(), QString("0.16.14"));
        QVERIFY(dto.value("iconUrl").toString().startsWith("awake://ui/images/"));
        QCOMPARE(instances.first().toMap().value("iconUrl"), instances.last().toMap().value("iconUrl"));
        QVERIFY(!dto.contains("gameRoot"));
        QVERIFY(!dto.contains("settings"));
        QVERIFY(bridge.selectInstance("one").value("ok").toBool());
        QCOMPARE(APPLICATION->settings()->get("SelectedInstance").toString(), QString("one"));
        QVERIFY(!bridge.selectInstance("missing").value("ok").toBool());
        QVERIFY(!bridge.launchInstance("missing").value("ok").toBool());
        QVERIFY(!bridge.invokeAction("rename", "missing").value("ok").toBool());
        QVERIFY(!bridge.invokeAction("settings", {}).value("ok").toBool());
        QVERIFY(!bridge.invokeAction("executeCommand", "one").value("ok").toBool());
        QVERIFY(!bridge.setPreference("JavaPath", "/arbitrary").value("ok").toBool());
        QVERIFY(bridge.setPreference("pin", QVariantMap{{"id", "one"}, {"pinned", true}}).value("ok").toBool());
        QVERIFY(APPLICATION->settings()->get("AwakePinnedInstances").toStringList().contains("one"));
        QCOMPARE(actions, 0);
        QVERIFY(bridge.invokeAction("openRootFolder", {}).value("ok").toBool());
        QVERIFY(!bridge.selectInstance("two").value("ok").toBool());
        QTRY_COMPARE(actions, 1);
        const auto previousSeen = APPLICATION->settings()->get("AwakeGpuChoiceSeen");
        APPLICATION->settings()->set("AwakeGpuChoiceSeen", false);
        QTRY_VERIFY(!bridge.gpuSettings().value("loading").toBool());
        const auto gpu = bridge.gpuSettings();
        if (gpu.value("supported").toBool() && gpu.value("devices").toList().size() > 1) {
            QVERIFY(bridge.launchInstance("one").value("gpuChoiceRequired").toBool());
            QCOMPARE(actions, 1);
            QVERIFY(!APPLICATION->settings()->get("AwakeGpuChoiceSeen").toBool());
        }
        APPLICATION->settings()->set("AwakeGpuChoiceSeen", true);
        QVERIFY(bridge.launchInstance("one").value("ok").toBool());
        QTRY_COMPARE(actions, 2);
        QCOMPARE(lastAction, QString("launch"));
        QCOMPARE(lastId, QString("one"));
        QCOMPARE(APPLICATION->settings()->get("SelectedInstance").toString(), QString("one"));
        auto* instance = APPLICATION->instances()->getInstanceById("one");
        instance->setRunning(true);
        QVERIFY(!bridge.launchInstance("one").value("ok").toBool());
        QCOMPARE(actions, 2);
        instance->setRunning(false);
        APPLICATION->settings()->set("AwakeGpuChoiceSeen", previousSeen);
    }
    void packRemindersArePerInstanceAndUpdateSelectionMustBeTrusted()
    {
        Assets assets;
        Bridge bridge(&assets, [](const QString&) { return true; }, [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; });
        auto* instance = APPLICATION->instances()->getInstanceById("one");
        QVERIFY(instance);
        auto* settings = instance->settings();
        const auto reminders = settings->get("AwakePackUpdateReminders");
        const auto skipped = settings->get("AwakeSkippedPackVersion");
        const auto restore = qScopeGuard([&] {
            settings->set("AwakePackUpdateReminders", reminders);
            settings->set("AwakeSkippedPackVersion", skipped);
        });
        QVERIFY(bridge.instanceCommand("one", "packReminder", QVariantMap{{"choice", "reset"}}).value("ok").toBool());
        QVERIFY(settings->get("AwakePackUpdateReminders").toBool());
        QVERIFY(bridge.instanceCommand("one", "packReminder", QVariantMap{{"choice", "skipVersion"}, {"version", "release-2"}}).value("ok").toBool());
        QCOMPARE(settings->get("AwakeSkippedPackVersion").toString(), QString("release-2"));
        QVERIFY(settings->get("AwakePackUpdateReminders").toBool());
        QVERIFY(!bridge.instanceCommand("one", "packReminder", QVariantMap{{"choice", "skipVersion"}, {"version", ""}}).value("ok").toBool());
        QCOMPARE(settings->get("AwakeSkippedPackVersion").toString(), QString("release-2"));
        QVERIFY(bridge.instanceCommand("one", "packReminder", QVariantMap{{"choice", "disable"}}).value("ok").toBool());
        QVERIFY(!settings->get("AwakePackUpdateReminders").toBool());
        QVERIFY(bridge.instanceCommand("one", "packReminder", QVariantMap{{"choice", "reset"}}).value("ok").toBool());
        QVERIFY(settings->get("AwakeSkippedPackVersion").toString().isEmpty());
        QVERIFY(!bridge.instancePackVersions("request", "missing").value("ok").toBool());
        QVERIFY(!bridge.updateInstancePack("one", "untrusted").value("ok").toBool());
        QVERIFY(!bridge.confirmInstancePackUpdate(true).value("ok").toBool());
        QVERIFY(bridge.confirmInstancePackUpdate(false).value("ok").toBool());
        PackCatalog catalog(&assets);
        QString error;
        QVERIFY(!catalog.createUpdateTask("curseforge", "untrusted", "untrusted", "one", nullptr, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!bridge.linkInstancePack("request", "one", "curseforge", "untrusted", "untrusted").value("ok").toBool());
        QVERIFY(!catalog.createLinkTask("curseforge", "untrusted", "untrusted", instance, &error));
    }
    void stagedUpdatesRemoveObsoleteFilesAfterCommit()
    {
        class CleanupTask : public InstanceTask {
        public:
            CleanupTask(QString id, QString relative) { setName("Cleanup fixture"); setOverride(true, id); m_postCommitRemovals = {relative}; }
        protected:
            void executeTask() override { emitSucceeded(); }
        };
        auto* instance = APPLICATION->instances()->getInstanceById("one");
        QVERIFY(instance);
        const auto obsolete = instance->gameRoot() + "/mods/obsolete.jar";
        QVERIFY(QDir().mkpath(QFileInfo(obsolete).absolutePath()));
        QFile file(obsolete); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("old mod"); file.close();
        const auto relative = QDir(instance->instanceRoot()).relativeFilePath(obsolete);
        CleanupTask task("one", relative);
        task.setTargetDir(QFileInfo(instance->instanceRoot()).absolutePath());
        const auto stage = APPLICATION->instances()->getStagedInstancePath(task.targetDir());
        QVERIFY(!stage.isEmpty());
        QVERIFY(APPLICATION->instances()->commitStagedInstance(stage, task, {}));
        QVERIFY(!QFile::exists(obsolete));
        const auto unsafeStage = APPLICATION->instances()->getStagedInstancePath(task.targetDir());
        CleanupTask unsafe("one", "../outside.jar"); unsafe.setTargetDir(task.targetDir());
        QVERIFY(!APPLICATION->instances()->commitStagedInstance(unsafeStage, unsafe, {}));
    }
    void linkingReleaseDownloadsOnlyMetadataAndPreservesFiles()
    {
        QTemporaryDir dir;
        const auto root = dir.path() + "/instance";
        QVERIFY(QDir().mkpath(root + "/minecraft/mods"));
        const auto write = [](const QString& path, const QByteArray& bytes) {
            QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        QVERIFY(write(root + "/instance.cfg", "InstanceType=OneSix\nname=Imported pack\n"));
        QVERIFY(write(root + "/mmc-pack.json", R"({"formatVersion":1,"components":[{"uid":"net.minecraft","version":"1.21.1"},{"uid":"net.fabricmc.fabric-loader","version":"0.16.0"}]})"));
        QVERIFY(write(root + "/minecraft/mods/custom.jar", "extra mod"));
        MMCZip::ArchiveWriter zip(dir.path() + "/release.mrpack");
        QVERIFY(zip.open());
        QVERIFY(zip.addFile("modrinth.index.json", QByteArray(R"({"formatVersion":1,"game":"minecraft","versionId":"1.0","name":"Online pack","dependencies":{"minecraft":"1.21.1","fabric-loader":"0.16.0"},"files":[]})")));
        QVERIFY(zip.addFile("overrides/options.txt", QByteArray("pack options")));
        QVERIFY(zip.close());
        QFile archive(dir.path() + "/release.mrpack"); QVERIFY(archive.open(QIODevice::ReadOnly));
        const auto bytes = archive.readAll();
        QTcpServer server; QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        int requests = 0;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            auto* socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                if (!socket->readAll().contains("GET")) return;
                ++requests;
                socket->write("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number(bytes.size()) + "\r\nConnection: close\r\n\r\n" + bytes);
                socket->disconnectFromHost();
            });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        });
        const auto proxy = APPLICATION->network()->proxy();
        APPLICATION->network()->setProxy(QNetworkProxy::NoProxy);
        const auto restore = qScopeGuard([&] { APPLICATION->network()->setProxy(proxy); });
        MinecraftInstance instance(APPLICATION->settings(), std::make_unique<INISettingsObject>(root + "/instance.cfg"), root);
        instance.settings()->set("AwakePackLinkRequired", true);
        Awake::LocalImport::PackLinkTask task(&instance, {"modrinth", "project", "Online pack", "release", "1.0"},
            QUrl(QString("http://127.0.0.1:%1/release.mrpack").arg(server.serverPort())));
        task.start();
        QTRY_VERIFY_WITH_TIMEOUT(task.isFinished(), 10000);
        QVERIFY2(task.wasSuccessful(), qPrintable(task.failReason()));
        QCOMPARE(requests, 1);
        QCOMPARE(instance.getManagedPackID(), QString("project"));
        QCOMPARE(instance.getManagedPackVersionID(), QString("release"));
        QVERIFY(!instance.settings()->get("AwakePackLinkRequired").toBool());
        QVERIFY(QFile::exists(root + "/mrpack/modrinth.index.json"));
        QVERIFY(QFile::exists(root + "/minecraft/mods/custom.jar"));
        QVERIFY(!QFile::exists(root + "/minecraft/options.txt"));
        QVERIFY(instance.getPackProfile()->reload(Net::Mode::Offline).has_value());
        QCOMPARE(instance.getPackProfile()->getComponent("net.minecraft")->m_version, QString("1.21.1"));
    }
    void providerRejectsUntrustedSelections()
    {
        Assets assets;
        PackCatalog catalog(&assets);
        QSignalSpy replies(&catalog, &PackCatalog::finished);
        const QStringList providers{"modrinth", "curseforge", "atlauncher", "ftb", "ftb-legacy", "ftb-app", "technic"};
        for (const auto& provider : providers) {
            QString error;
            QVERIFY(!catalog.createTask(provider, "untrusted", "untrusted", nullptr, &error));
            QVERIFY(!error.isEmpty());
            catalog.versions(provider, provider, "untrusted");
        }
        QTRY_COMPARE(replies.size(), providers.size());
        for (const auto& reply : replies) {
            const auto result = reply.at(1).toMap();
            QVERIFY(!result.value("ok").toBool());
            QVERIFY(!result.value("error").toString().isEmpty());
            QVERIFY(!result.contains("versions"));
        }
        replies.clear();
        catalog.search("unknown", "executeCommand", {}, 0);
        catalog.search("offset", "modrinth", {}, -1);
        QTRY_COMPARE(replies.size(), 2);
    }
    void providerFailuresTerminateWithoutDialogsOrFakePacks()
    {
        QTcpServer proxy;
        QVERIFY(proxy.listen(QHostAddress::LocalHost));
        connect(&proxy, &QTcpServer::newConnection, &proxy, [&proxy] {
            while (auto* socket = proxy.nextPendingConnection()) {
                auto buffer = std::make_shared<QByteArray>();
                connect(socket, &QTcpSocket::readyRead, socket, [socket, buffer] {
                    buffer->append(socket->readAll());
                    if (!buffer->contains("\r\n\r\n"))
                        return;
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 4\r\nConnection: close\r\n\r\noops");
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
        auto network = APPLICATION->network();
        const auto previousProxy = network->proxy();
        network->setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", proxy.serverPort()));
        struct RestoreProxy {
            QNetworkAccessManager* network;
            QNetworkProxy proxy;
            ~RestoreProxy() { network->setProxy(proxy); }
        } restore{network, previousProxy};
        Assets assets;
        PackCatalog catalog(&assets);
        QSignalSpy replies(&catalog, &PackCatalog::finished);
        const QStringList providers{"modrinth", "curseforge", "atlauncher", "ftb", "ftb-legacy", "technic"};
        for (const auto& provider : providers)
            catalog.search(provider, provider, "fixture", 0);
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(), providers.size(), 10000);
        QSet<QString> answered;
        for (const auto& reply : replies) {
            answered.insert(reply.at(0).toString());
            const auto result = reply.at(1).toMap();
            QVERIFY(!result.value("ok").toBool());
            QVERIFY(!result.value("error").toString().isEmpty());
            QVERIFY(!result.contains("packs"));
        }
        QCOMPARE(answered.size(), providers.size());
        QVERIFY(!QApplication::activeModalWidget());
        QTest::qWait(50);
        QCOMPARE(replies.size(), providers.size());
        auto pending = std::make_unique<PackCatalog>(&assets);
        pending->search("destroyed", "modrinth", {}, 0);
        QCoreApplication::processEvents();
        pending.reset();
        QCoreApplication::processEvents();
    }
    void missingLocalFtbSearchHasOrdinaryEmptyState()
    {
        Assets assets;
        PackCatalog catalog(&assets);
        QSignalSpy replies(&catalog, &PackCatalog::finished);
        catalog.search("local", "ftb-app", "missing-" + QUuid::createUuid().toString(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 10000);
        const auto response = replies.first().at(1).toMap();
        QVERIFY(response.value("ok").toBool());
        QVERIFY(response.value("packs").toList().isEmpty());
        QVERIFY(!response.value("hasMore").toBool());
    }
    void localFtbDetectionCachesNativeInstallSelection()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto instancePath = directory.path() + "/fixture";
        QVERIFY(QDir().mkpath(instancePath));
        QFile manifest(instancePath + "/instance.json");
        QVERIFY(manifest.open(QIODevice::WriteOnly));
        manifest.write(R"({"uuid":"web-catalog-local-fixture","id":123,"versionId":456,"name":"Web Catalog Local Fixture","version":"1.10","mcVersion":"1.21.1","totalPlayTime":0,"modLoader":"neoforge-21.1.250"})");
        manifest.close();
        const auto previousPath = APPLICATION->settings()->get("FTBAppInstancesPath");
        APPLICATION->settings()->set("FTBAppInstancesPath", directory.path());
        struct RestorePath {
            QVariant path;
            ~RestorePath() { APPLICATION->settings()->set("FTBAppInstancesPath", path); }
        } restore{previousPath};
        Assets assets;
        PackCatalog catalog(&assets);
        QSignalSpy replies(&catalog, &PackCatalog::finished);
        catalog.search("fixture", "ftb-app", "Web Catalog Local Fixture", 0);
        QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 10000);
        const auto response = replies.first().at(1).toMap();
        QVERIFY(response.value("ok").toBool());
        const auto found = response.value("packs").toList();
        QCOMPARE(found.size(), 1);
        const auto pack = found.first().toMap();
        QCOMPARE(pack.value("minecraft").toString(), QString("1.21.1"));
        QVERIFY(!pack.contains("path"));
        const auto id = pack.value("id").toString();
        QVERIFY(!id.contains(directory.path()));
        replies.clear();
        catalog.versions("fixture-versions", "ftb-app", id);
        QTRY_COMPARE(replies.size(), 1);
        const auto releases = replies.first().at(1).toMap().value("versions").toList();
        QCOMPARE(releases.size(), 1);
        QCOMPARE(releases.first().toMap().value("name").toString(), QString("1.10"));
        QString error;
        std::unique_ptr<InstanceTask> task(catalog.createTask("ftb-app", id, "456", nullptr, &error));
        QVERIFY2(task != nullptr, qPrintable(error));
        QVERIFY(qobject_cast<FTBImportAPP::PackInstallTask*>(task.get()));
        QVERIFY(!catalog.createTask("ftb-app", id, "457", nullptr, &error));
        QVERIFY(!error.isEmpty());
    }
    void liveProviderSearchVersionsAndNativeTasks()
    {
        if (qgetenv("AWAKE_TEST_LIVE_CATALOG") != "1")
            QSKIP("Set AWAKE_TEST_LIVE_CATALOG=1 to exercise the actual provider APIs.");
        const auto previousKey = APPLICATION->settings()->get("FlameKeyOverride");
        const auto key = qgetenv("AWAKE_TEST_CURSEFORGE_KEY");
        if (!key.isEmpty())
            APPLICATION->settings()->set("FlameKeyOverride", QString::fromUtf8(key));
        auto network = APPLICATION->network();
        const auto previousProxy = network->proxy();
        network->setProxy(QNetworkProxy::NoProxy);
        struct RestoreSettings {
            QNetworkAccessManager* network;
            QNetworkProxy proxy;
            QVariant key;
            ~RestoreSettings() { network->setProxy(proxy); APPLICATION->settings()->set("FlameKeyOverride", key); }
        } restore{network, previousProxy, previousKey};
        Assets assets;
        PackCatalog catalog(&assets);
        QSignalSpy replies(&catalog, &PackCatalog::finished);
        const QStringList providers{"modrinth", "curseforge", "atlauncher", "ftb", "ftb-legacy", "technic", "ftb-app"};
        for (const auto& provider : providers) {
            replies.clear();
            catalog.search("search-" + provider, provider, {}, 0);
            QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 90000);
            auto response = replies.first().at(1).toMap();
            if (!response.value("ok").toBool()) {
                qWarning().noquote() << provider << "provider unavailable:" << response.value("error").toString();
                QVERIFY(!response.value("error").toString().isEmpty());
                QVERIFY(!response.contains("packs"));
                continue;
            }
            const auto packs = response.value("packs").toList();
            qInfo() << provider << "returned" << packs.size() << "actual packs";
            if (provider == "ftb-app" && packs.isEmpty())
                continue;
            QVERIFY2(!packs.isEmpty(), qPrintable(provider + " live catalog unexpectedly empty"));
            const auto packId = packs.first().toMap().value("id").toString();
            QVERIFY(!packId.isEmpty());
            replies.clear();
            catalog.versions("versions-" + provider, provider, packId);
            QTRY_COMPARE_WITH_TIMEOUT(replies.size(), 1, 90000);
            response = replies.first().at(1).toMap();
            QVERIFY2(response.value("ok").toBool(), qPrintable(provider + ": " + response.value("error").toString()));
            const auto versions = response.value("versions").toList();
            QVERIFY2(!versions.isEmpty(), qPrintable(provider + " selected live pack has no downloadable versions"));
            QString error;
            auto task = std::unique_ptr<InstanceTask>(catalog.createTask(provider, packId, versions.first().toMap().value("id").toString(), nullptr, &error));
            QVERIFY2(task != nullptr, qPrintable(error));
            if (provider == "modrinth" || provider == "curseforge")
                QVERIFY(qobject_cast<InstanceImportTask*>(task.get()));
            else if (provider == "atlauncher")
                QVERIFY(qobject_cast<ATLauncher::PackInstallTask*>(task.get()));
            else if (provider == "ftb")
                QVERIFY(qobject_cast<FTB::PackInstallTask*>(task.get()));
            else if (provider == "ftb-legacy")
                QVERIFY(qobject_cast<LegacyFTB::PackInstallTask*>(task.get()));
            else if (provider == "technic")
                QVERIFY(qobject_cast<Technic::SingleZipPackInstallTask*>(task.get()) || qobject_cast<Technic::SolderPackInstallTask*>(task.get()));
            else if (provider == "ftb-app")
                QVERIFY(qobject_cast<FTBImportAPP::PackInstallTask*>(task.get()));
            QVERIFY(!catalog.createTask(provider, packId, "uncached-version", nullptr, &error));
            QVERIFY(!error.isEmpty());
        }
    }
};

static void writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) qFatal("Cannot write web bridge test fixture");
}

#include "NativeTestAccounts.h"
int main(int argc, char** argv)
{
    QStandardPaths::setTestModeEnabled(true);
    const auto original = QDir::currentPath();
    QDir().mkpath(original + "/.validation");
    QTemporaryDir data(original + "/.validation/awake-bridge-XXXXXX");
    if (!data.isValid()) return 1;
    seedStartupAccount(data.path());
    writeFile(data.path() + "/awakelauncher.cfg", "Language=en_US\nIgnoreJavaWizard=true\nAutomaticJavaDownload=true\nAutomaticJavaSwitch=true\nUserAskedAboutAutomaticJavaDownload=true\nProxyType=HTTP\nProxyAddr=127.0.0.1\nProxyPort=9\n");
    for (const auto& id : {QString("one"), QString("two")}) {
        const auto path = data.path() + "/instances/" + id;
        QDir().mkpath(path);
        writeFile(path + "/instance.cfg", "InstanceType=OneSix\nname=" + id.toUtf8() + "\niconKey=grass\n");
        writeFile(path + "/mmc-pack.json", R"({"formatVersion":1,"components":[{"uid":"net.minecraft","version":"1.21.8","important":true},{"uid":"net.fabricmc.fabric-loader","version":"0.16.14"}]})");
        if (id == "one") {
            QDir().mkpath(path + "/.minecraft/screenshots");
            QImage image(600, 400, QImage::Format_RGB32);
            image.fill(Qt::darkGreen);
            image.save(path + "/.minecraft/screenshots/fixture.png");
        }
    }
    qputenv("AWAKE_FRONTEND", "widgets");
    auto directory = (qEnvironmentVariableIsSet("AWAKE_TEST_RELATIVE_DATA_DIR") ?
        QDir(original).relativeFilePath(data.path()) : data.path()).toUtf8();
    char dataOption[] = "-d";
    char* appArgs[] = {argv[0], dataOption, directory.data(), nullptr};
    int appArgc = 3;
    int result = 1;
    {
        Application app(appArgc, appArgs);
        Q_INIT_RESOURCE(multimc);
        Q_INIT_RESOURCE(backgrounds);
        Q_INIT_RESOURCE(documents);
        Q_INIT_RESOURCE(awakelauncher);
        Q_INIT_RESOURCE(awake_translations);
        Q_INIT_RESOURCE(pe_light);
        Q_INIT_RESOURCE(shaders);
        QTimer temporaryWarning;
        temporaryWarning.setInterval(20);
        QObject::connect(&temporaryWarning, &QTimer::timeout, &app, [&] {
            if (app.status() == Application::Initialized) temporaryWarning.stop();
            else if (auto* warning = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                if (warning->text().startsWith("Your instance folder is in a temporary folder:")) warning->accept();
        });
        temporaryWarning.start();
        QTimer::singleShot(0, &app, [&] {
            AwakeWebBridgeTest test;
            QStringList arguments;
            for (int index = 0; index < argc; ++index) arguments.append(QString::fromLocal8Bit(argv[index]));
            const auto reportPath = original + "/AwakeWebBridge-results.txt";
            const bool captureReport = !arguments.contains("-o");
            if (captureReport) arguments << "-o" << reportPath + ",txt";
            result = QTest::qExec(&test, arguments);
            if (captureReport && result) {
                QFile report(reportPath);
                if (report.open(QIODevice::ReadOnly)) qCritical().noquote() << report.readAll();
            }
            app.quit();
        });
        app.exec();
    }
    QDir::setCurrent(original);
    return result;
}
#include "AwakeWebBridge_test.moc"
