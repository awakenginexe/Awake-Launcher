// SPDX-License-Identifier: GPL-3.0-only
#include "AwakeInstanceEditor.h"
#include "AwakeWebAssets.h"
#include "AwakeWebPolicy.h"
#include "Application.h"
#include "InstanceList.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "minecraft/Component.h"
#include "minecraft/mod/ModFolderModel.h"
#include "minecraft/mod/ResourcePackFolderModel.h"
#include "minecraft/mod/ShaderPackFolderModel.h"
#include "launch/LaunchTask.h"
#include "launch/LogModel.h"
#include "meta/Index.h"
#include "meta/VersionList.h"
#include "settings/SettingsObject.h"
#include "settings/Setting.h"
#include <QSet>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <cmath>

namespace Awake::Web {
namespace {
QVariantMap failure(const QString& message, const QString& field = {}) { return {{"ok", false}, {"error", message}, {"field", field}}; }
const QStringList sections{"overview", "log", "versions", "mods", "resourcepacks", "shaderpacks", "notes", "worlds", "screenshots", "settings", "otherlogs"};
const QHash<QString, QString> loaderUids{{"Vanilla", {}}, {"NeoForge", "net.neoforged"}, {"Forge", "net.minecraftforge"},
    {"Fabric", "net.fabricmc.fabric-loader"}, {"Quilt", "org.quiltmc.quilt-loader"}};
ResourceFolderModel* resources(MinecraftInstance* instance, const QString& section)
{
    if (section == "mods") return instance->loaderModList();
    if (section == "resourcepacks") return instance->resourcePackList();
    if (section == "shaderpacks") return instance->shaderPackList();
    return nullptr;
}
QString directory(MinecraftInstance* instance, const QString& section)
{
    if (auto* model = resources(instance, section)) return model->dir().absolutePath();
    if (section == "worlds") return QDir(instance->gameRoot()).filePath("saves");
    if (section == "screenshots") return QDir(instance->gameRoot()).filePath("screenshots");
    if (section == "otherlogs" || section == "log") return QDir(instance->gameRoot()).filePath("logs");
    if (section == "overview") return instance->gameRoot();
    return {};
}
QString readLog(const QString& path, int limit)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    if (file.size() > limit) file.seek(file.size() - limit);
    return QString::fromUtf8(file.read(limit));
}
QString currentLog(MinecraftInstance* instance, int limit = 64 * 1024)
{
    if (auto* task = instance->getLaunchTask()) return editorLogTail(task->getLogModel().get(), limit);
    const auto file = QDir(instance->gameRoot()).filePath("logs/latest.log");
    return QFileInfo(file).isSymLink() ? QString{} : readLog(file, limit);
}
bool safeFileId(const QString& id)
{
    return !id.isEmpty() && id.size() <= 255 && id != "." && id != ".." &&
        !id.contains('/') && !id.contains('\\') && !id.contains(':') && !id.contains(QChar::Null);
}
}

QString editorLogTail(LogModel* model, int limit)
{
    QStringList chunks;
    int remaining = limit;
    for (int i = model->rowCount() - 1; i >= 0 && remaining > 0; --i) {
        const auto line = model->data(model->index(i, 0), Qt::DisplayRole).toString();
        const auto chunk = (line.right(remaining) + '\n').right(remaining);
        chunks.append(chunk);
        remaining -= chunk.size();
    }
    std::reverse(chunks.begin(), chunks.end());
    return chunks.join(QString());
}

InstanceEditor::InstanceEditor(Assets* assets, QObject* parent) : QObject(parent), m_assets(assets) {}

void InstanceEditor::observe(QAbstractItemModel* model, const QString& id, const QString& section)
{
    if (!model || m_observed.contains(model)) return;
    m_observed.insert(model);
    const auto notify = [this, id, section] { emit changed(id, section); };
    connect(model, &QAbstractItemModel::modelReset, this, notify);
    connect(model, &QAbstractItemModel::rowsInserted, this, notify);
    connect(model, &QAbstractItemModel::rowsRemoved, this, notify);
    connect(model, &QAbstractItemModel::dataChanged, this, notify);
    connect(model, &QObject::destroyed, this, [this, model] { m_observed.remove(model); });
}

QVariantMap InstanceEditor::details(const QString& instanceId, const QString& section)
{
    auto* instance = APPLICATION->instances()->getInstanceById(instanceId);
    if (!instance) return failure(tr("This instance no longer exists."));
    if (!sections.contains(section)) return failure(tr("This editor page is not available."));
    QVariantList rows;
    QVariantMap result{{"ok", true}, {"name", instance->name()}, {"section", section}, {"running", instance->isRunning()}, {"canLaunch", instance->canLaunch()}};
    if (section == "notes") result.insert("text", instance->notes());
    else if (section == "log") result.insert("text", currentLog(instance));
    else if (section == "settings") {
        auto* settings = instance->settings();
        result.insert("jvmConfig", QVariantMap{
            {"local", QVariantMap{{"jvmPreset", settings->get("AwakeJvmPreset")},
                {"jvmArgs", settings->getSetting("JvmArgs")->Setting::get().toString()}}},
            {"global", QVariantMap{{"jvmPreset", APPLICATION->settings()->get("AwakeJvmPreset")},
                {"jvmArgs", APPLICATION->settings()->get("JvmArgs").toString()}}}});
        result.insert("settings", QVariantMap{{"minMemory", settings->get("MinMemAlloc").toInt()}, {"maxMemory", settings->get("MaxMemAlloc").toInt()},
            {"width", settings->get("MinecraftWinWidth").toInt()}, {"height", settings->get("MinecraftWinHeight").toInt()},
            {"fullscreen", settings->get("LaunchMaximized").toBool()}, {"overrideMemory", settings->get("OverrideMemory").toBool()}, {"overrideWindow", settings->get("OverrideWindow").toBool()},
            {"jvmArgs", settings->get("JvmArgs").toString()}, {"jvmPreset", instance->jvmPreset()},
            {"useGlobalJvmArgs", !settings->get("OverrideJavaArgs").toBool()}});
    } else if (section == "versions" || section == "overview") {
        const auto type = instance->getManagedPackType();
        if (instance->isManagedPack() && !instance->getManagedPackID().isEmpty() && QStringList{"flame", "modrinth", "atlauncher"}.contains(type)) {
            result.insert("pack", QVariantMap{{"provider", type == "flame" ? "curseforge" : type},
                {"name", instance->getManagedPackName()}, {"versionId", instance->getManagedPackVersionID()},
                {"versionName", instance->getManagedPackVersionName()},
                {"requiresLink", instance->settings()->get("AwakePackLinkRequired")},
                {"reminders", instance->settings()->get("AwakePackUpdateReminders")},
                {"skippedVersion", instance->settings()->get("AwakeSkippedPackVersion")}});
        }
        auto* profile = instance->getPackProfile();
        observe(profile, instanceId, "versions");
        for (int i = 0; i < profile->rowCount(); ++i) {
            const auto component = profile->getComponent(static_cast<size_t>(i));
            rows.append(QVariantMap{{"id", component->m_uid},
                                    {"name", component->getName()},
                                    {"detail", component->getVersion().isEmpty() ? component->m_version : component->getVersion()}});
        }
    } else if (auto* model = resources(instance, section)) {
        observe(model, instanceId, section);
        model->startWatching();
        for (int i = 0; i < qMin(model->rowCount(), 2000); ++i) {
            const auto& resource = model->at(i);
            rows.append(QVariantMap{{"id", resource.internalId()}, {"name", resource.name()},
                {"detail", QStringList{resource.version(), resource.getOriginalFileName(), resource.sizeStr()}.filter(QRegularExpression(".+")).join(" · ")},
                {"enabled", resource.enabled()}, {"status", resource.enabled() ? tr("Enabled") : tr("Disabled")}});
        }
    } else {
        const auto path = directory(instance, section);
        const QDir dir(path);
        const auto flags = section == "worlds" ? QDir::Dirs : QDir::Files;
        for (const auto& file : dir.entryInfoList(flags | QDir::NoDotAndDotDot | QDir::NoSymLinks | QDir::Readable, QDir::Name)) {
            if (rows.size() >= 500) break;
            if (section == "screenshots" && !QStringList{"png", "jpg", "jpeg", "webp"}.contains(file.suffix().toLower())) continue;
            if (section == "otherlogs" && !QStringList{"log", "txt", "gz"}.contains(file.suffix().toLower())) continue;
            rows.append(QVariantMap{{"id", file.fileName()}, {"name", file.fileName()}, {"detail", file.lastModified().toString("yyyy-MM-dd HH:mm")}});
        }
    }
    result.insert("rows", rows);
    return result;
}

QVariantMap InstanceEditor::command(const QString& instanceId, const QString& name, const QVariant& payload)
{
    auto* instance = APPLICATION->instances()->getInstanceById(instanceId);
    if (!instance) return failure(tr("This instance no longer exists."));
    static const QSet<QString> settingsCommands{"packReminder", "saveNotes", "saveSettings", "clearLog", "copyLog", "openFolder"};
    if (instance->isManagerShared() && !settingsCommands.contains(name)) return failure(tr("This pack's mods are managed in Awake Modpack Manager. Stop managing it there to change them here."));
    if (instance->isManagerLinked() && !instance->isManagerShared()) return failure(tr("Manage this workspace's mods and files in Awake Modpack Manager. Choose Java in Launcher settings."));
    const auto options = payload.toMap();
    const auto section = options.value("section").toString();
    if (name == "packReminder") {
        const auto choice = options.value("choice").toString();
        const auto version = options.value("version").toString();
        if (!QStringList{"disable", "reset", "skipVersion"}.contains(choice) || version.size() > 256 || version.contains(QChar::Null) ||
            (choice == "skipVersion" && version.isEmpty())) return failure(tr("Invalid modpack reminder choice."));
        if (choice == "skipVersion") instance->settings()->set("AwakeSkippedPackVersion", version);
        else {
            instance->settings()->set("AwakePackUpdateReminders", choice == "reset");
            if (choice == "reset") instance->settings()->set("AwakeSkippedPackVersion", "");
        }
    } else if (name == "saveNotes") {
        if (payload.metaType().id() != QMetaType::QString || payload.toString().size() > 1024 * 1024)
            return failure(tr("Notes must be text shorter than one megabyte."));
        instance->setNotes(payload.toString());
    } else if (name == "saveSettings") {
        if (instance->isRunning()) return failure(tr("Stop the game before changing its settings."), "overrideMemory");
        const QStringList numberKeys{"minMemory", "maxMemory", "width", "height"};
        const QStringList boolKeys{"overrideMemory", "overrideWindow", "fullscreen", "useGlobalJvmArgs"};
        if (payload.metaType().id() != QMetaType::QVariantMap || options.size() != 10)
            return failure(tr("Invalid game settings."), "overrideMemory");
        if (!preferenceAllowed("jvmArgs", options.value("jvmArgs"))) return failure(tr("JVM arguments must be text shorter than 8193 characters without null characters."), "jvmArgs");
        if (!preferenceAllowed("jvmPreset", options.value("jvmPreset"))) return failure(tr("Choose a supported JVM preset."), "jvmPreset");
        for (const auto& key : boolKeys) if (options.value(key).metaType().id() != QMetaType::Bool) return failure(tr("Invalid game setting switches."), key);
        for (const auto& key : numberKeys) {
            bool valid = false;
            const auto value = options.value(key);
            const auto number = value.toDouble(&valid);
            if (!valid || value.metaType().id() == QMetaType::QString || value.metaType().id() == QMetaType::Bool || !std::isfinite(number) || std::floor(number) != number)
                return failure(tr("Use a whole number for memory or window size."), key);
            const bool memory = key.endsWith("Memory");
            if (!options.value(memory ? "overrideMemory" : "overrideWindow").toBool()) continue;
            if (number < (memory ? 128 : 320) || number > (memory ? 1048576 : 16384))
                return failure(tr("Memory or window size is outside the supported range."), key);
        }
        if (options.value("overrideMemory").toBool() && options.value("minMemory").toInt() > options.value("maxMemory").toInt()) return failure(tr("Minimum memory cannot exceed maximum memory."), "minMemory");
        auto* settings = instance->settings();
        settings->set("OverrideMemory", options.value("overrideMemory"));
        settings->set("OverrideWindow", options.value("overrideWindow"));
        const bool overrideArgs = !options.value("useGlobalJvmArgs").toBool();
        settings->set("OverrideJavaArgs", overrideArgs);
        if (overrideArgs) {
            settings->set("AwakeJvmPreset", options.value("jvmPreset"));
            settings->set("JvmArgs", options.value("jvmArgs"));
        }
        if (options.value("overrideMemory").toBool()) {
            settings->set("MinMemAlloc", options.value("minMemory"));
            settings->set("MaxMemAlloc", options.value("maxMemory"));
        }
        if (options.value("overrideWindow").toBool()) {
            settings->set("MinecraftWinWidth", options.value("width"));
            settings->set("MinecraftWinHeight", options.value("height"));
            settings->set("LaunchMaximized", options.value("fullscreen"));
        }
    } else if (name == "clearLog" || name == "copyLog") {
        if (name == "copyLog") QApplication::clipboard()->setText(currentLog(instance, 1024 * 1024));
        else if (auto* task = instance->getLaunchTask()) task->getLogModel()->clear();
        else return failure(tr("There is no active console to clear. Saved log files are kept."));
    } else if (name == "openFolder") {
        if (!sections.contains(section)) return failure(tr("Unknown content folder."));
        const auto path = directory(instance, section);
        if (path.isEmpty()) return failure(tr("This page does not have a content folder."));
        QDir().mkpath(path);
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path))) return failure(tr("The folder could not be opened."));
    } else if (name == "refreshFiles") {
        auto* model = resources(instance, section);
        if (!model) return failure(tr("This page does not contain editable files."));
        model->startWatching();
        model->update();
    } else if (name == "toggleMod" || name == "removeFile") {
        if (instance->isRunning()) return failure(tr("Stop the game before changing its files."));
        const auto contentSection = name == "toggleMod" ? QString("mods") : section;
        auto* model = resources(instance, contentSection);
        const auto id = options.value("id").toString();
        if (!model || !safeFileId(id)) return failure(tr("Invalid content selection."));
        int index = -1;
        for (int i = 0; i < model->rowCount(); ++i) if (model->at(i).internalId() == id) { index = i; break; }
        if (index < 0) return failure(tr("This file is no longer in the instance."));
        if (name == "toggleMod") {
            if (options.value("enabled").metaType().id() != QMetaType::Bool) return failure(tr("Choose whether the mod should be enabled."));
            if (!model->setResourceEnabled({model->index(index, 0)}, options.value("enabled").toBool() ? EnableAction::ENABLE : EnableAction::DISABLE))
                return failure(tr("The mod could not be changed."));
        } else if (!model->deleteResources({model->index(index, 0)})) return failure(tr("The selected file could not be removed."));
    } else if (name == "setGameVersion") {
        if (instance->isRunning()) return failure(tr("Stop the game before changing its version."));
        if (instance->isManagedPack()) return failure(tr("This modpack chooses its own versions. Update the modpack instead."));
        const auto minecraft = options.value("minecraft").toString();
        const auto loader = options.value("loader").toString();
        if (!loaderUids.contains(loader)) return failure(tr("Choose a supported mod loader."));
        const auto minecraftList = APPLICATION->metadataIndex()->get("net.minecraft");
        if (!minecraftList->isLoaded() || !minecraftList->hasVersion(minecraft)) return failure(tr("Choose a Minecraft version from the list."));
        if (m_versionChange || instance->getPackProfile()->getCurrentTask()) return failure(tr("This instance is already changing versions."));
        changeGameVersion(instanceId, minecraft, loaderUids.value(loader));
        return {{"ok", true}, {"pending", true}};
    } else if (name == "addFiles") {
        if (instance->isRunning()) return failure(tr("Stop the game before adding files."));
        if (!resources(instance, section) || m_contentDialogActive) return failure(tr("Finish the current file selection first."));
        m_contentDialogActive = true;
        emit modalChanged(true);
        QTimer::singleShot(0, this, [this, instanceId, section] {
            const auto files = QFileDialog::getOpenFileNames(QApplication::activeWindow(), tr("Add files to the instance"), {},
                section == "mods" ? tr("Mods (*.jar *.zip)") : tr("Packs (*.zip)"));
            auto* target = APPLICATION->instances()->getInstanceById(instanceId);
            bool failed = false;
            if (target && !target->isRunning()) {
                auto* model = resources(target, section);
                for (const auto& file : files) {
                    const auto info = QFileInfo(file);
                    if (QFileInfo(model->dir().filePath(info.fileName())).exists() ||
                        QFileInfo(model->dir().filePath(info.fileName() + ".disabled")).exists() || !model->installResource(file)) failed = true;
                }
                model->update();
            } else if (!files.isEmpty()) failed = true;
            m_contentDialogActive = false;
            emit modalChanged(false);
            emit changed(instanceId, section);
            if (failed) emit this->failed(tr("Some files could not be added. Files already in this instance were kept. Check the file names and try again."));
        });
        return {{"ok", true}, {"pending", true}};
    } else if (name == "openAdvanced") {
        static const QHash<QString, QString> pages{{"overview", "version"}, {"versions", "version"}, {"mods", "mods"},
            {"resourcepacks", "resourcepacks"}, {"shaderpacks", "shaderpacks"}, {"worlds", "worlds"}, {"screenshots", "screenshots"},
            {"settings", "settings"}, {"java", "settings"}, {"memory", "settings"}, {"notes", "notes"}, {"log", "console"}, {"otherlogs", "logs"}, {"servers", "servers"}};
        if (!pages.contains(section)) return failure(tr("Unknown advanced page."));
        const auto page = pages.value(section);
        QTimer::singleShot(0, this, [instanceId, page] {
            if (auto* target = APPLICATION->instances()->getInstanceById(instanceId)) APPLICATION->showInstanceWindow(target, page);
        });
    } else return failure(tr("This editor action is not available."));
    emit changed(instanceId, section);
    return {{"ok", true}};
}

void InstanceEditor::changeGameVersion(const QString& instanceId, const QString& minecraft, const QString& loaderUid)
{
    m_versionChange = true;
    // "versionChange" tells the editor the whole run is over; component edits along the way already report "versions".
    const auto finish = [this, instanceId](const QString& error) {
        m_versionChange = false;
        if (!error.isEmpty()) emit failed(error);
        emit changed(instanceId, "versionChange");
    };
    // Prism's resolver moves the loader and its mappings along with an important Minecraft change, so only the loader choice is ours.
    const auto apply = [this, instanceId, minecraft, loaderUid, finish] {
        auto* instance = APPLICATION->instances()->getInstanceById(instanceId);
        if (!instance || instance->isRunning()) return finish(tr("Stop the game before changing its version."));
        auto* profile = instance->getPackProfile();
        QString loaderVersion;
        if (!loaderUid.isEmpty()) {
            const auto recommended = APPLICATION->metadataIndex()->get(loaderUid)->getRecommendedForMinecraft(minecraft);
            if (!recommended) return finish(tr("This mod loader has no build for Minecraft %1.").arg(minecraft));
            loaderVersion = recommended->descriptor();
        }
        for (const auto& uid : loaderUids)
            if (!uid.isEmpty() && uid != loaderUid && profile->getComponent(uid)) profile->remove(uid);
        if (!loaderUid.isEmpty()) profile->setComponentVersion(loaderUid, loaderVersion);
        if (profile->getComponentVersion("net.minecraft") != minecraft) profile->setComponentVersion("net.minecraft", minecraft, true);
        else profile->resolve(Net::Mode::Online);
        const auto report = [instanceId, finish](const QString& failure) {
            QStringList problems;
            if (!failure.isEmpty()) problems.append(failure);
            if (auto* target = APPLICATION->instances()->getInstanceById(instanceId)) {
                auto* components = target->getPackProfile();
                for (int i = 0; i < components->rowCount(); ++i)
                    for (const auto& problem : components->getComponent(static_cast<size_t>(i))->getProblems())
                        if (problem.m_severity == ProblemSeverity::Error) problems.append(problem.m_description);
            }
            finish(problems.join('\n'));
        };
        const auto update = profile->getCurrentTask();
        if (!update) return report({});
        connect(update.get(), &Task::finished, this, [report, resolver = update.get()] {
            if (resolver->wasSuccessful()) report({});
            else report(resolver->failReason().isEmpty() ? tr("The new version could not be installed.") : resolver->failReason());
        });
    };
    const auto list = loaderUid.isEmpty() ? nullptr : APPLICATION->metadataIndex()->get(loaderUid);
    if (!list || list->isLoaded()) return apply();
    m_versionLoad = list->getLoadTask();
    if (!m_versionLoad) return finish(tr("Mod loader versions are unavailable right now."));
    connect(m_versionLoad.get(), &Task::finished, this, [this, apply, finish] {
        const auto loaded = m_versionLoad && m_versionLoad->wasSuccessful();
        const auto reason = m_versionLoad ? m_versionLoad->failReason() : QString();
        m_versionLoad.reset();
        if (loaded) apply();
        else finish(reason.isEmpty() ? tr("Mod loader versions could not be downloaded.") : reason);
    });
    if (!m_versionLoad->isRunning()) m_versionLoad->start();
}
}
