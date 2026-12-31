// SPDX-License-Identifier: GPL-3.0-only
#include <QAction>
#include <QBuffer>
#include <QCheckBox>
#include <QDialog>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFontInfo>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QVBoxLayout>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QPushButton>
#include <memory>
#include "Application.h"
#include "BuildConfig.h"
#include "updater/AwakeUpdateChecker.h"
#include "HardwareInfo.h"
#include "LaunchController.h"
#include "minecraft/auth/AccountList.h"
#include "InstanceList.h"
#include "minecraft/MinecraftInstance.h"
#include "awake/web/AwakeWebAssets.h"
#include "awake/web/AwakeWebBridge.h"
#include "awake/web/AwakeWebEngine.h"
#include "awake/web/AwakeWebShell.h"
#include "settings/SettingsObject.h"
#include "translations/TranslationsModel.h"
#include "ui/MainWindow.h"
#include "ui/InstanceWindow.h"
#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

class AwakeWebShellTest : public QObject {
    Q_OBJECT
    MainWindow* window = nullptr;
    Awake::Web::Shell* shell = nullptr;
    QWidget* view = nullptr;
    Awake::Web::Bridge* bridge = nullptr;
    QUrl folderUrl;
    QVariant evaluate(const QString& code)
    {
        auto result = std::make_shared<QVariant>();
        QEventLoop loop;
        const QPointer<QEventLoop> guardedLoop(&loop);
        QTimer timeout;
        timeout.setSingleShot(true);
        connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        shell->engine()->runScript(code, [result, guardedLoop](const QVariant& value) {
            *result = value;
            if (guardedLoop) guardedLoop->quit();
        });
        timeout.start(5000);
        loop.exec();
        return *result;
    }
    bool thumbnailsHavePixels(const QString& selector, int count)
    {
        return evaluate(QString(R"JS((() => {
            const images = [...document.querySelectorAll('%1')];
            return images.length === %2 && images.every(image => {
                if (!(image instanceof HTMLImageElement) || !image.complete || !image.naturalWidth) return false;
                const canvas = document.createElement('canvas');
                canvas.width = image.naturalWidth; canvas.height = image.naturalHeight;
                const context = canvas.getContext('2d', { willReadFrequently: true });
                context.drawImage(image, 0, 0);
                return context.getImageData(0, 0, canvas.width, canvas.height).data.some((value, index) => index % 4 === 3 && value > 0);
            });
        })())JS").arg(selector).arg(count)).toBool();
    }
    void findFrontend()
    {
        shell = window->findChild<Awake::Web::Shell*>("awakeWebShell");
        QVERIFY(shell);
        view = window->findChild<QWidget*>("awakeWebView");
        bridge = window->findChild<Awake::Web::Bridge*>();
        QVERIFY(view && bridge);
    }
    // Only the WebView2 engine keeps the window edges above the page.
#ifdef AWAKE_WEBVIEW2
    static constexpr bool webView2 = true;
#else
    static constexpr bool webView2 = false;
#endif
    // Ends the browser this test itself started, never one that belongs to another application.
    static int killOwnBrowser()
    {
        const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        PROCESSENTRY32W entry{sizeof(PROCESSENTRY32W)};
        int killed = 0;
        for (auto more = Process32FirstW(snapshot, &entry); more; more = Process32NextW(snapshot, &entry)) {
            if (entry.th32ParentProcessID != GetCurrentProcessId() || _wcsicmp(entry.szExeFile, L"msedgewebview2.exe")) continue;
            const auto process = OpenProcess(PROCESS_TERMINATE, FALSE, entry.th32ProcessID);
            killed += TerminateProcess(process, 1) ? 1 : 0;
            CloseHandle(process);
        }
        CloseHandle(snapshot);
        return killed;
    }
    void open(const QString& page) { evaluate(QString("document.querySelector('.rail [data-page=%1]').click()").arg(page)); }
    // Counts page timers that ran while the browser was suspended; a frozen page runs none.
    int ticksWhileSuspended(const std::function<void()>& suspend, const std::function<void()>& resume)
    {
        evaluate("window.__ticks = 0; window.__timer = setInterval(() => window.__ticks++, 20); 0");
        QTest::qWait(200);
        suspend();
        QTest::qWait(2000);
        resume();
        const auto ticks = evaluate("window.__ticks").toInt();
        evaluate("clearInterval(window.__timer); 0");
        return ticks;
    }
   private slots:
    void recordFolder(const QUrl& url) { folderUrl = url; }
    void initTestCase()
    {
        QTRY_COMPARE_WITH_TIMEOUT(APPLICATION->status(), Application::Initialized, 15000);
        window = APPLICATION->showMainWindow(false);
        auto* startup = window->findChild<QLabel*>("awakeStartupSkeleton");
        QVERIFY(startup && startup->text().isEmpty() && !startup->pixmap().isNull());
        findFrontend();
        QTRY_VERIFY_WITH_TIMEOUT(view->isVisible(), 20000);
        QTRY_COMPARE(evaluate("document.querySelectorAll('.instance-select').length").toInt(), 2);
        QCOMPARE(evaluate("location.href").toString(), QString("awake://ui/"));
    }
    void rendererUsesTheGraphicsAdapter()
    {
        const auto renderer = evaluate(R"JS((() => {
            const gl = document.createElement('canvas').getContext('webgl');
            const info = gl?.getExtension('WEBGL_debug_renderer_info');
            return info ? gl.getParameter(info.UNMASKED_RENDERER_WEBGL) : '';
        })())JS").toString();
        qInfo() << "Frontend graphics adapter:" << renderer;
        if (renderer.isEmpty() || renderer.contains("SwiftShader") || renderer.contains("Basic Render"))
            QSKIP("This machine has no hardware graphics adapter");
        QVERIFY(renderer.contains("Direct3D11"));
    }
    void thumbnailReadbackChecksImagePixelsWithoutDisplay()
    {
        auto cleanup = qScopeGuard([&] { evaluate("document.querySelectorAll('.thumbnail-readback-fixture').forEach(image => image.remove())"); });
        evaluate(R"JS((() => {
            const canvas = document.createElement('canvas'); canvas.width = 4; canvas.height = 4;
            const context = canvas.getContext('2d', { willReadFrequently: true }); context.fillStyle = 'red'; context.fillRect(0, 0, 4, 4);
            for (const id of ['filled', 'empty']) {
                if (id === 'empty') context.clearRect(0, 0, 4, 4);
                const image = document.createElement('img'); image.id = 'thumbnail-' + id;
                image.className = 'thumbnail-readback-fixture'; image.hidden = true;
                image.src = canvas.toDataURL(); document.body.append(image);
            }
        })())JS");
        QTRY_VERIFY(thumbnailsHavePixels("#thumbnail-filled", 1));
        QTRY_VERIFY(evaluate("document.querySelector('#thumbnail-empty').complete && document.querySelector('#thumbnail-empty').naturalWidth > 0").toBool());
        QVERIFY(!thumbnailsHavePixels("#thumbnail-empty", 1));
        QVERIFY(!thumbnailsHavePixels("#thumbnail-filled", 9));
    }
    void skinsPageRendersWithSoftwarePreview()
    {
        if (QGuiApplication::platformName() == "offscreen")
            QSKIP("Animated canvas preview requires a displayed WebEngine compositor");
        auto accounts = APPLICATION->accounts();
        auto previous = accounts->defaultAccount();
        auto account = MinecraftAccount::createBlankMSA();
        account->accountData()->minecraftProfile.name = "Skin preview fixture";
        account->accountData()->minecraftProfile.id = "c0123456789abcdef0123456789abcdef";
        account->accountData()->yggdrasilToken.token = "private-skin-ui-fixture";
        Cape cape{"cape-fixture", {}, "Test cape", {}};
        QImage capeImage(64, 32, QImage::Format_ARGB32); capeImage.fill(Qt::cyan);
        for (int y = 1; y < 17; ++y)
            for (int x = 1; x < 11; ++x) capeImage.setPixelColor(x, y, QColor(255, 128, 0));
        QBuffer capeBytes(&cape.data); QVERIFY(capeBytes.open(QIODevice::WriteOnly)); QVERIFY(capeImage.save(&capeBytes, "PNG"));
        account->accountData()->minecraftProfile.capes.insert(cape.id, cape);
        account->accountData()->minecraftProfile.currentCape = cape.id;
        QFile texture(":/awake-skins/wide/steve.png");
        QVERIFY(texture.open(QIODevice::ReadOnly));
        account->accountData()->minecraftProfile.skin.data = texture.readAll();
        account->accountData()->minecraftProfile.skin.variant = "CLASSIC";
        accounts->addAccount(account);
        accounts->setDefaultAccount(account);
        const auto size = window->size();
        auto cleanup = qScopeGuard([&] {
            open("library");
            for (int i = 0; i < accounts->count(); ++i)
                if (accounts->at(i) == account) { accounts->removeAccount(accounts->index(i, 0)); break; }
            accounts->setDefaultAccount(previous);
            window->resize(size);
        });
        window->resize(1320, 780);
        window->raise();
        window->activateWindow();
        bridge->scheduleState();
        QTRY_VERIFY(evaluate("Boolean(document.querySelector('.account-head')?.complete && document.querySelector('.account-head')?.naturalWidth === 8)").toBool());
        open("skins");
        QTRY_COMPARE(evaluate("document.querySelectorAll('.skin-default-grid .skin-default').length").toInt(), 9);
        QCOMPARE(window->minimumSize(), QSize(960, 600));
        QTRY_VERIFY(evaluate("Boolean(document.querySelector('.skin-canvas')?.dataset.yaw)").toBool());
        QCOMPARE(evaluate("[...document.querySelectorAll('.skin-actions button')].map(button => button.textContent.trim()).join('|')").toString(), QString("Save locally|Discard changes|Reset to Minecraft default|Apply to account"));
        QSignalSpy skinRequests(bridge, &Awake::Web::Bridge::catalogFinished);
        const auto currentPixels = evaluate("document.querySelector('.skin-canvas').toDataURL()").toString();
        evaluate("document.querySelector('.skin-default-grid .skin-default').click(); document.querySelector('.skin-cape-choice').click()");
        QTRY_VERIFY(!evaluate("document.querySelector('.skin-apply').disabled").toBool());
        evaluate("document.querySelector('.skin-reset-current').click()");
        QTRY_VERIFY(evaluate("document.querySelector('.skin-apply').disabled").toBool());
        QTRY_COMPARE(evaluate("document.querySelector('.skin-canvas').toDataURL()").toString(), currentPixels);
        QVERIFY(evaluate("document.querySelectorAll('.skin-cape-choice')[1].getAttribute('aria-pressed') === 'true'").toBool());
        evaluate("document.querySelector('.skin-reset-minecraft').click()");
        QTRY_VERIFY(!evaluate("document.querySelector('.skin-apply').disabled").toBool());
        QVERIFY(evaluate("document.querySelector('.skin-feedback').textContent.includes('Apply to account')").toBool());
        QVERIFY(evaluate("document.querySelector('.skin-cape-image').style.backgroundImage.includes('awake://ui/images/')").toBool());
        evaluate("document.querySelector('.skin-reset-current').click()");
        QTRY_VERIFY(evaluate("document.querySelector('.skin-apply').disabled").toBool());
        QCOMPARE(skinRequests.count(), 0);
        if (qEnvironmentVariableIsSet("AWAKE_SKIN_MEASURE")) {
            QFile styles(qEnvironmentVariable("AWAKE_SKIN_STYLE"));
            if (styles.open(QIODevice::ReadOnly)) {
                const auto css = styles.read(4096).toBase64();
                evaluate(QString("(() => {const style=document.createElement('style');style.textContent=atob('%1');document.head.append(style)})()").arg(QString::fromLatin1(css)));
            }
            QTest::qWait(400);
            for (const auto& mode : {QString("idle"), QString("scroll")}) {
                evaluate(QString(R"JS((() => {
                    const scroller = document.querySelector('.skin-tools').scrollHeight > document.querySelector('.skin-tools').clientHeight ? document.querySelector('.skin-tools') : document.querySelector('.skins-body');
                    window.__skinFrames = { done:false, deltas:[] };
                    let start, last;
                    requestAnimationFrame(function frame(now) {
                        start ??= now;
                        if (last) window.__skinFrames.deltas.push(now - last);
                        last = now;
                        if ('%1' === 'scroll') scroller.scrollTop = (scroller.scrollHeight - scroller.clientHeight) * (0.5 - 0.5 * Math.cos((now - start) / 1000 * Math.PI));
                        if (now - start < 1600) requestAnimationFrame(frame);
                        else { scroller.scrollTop = 0; window.__skinFrames.done = true; }
                    });
                })())JS").arg(mode));
                QTRY_VERIFY_WITH_TIMEOUT(evaluate("window.__skinFrames.done").toBool(), 10000);
                qInfo().noquote() << "Skin scroll frames" << mode << evaluate("JSON.stringify((() => {const values=window.__skinFrames.deltas.sort((a,b)=>a-b);return {frames:values.length,p95:values[Math.floor(values.length*.95)],max:values.at(-1)}})())").toString();
            }
        }
        QVERIFY(evaluate("document.querySelector('.skin-apply').disabled").toBool());
        evaluate("document.querySelector('.skin-default-grid .skin-default').click()");
        QTRY_VERIFY(evaluate("document.querySelector('.skin-apply').disabled").toBool());
        const auto before = evaluate("document.querySelector('.skin-canvas').dataset.yaw").toString();
        const auto pixelsBefore = evaluate("document.querySelector('.skin-canvas').toDataURL()").toString();
        evaluate("document.querySelector('.skin-stage').dispatchEvent(new KeyboardEvent('keydown', {key:'ArrowRight', bubbles:true}))");
        QTRY_VERIFY(evaluate("document.querySelector('.skin-canvas').dataset.yaw").toString() != before);
        QTRY_VERIFY(evaluate("document.querySelector('.skin-canvas').toDataURL()").toString() != pixelsBefore);
        evaluate("document.querySelector('#skin-account').click()");
        QTRY_VERIFY(evaluate("[...document.querySelectorAll('.select-menu [role=option] img')].every(image => image.complete && image.naturalWidth === 8)").toBool());
        QVERIFY(evaluate("document.querySelectorAll('.select-menu [role=option] img').length === document.querySelectorAll('.select-menu [role=option]').length").toBool());
        evaluate("document.querySelector('#skin-account').dispatchEvent(new KeyboardEvent('keydown', {key:'Escape',bubbles:true}))");
        QTRY_VERIFY(!evaluate("Boolean(document.querySelector('.select-menu'))").toBool());
        const auto canvasBeforeScroll = evaluate("document.querySelector('.skin-canvas').getBoundingClientRect().top").toDouble();
        evaluate("document.querySelector('.skin-tools').scrollTop = document.querySelector('.skin-tools').scrollHeight");
        QCOMPARE(evaluate("document.querySelector('.skin-canvas').getBoundingClientRect().top").toDouble(), canvasBeforeScroll);
        QCOMPARE(evaluate("document.querySelectorAll('.skin-cape-choice').length").toInt(), 2);
        QVERIFY(evaluate("document.querySelector('.skin-cape-image').style.backgroundImage.startsWith('url(\"awake://ui/images/')").toBool());
        QCOMPARE(evaluate("getComputedStyle(document.querySelector('.skin-cape-image')).backgroundPosition").toString(), QString("-4px -4px"));
        evaluate("for (let i=0;i<13;i++) document.querySelector('.skin-stage').dispatchEvent(new KeyboardEvent('keydown', {key:'ArrowRight', bubbles:true}))");
        QTRY_VERIFY(evaluate(R"JS((() => {
            const canvas = document.querySelector('.skin-canvas');
            const pixels = canvas.getContext('2d').getImageData(0,0,canvas.width,canvas.height).data;
            let orange = 0;
            for (let i=0;i<pixels.length;i+=4) if (pixels[i]===255 && pixels[i+1]===128 && pixels[i+2]===0) orange++;
            return orange > 1000;
        })())JS").toBool());
        QCOMPARE(evaluate("document.querySelectorAll('[data-skin-part]').length").toInt(), 7);
        const auto capePixels = evaluate("document.querySelector('.skin-canvas').toDataURL()").toString();
        evaluate("document.querySelector('[data-skin-part=cape]').click()");
        QTRY_VERIFY(evaluate("document.querySelector('.skin-canvas').toDataURL()").toString() != capePixels);
        QVERIFY(evaluate("document.querySelector('.skin-apply').disabled").toBool());
        evaluate("document.querySelector('[data-skin-part=cape]').click()");
        QTRY_COMPARE(evaluate("document.querySelector('.skin-canvas').toDataURL()").toString(), capePixels);
        evaluate("document.querySelector('.skin-cape-choice').click()");
        QTRY_VERIFY(!evaluate("document.querySelector('.skin-apply').disabled").toBool());
        evaluate("document.querySelectorAll('.skin-cape-choice')[1].click()");
        QTRY_VERIFY(evaluate("document.querySelector('.skin-apply').disabled").toBool());
        QTRY_COMPARE(evaluate("getComputedStyle(document.querySelector('.skin-apply')).boxShadow").toString(), QString("none"));
        evaluate("document.querySelector('.skin-tools').scrollTop = 0");
        evaluate("[...document.querySelectorAll('.skin-model-options button')].find(button => button.textContent.trim() === 'Slim').click()");
        evaluate("document.querySelector('.skin-default-grid .skin-default').click()");
        QTRY_COMPARE(evaluate("document.querySelector('.skin-canvas').dataset.variant").toString(), QString("SLIM"));
        QTRY_VERIFY(!evaluate("document.querySelector('.skin-apply').disabled").toBool());
        QTRY_VERIFY(thumbnailsHavePixels(".skin-default-grid .skin-thumbnail-canvas", 9));
        evaluate("document.querySelector('.skin-local-save button').click()");
        QTRY_VERIFY(evaluate("document.querySelectorAll('.skin-library-grid .skin-default').length === 2").toBool());
        QTRY_VERIFY(thumbnailsHavePixels(".skin-library-grid .skin-default:not(.skin-current) .skin-thumbnail-canvas", 1));
        evaluate("document.querySelector('.skin-stage').dispatchEvent(new KeyboardEvent('keydown', {key:'Home', bubbles:true})); document.querySelector('[data-skin-part=body-overlay]').click()");
        open("library");
        QTRY_VERIFY(evaluate("document.querySelector('.launcher').dataset.page === 'library'").toBool());
    }
    void startupKeepsSuspendedRendererFrozen()
    {
        QWidget host;
        auto* shell = new Awake::Web::Shell(&host);
        auto* native = new Awake::Web::Bridge(shell->assets(), [](const QString&) { return true; },
            [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; }, shell);
        host.show();
        shell->show();
        shell->start(native);
        shell->setSuspended(true);
        QTRY_VERIFY_WITH_TIMEOUT(shell->isReady(), 20000);
        const auto previous = std::exchange(this->shell, shell);
        auto restore = qScopeGuard([&] { this->shell = previous; });
        shell->setSuspended(false);
        QTRY_COMPARE(evaluate("document.visibilityState").toString(), QString("visible"));
        QTRY_COMPARE(evaluate("document.querySelectorAll('.instance-select').length").toInt(), 2);
        const auto ticks = ticksWhileSuspended([&] { shell->setSuspended(true); }, [&] { shell->setSuspended(false); });
        QVERIFY2(ticks > 0 && ticks < 60, qPrintable(QString::number(ticks)));
        host.close();
        window->activateWindow();
    }
    void browserSelectionAndPersistentPreference()
    {
        evaluate("document.querySelector('.instance-item[data-id=one] .instance-select').click()");
        QTRY_COMPARE(APPLICATION->settings()->get("SelectedInstance").toString(), QString("one"));
        QTRY_VERIFY(evaluate("document.querySelector('.instance-page[data-id=one] #play') !== null").toBool());
        const QString cover = "(() => { const image = document.querySelector('%1'); return Boolean(image?.complete && image.naturalWidth > 0 && image.currentSrc.startsWith('awake://ui/covers/')); })()";
        QTRY_VERIFY(evaluate(cover.arg(".hero-image")).toBool());
        evaluate("window.__cover = document.querySelector('.hero-image')");
        bridge->scheduleState();
        QTest::qWait(500);
        QVERIFY(evaluate("window.__cover === document.querySelector('.hero-image') && window.__cover.complete").toBool());
        evaluate("document.querySelector('.back-button').click()");
        QTRY_VERIFY(evaluate(cover.arg(".instance-item[data-id=one] .cover-image")).toBool());
        // Without a screenshot the native side draws a landscape.
        QTRY_VERIFY(evaluate(cover.arg(".instance-item[data-id=two] .cover-image")).toBool());
        evaluate("document.querySelector('.instance-item[data-id=one] .pin-toggle').click()");
        QTRY_COMPARE(APPLICATION->settings()->get("AwakePinnedInstances").toStringList().size(), 1);
        open("settings");
        QTRY_VERIFY(evaluate("document.querySelector('.settings-tab-btn[data-tab=appearance]') !== null").toBool());
        evaluate("document.querySelector('.settings-tab-btn[data-tab=appearance]').click()");
        QTRY_VERIFY(evaluate("document.querySelector('#reduce-motion') !== null").toBool());
        evaluate("document.querySelector('#reduce-motion').click()");
        QTRY_VERIFY(APPLICATION->settings()->get("AwakeReduceMotion").toBool());
        QTRY_VERIFY(evaluate("document.querySelector('.launcher').classList.contains('reduced-motion')").toBool());
        QCOMPARE(APPLICATION->instances()->count(), 2);
        open("library");
    }
    void updateCheckThroughNativeBridge()
    {
        auto* checker = APPLICATION->awakeUpdateChecker();
        QVERIFY(checker);
        QVERIFY(window->webFrontendActive());
        checker->setAutomaticallyChecksForUpdates(false);
        const auto response = bridge->invokeAction("checkForUpdates", "");
        QVERIFY(response.value("ok").toBool());
        QTRY_COMPARE_WITH_TIMEOUT(checker->state().value("status").toString(), "error", 5000);
        QTRY_VERIFY(evaluate("document.querySelector('.update-dialog') !== null").toBool());
        QCOMPARE(evaluate("document.querySelector('.update-versions dd').textContent.trim()").toString(), checker->state().value("currentVersion").toString());
        QTRY_VERIFY(evaluate("document.querySelector('.instance-select').closest('[inert]') !== null").toBool());
        evaluate("document.querySelector('.update-dialog .dialog-close').click()");
        QTRY_VERIFY(evaluate("document.querySelector('.update-dialog') === null").toBool());
    }
    void creationFailuresKeepTechnicalDetails()
    {
        {
            const QString loader = "Fabric";
            QSignalSpy failures(bridge, &Awake::Web::Bridge::operationFailed);
            const auto payload = QJsonDocument(QJsonObject{{"name", "Failure fixture"}, {"version", "1.21.8"}, {"loader", loader}}).toJson();
            QVERIFY(bridge->invokeAction("createQuick", QString::fromUtf8(payload)).value("ok").toBool());
            QTRY_VERIFY_WITH_TIMEOUT(!failures.isEmpty(), 10000);
            const auto detail = failures.last().at(1).toString();
            QVERIFY(detail.contains("1.21.8"));
            QVERIFY(detail.contains('\n'));
            QVERIFY(detail.contains("Proxy connection refused"));
            QTRY_VERIFY(evaluate("document.querySelector('.operation-error pre')?.textContent.includes('1.21.8')").toBool());
            evaluate("document.querySelector('.dismiss-error').click()");
            QTRY_VERIFY(evaluate("document.querySelector('.operation-error') === null").toBool());
        }
    }
    void windowEdgesStayResizable()
    {
        if (!webView2) QSKIP("Only the WebView2 engine keeps the window edges above the page");
        window->showNormal();
        QTest::qWait(100);
        const auto hwnd = HWND(window->winId());
        RECT box;
        QVERIFY(GetWindowRect(hwnd, &box));
        const auto hit = [&](long x, long y) {
            const auto target = WindowFromPoint({x, y});
            return target == hwnd || IsChild(hwnd, target) ? SendMessageW(target, WM_NCHITTEST, 0, MAKELPARAM(x, y)) : LRESULT(HTNOWHERE);
        };
        const auto middleX = (box.left + box.right) / 2, middleY = (box.top + box.bottom) / 2;
        if (!IsChild(hwnd, WindowFromPoint({middleX, middleY})) && WindowFromPoint({middleX, middleY}) != hwnd) QSKIP("Another window covers the launcher");
        QCOMPARE(hit(box.left + 1, middleY), LRESULT(HTLEFT));
        QCOMPARE(hit(box.right - 2, middleY), LRESULT(HTRIGHT));
        QCOMPARE(hit(middleX, box.bottom - 2), LRESULT(HTBOTTOM));
        QCOMPARE(hit(box.right - 2, box.bottom - 2), LRESULT(HTBOTTOMRIGHT));
        QCOMPARE(hit(middleX, middleY), LRESULT(HTCLIENT));
    }
    void nativeSearchShortcut()
    {
        window->activateWindow();
        QTRY_VERIFY(window->isActiveWindow());
        view->setFocus();
        QTest::keyClick(view, Qt::Key_F, Qt::ControlModifier);
        QTRY_COMPARE(evaluate("document.activeElement.id").toString(), QString("instance-search"));
        // From another page the shortcut leads back to the library first.
        open("settings");
        QTRY_VERIFY(evaluate("document.querySelector('.settings-page') !== null").toBool());
        view->setFocus();
        QTest::keyClick(view, Qt::Key_F, Qt::ControlModifier);
        QTRY_COMPARE(evaluate("document.querySelector('.launcher').dataset.page + '/' + document.activeElement.id").toString(), QString("library/instance-search"));
    }
    void javaPickerUsesNativeSettings()
    {
        open("settings");
        QTRY_VERIFY(evaluate("document.querySelector('.settings-page') !== null").toBool());
        evaluate("document.querySelector('.settings-tab-btn[data-tab=java]').click()");
        QTRY_COMPARE(evaluate("document.querySelectorAll('.java-option').length").toInt(), 8);
        evaluate("document.querySelector('[data-java-profile=zulu]').click()");
        QTRY_COMPARE(APPLICATION->settings()->get("AwakeJavaProfile").toString(), QString("zulu"));
        QVERIFY(APPLICATION->settings()->get("AutomaticJavaDownload").toBool());
        evaluate("document.querySelector('[data-java-profile=awake]').click()");
        QTRY_COMPARE(APPLICATION->settings()->get("AwakeJavaProfile").toString(), QString("awake"));
        open("library");
        QTRY_VERIFY(evaluate("document.querySelector('.launcher').dataset.page === 'library'").toBool());
    }
    void themedJvmMenuUsesNativePreferences()
    {
        const auto previousPreset = APPLICATION->settings()->get("AwakeJvmPreset");
        open("settings");
        QTRY_VERIFY(evaluate("document.querySelector('.settings-page') !== null").toBool());
        evaluate("document.querySelector('.settings-tab-btn[data-tab=java]').click()");
        QTRY_VERIFY(evaluate("document.querySelector('#global-jvm-preset')?.getAttribute('role') === 'combobox'").toBool());
        evaluate("document.querySelector('#global-jvm-preset').click()");
        QTRY_COMPARE(evaluate("document.querySelectorAll('#global-jvm-preset-listbox [role=option]').length").toInt(), 4);
        QCOMPARE(evaluate("getComputedStyle(document.querySelector('#global-jvm-preset-listbox')).position").toString(), QString("fixed"));
        evaluate("document.querySelector('#global-jvm-preset-listbox [data-value=performance]').click()");
        QTRY_COMPARE(APPLICATION->settings()->get("AwakeJvmPreset").toString(), QString("performance"));
        QTRY_VERIFY(evaluate("document.querySelector('#global-jvm-preset-listbox') === null").toBool());
        open("library");
        QTRY_VERIFY(evaluate("document.querySelector('.launcher').dataset.page === 'library'").toBool());
        APPLICATION->settings()->set("AwakeJvmPreset", previousPreset);
        bridge->scheduleState();
    }
    void memoryPresetsAndBrandingUseNativeState()
    {
        QCOMPARE(bridge->snapshot().value("totalMemoryMb").toULongLong(), HardwareInfo::installedRamMiB());
        auto* title = window->findChild<QLabel*>("awakeBrandTitle");
        QVERIFY(title);
        QCOMPARE(title->font().pixelSize(), 22);
        QCOMPARE(QFontInfo(title->font()).family(), QString("Bayon"));
        QCOMPARE(title->text(), QString("AWAKE LAUNCHER %1").arg(BuildConfig.versionString()));
        QVERIFY(!APPLICATION->logo().isNull());
        auto* logo = window->findChild<QLabel*>("titleBarLogo");
        QVERIFY(logo);
        QVERIFY2(logo->contentsRect().width() + 1.0 / logo->pixmap().devicePixelRatio() >= logo->pixmap().deviceIndependentSize().width(),
            qPrintable(QString("Logo content %1, pixmap logical width %2, DPR %3")
                .arg(logo->contentsRect().width()).arg(logo->pixmap().deviceIndependentSize().width())
                .arg(logo->pixmap().devicePixelRatio())));
        open("settings");
        QTRY_VERIFY(evaluate("document.querySelector('.settings-page') !== null").toBool());
        evaluate("document.querySelector('.settings-tab-btn[data-tab=memory]').click()");
        QTRY_COMPARE(evaluate("document.querySelectorAll('.ram-preset').length").toInt(), 16);
        const auto previous = APPLICATION->settings()->get("MaxMemAlloc");
        const auto overrideMb = HardwareInfo::installedRamMiB() + 1024;
        evaluate(QString("(() => { const input = document.querySelector('#max-memory'); input.value = '%1'; input.dispatchEvent(new Event('change', {bubbles:true})); })()")
                     .arg(overrideMb));
        QTRY_COMPARE(APPLICATION->settings()->get("MaxMemAlloc").toULongLong(), overrideMb);
        bridge->setPreference("maxMem", previous);
        evaluate("document.querySelector('.settings-tab-btn[data-tab=updates]').click()");
        QTRY_VERIFY(evaluate("document.querySelector('.about-brand img')?.complete && document.querySelector('.about-brand img')?.naturalWidth > 0").toBool());
        QCOMPARE(evaluate("document.querySelector('.about-brand p').textContent.trim()").toString(), BuildConfig.versionString());
        open("library");
        QTRY_VERIFY(evaluate("document.querySelector('.launcher').dataset.page === 'library'").toBool());
    }
    void missingAccountPopupOpensWebAccounts()
    {
        auto* accounts = APPLICATION->accounts();
        QList<MinecraftAccountPtr> previousAccounts;
        while (accounts->count()) {
            previousAccounts.append(accounts->at(0));
            accounts->removeAccount(accounts->index(0, 0));
        }
        bool captured = false;
        QTimer clickAdd;
        clickAdd.setInterval(20);
        connect(&clickAdd, &QTimer::timeout, this, [&] {
            auto* popup = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!popup || popup->objectName() != "awakeAccountRequired") return;
            clickAdd.stop();
            captured = popup->windowFlags().testFlag(Qt::FramelessWindowHint);
            const auto output = QDir(QCoreApplication::applicationDirPath()).filePath(".validation");
            QDir().mkpath(output);
            popup->grab().save(output + "/account-required.png");
            popup->findChild<QPushButton*>("accountSetupAdd")->click();
        });
        clickAdd.start();
        LaunchController controller;
        controller.setInstance(APPLICATION->instances()->getInstanceById("one"));
        controller.setParentWidget(window);
        controller.start();
        QVERIFY(captured);
        QTRY_VERIFY(evaluate("document.querySelector('.accounts-empty') !== null").toBool());
        QTRY_VERIFY(evaluate("document.activeElement.matches('.add-microsoft')").toBool());
        QVERIFY(!QApplication::activeModalWidget());
        evaluate("document.querySelector('.dialog-close').click()");
        QTRY_VERIFY(evaluate("document.querySelector('.accounts-empty') === null").toBool());
        for (const auto& account : previousAccounts) accounts->addAccount(account);
    }
    void offlineNameAcceptsNativeTyping()
    {
        auto cleanup = qScopeGuard([&] { evaluate("document.querySelector('.dialog-close')?.click()"); });
        window->raise();
        window->activateWindow();
        QTRY_VERIFY(window->isActiveWindow());
        evaluate("document.querySelector('.account-button').click()");
        QTRY_VERIFY(evaluate("document.querySelector('.add-offline') !== null").toBool());
        evaluate("document.querySelector('.add-offline').click()");
        QTRY_VERIFY(evaluate("document.querySelector('.offline-name') !== null").toBool());
        view->setFocus();
        evaluate("document.querySelector('.offline-name').focus()");
        QTRY_VERIFY(evaluate("document.hasFocus() && document.activeElement.matches('.offline-name')").toBool());
        // The keyboard belongs to the browser's own window, so the letters go there and not through Qt.
        GUITHREADINFO info{sizeof(GUITHREADINFO)};
        QVERIFY(GetGUIThreadInfo(GetWindowThreadProcessId(HWND(window->winId()), nullptr), &info));
        if (info.hwndFocus == HWND(window->winId())) QSKIP("Qt WebEngine takes its keyboard input through Qt");
        for (const char letter : QByteArray("awake_test")) PostMessageW(info.hwndFocus, WM_CHAR, letter, 1);
        QTRY_COMPARE(evaluate("document.querySelector('.offline-name').value").toString(), QString("awake_test"));
    }
    void nativeFolderUsesSelectedInstanceOnly()
    {
        QDesktopServices::setUrlHandler("file", this, "recordFolder");
        const auto id = APPLICATION->settings()->get("SelectedInstance").toString();
        QVERIFY(bridge->invokeAction("folder", id).value("ok").toBool());
        QTRY_VERIFY(folderUrl.isLocalFile());
        QCOMPARE(folderUrl.toLocalFile(), QFileInfo(APPLICATION->instances()->getInstanceById(id)->instanceRoot()).absoluteFilePath());
        QDesktopServices::unsetUrlHandler("file");
    }
    void nativeRequestsOpenWebScreens()
    {
        APPLICATION->ShowGlobalSettings(window, "accounts");
        QTRY_VERIFY(evaluate("document.querySelector('.accounts-dialog') !== null").toBool());
        evaluate("document.querySelector('.dialog-close').click()");
        QTRY_VERIFY(evaluate("document.querySelector('.accounts-dialog') === null").toBool());
        // A crash or a console request opens the web console instead of the old instance window.
        auto* instance = APPLICATION->instances()->getInstanceById(APPLICATION->settings()->get("SelectedInstance").toString());
        QVERIFY(instance);
        APPLICATION->showInstanceEditor(instance, "log");
        QTRY_VERIFY(evaluate("document.querySelector('.instance-page .editor-tab[aria-current]')?.dataset.section === 'log'").toBool());
        for (auto* widget : QApplication::topLevelWidgets()) QVERIFY(!qobject_cast<InstanceWindow*>(widget) || !widget->isVisible());
        evaluate("document.querySelector('.back-button').click()");
        QTRY_VERIFY(evaluate("document.querySelector('.instance-page') === null").toBool());
    }
    void standardDialogsUseThePopupLook()
    {
        QMessageBox box(QMessageBox::Question, "Rename instance folder", "Would you also like to rename the instance folder?\n\nOld name: one\nNew name: two",
                        QMessageBox::Yes | QMessageBox::No, window);
        box.setCheckBox(new QCheckBox("Remember my choice"));
        box.show();
        QVERIFY(QTest::qWaitForWindowExposed(&box));
        QVERIFY(box.windowFlags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(box.testAttribute(Qt::WA_TranslucentBackground));
        // Windows only blends a frameless window per pixel when it is layered; an opaque one shows black corners.
        QVERIFY(GetWindowLongPtrW(HWND(box.winId()), GWL_EXSTYLE) & WS_EX_LAYERED);
        auto* title = box.findChild<QLabel*>("awakeDialogTitle");
        QVERIFY(title && title->isVisible());
        QCOMPARE(title->text(), box.windowTitle());
        QVERIFY(title->geometry().right() < box.width() - 20);
        QVERIFY(bridge->isModalActive());
        box.close();
        QVERIFY(!bridge->isModalActive());
    }
    void olderDialogsUseTheGlassPanel()
    {
        QDialog dialog(window);
        dialog.setWindowTitle("Copy instance");
        auto* layout = new QVBoxLayout(&dialog);
        layout->addWidget(new QLabel("Name"));
        dialog.resize(420, 240);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QVERIFY(dialog.windowFlags().testFlag(Qt::FramelessWindowHint));
        QVERIFY(GetWindowLongPtrW(HWND(dialog.winId()), GWL_EXSTYLE) & WS_EX_LAYERED);
        auto* title = dialog.findChild<QLabel*>("awakeDialogTitle");
        QVERIFY(title && title->isVisible());
        QCOMPARE(title->text(), dialog.windowTitle());
        auto* close = dialog.findChild<QPushButton*>("awakeDialogClose");
        QVERIFY(close && close->isVisible());
        QVERIFY(close->geometry().right() < dialog.width());
        // Only a modal dialog dims the library.
        QVERIFY(!bridge->isModalActive());
        dialog.hide();
        dialog.setWindowModality(Qt::WindowModal);
        dialog.show();
        QVERIFY(bridge->isModalActive());
        close->click();
        QVERIFY(!dialog.isVisible());
        QVERIFY(!bridge->isModalActive());
    }
    void nativeEditorAndSuspension()
    {
        const auto id = APPLICATION->settings()->get("SelectedInstance").toString();
        QVERIFY(bridge->instanceCommand(id, "openAdvanced", QVariantMap{{"section", "overview"}}).value("ok").toBool());
        InstanceWindow* editor = nullptr;
        QTRY_VERIFY(([&] {
            for (auto* widget : QApplication::topLevelWidgets())
                if (auto* candidate = qobject_cast<InstanceWindow*>(widget); candidate && candidate->isVisible()) {
                    editor = candidate;
                    return candidate->instanceId() == id;
                }
            return false;
        })());
        editor->close();
        window->showMinimized();
        window->showNormal();
        const auto ticks = ticksWhileSuspended([&] { window->showMinimized(); }, [&] { window->showNormal(); });
        QVERIFY2(ticks > 0 && ticks < 60, qPrintable(QString::number(ticks)));
        QTRY_COMPARE(evaluate("document.visibilityState").toString(), QString("visible"));
        QVERIFY(evaluate("document.documentElement.scrollWidth <= window.innerWidth").toBool());
    }
    void liveLocaleAndRendererBoundary()
    {
        for (const auto& locale : {QString("th"), QString("zh_CN"), QString("zh_TW"), QString("en_US")}) {
            QVERIFY(APPLICATION->translations()->selectLanguage(locale));
            bridge->scheduleState();
            const auto expected = locale == "en_US" ? "en" : locale == "zh_CN" ? "zh-CN" : locale == "zh_TW" ? "zh-TW" : "th";
            QTRY_COMPARE(evaluate("document.documentElement.lang").toString(), QString(expected));
        }
        for (const auto* outside : {"file:///C:/Windows/win.ini", "https://example.invalid/", "awake://ui/other.html"}) {
            evaluate(QString("window.location.href = '%1'").arg(outside));
            QTest::qWait(200);
            QCOMPARE(evaluate("location.href").toString(), QString("awake://ui/"));
        }
        evaluate("fetch('https://example.invalid/').then(() => window.__escaped = true, () => window.__blocked = true); 0");
        QTRY_VERIFY(evaluate("window.__blocked === true && !window.__escaped").toBool());
    }
    void closeAndReopenReleasesRenderer()
    {
        const auto id = APPLICATION->settings()->get("SelectedInstance").toString();
        auto* editor = APPLICATION->showInstanceWindow(APPLICATION->instances()->getInstanceById(id));
        editor->show();
        QPointer<QWidget> oldView(view);
        window->close();
        QVERIFY(oldView.isNull());
        window = APPLICATION->showMainWindow(false);
        findFrontend();
        QTRY_VERIFY_WITH_TIMEOUT(view->isVisible(), 20000);
        QTRY_COMPARE(evaluate("document.querySelectorAll('.instance-select').length").toInt(), 2);
        editor->close();
    }
    void closingWhileTheBrowserStartsIsSafe()
    {
        for (const int delay : {0, 1, 20, 60, 120, 250, 0, 120}) {
            QWidget host;
            auto* starting = new Awake::Web::Shell(&host);
            auto* native = new Awake::Web::Bridge(starting->assets(), [](const QString&) { return true; },
                [](const QString&, const QString&) { return QVariantMap{{"ok", true}}; }, starting);
            QSignalSpy failures(starting, &Awake::Web::Shell::failed);
            host.show();
            starting->start(native);
            QTest::qWait(delay);
            QCOMPARE(failures.count(), 0);
        }
        QTest::qWait(500);
        QCOMPARE(evaluate("document.querySelectorAll('.instance-select').length").toInt(), 2);
    }
    void browserCrashReloadsTheInterface()
    {
        if (qEnvironmentVariableIsSet("AWAKE_TEST_NO_PROCESS_KILL")) QSKIP("Browser termination disabled by test operator");
        if (!webView2) QSKIP("Qt WebEngine runs its browser inside the launcher");
        QSignalSpy failures(shell, &Awake::Web::Shell::failed);
        evaluate("window.__beforeCrash = true");
        QCOMPARE(killOwnBrowser(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(evaluate("window.__beforeCrash ? 0 : document.querySelectorAll('.instance-select').length").toInt(), 2, 30000);
        QCOMPARE(failures.count(), 0);
        open("settings");
        QTRY_VERIFY(evaluate("document.querySelector('.settings-page') !== null").toBool());
    }
    void missingRuntimeOffersTheInstaller()
    {
        if (!webView2) QSKIP("Qt WebEngine ships with the launcher");
        window->close();
        qputenv("WEBVIEW2_BROWSER_EXECUTABLE_FOLDER", "C:\\awake-test-no-webview2");
        const auto restore = qScopeGuard([] { qunsetenv("WEBVIEW2_BROWSER_EXECUTABLE_FOLDER"); });
        window = APPLICATION->showMainWindow(false);
        QPointer<QMessageBox> offer;
        QTRY_VERIFY((offer = window->findChild<QMessageBox*>("awakeWebRuntimeMissing")) && offer->isVisible());
        QVERIFY(!window->webFrontendActive());
        QVERIFY(QDir().mkpath(QCoreApplication::applicationDirPath() + "/.validation"));
        offer->grab().save(QCoreApplication::applicationDirPath() + "/.validation/runtime-missing.png");
        folderUrl.clear();
        QDesktopServices::setUrlHandler("https", this, "recordFolder");
        offer->defaultButton()->click();
        QDesktopServices::unsetUrlHandler("https");
        QCOMPARE(folderUrl.host(), QString("go.microsoft.com"));
        QTRY_VERIFY(offer.isNull());
        // The launcher itself stays usable.
        QVERIFY(window->isVisible());
        QCOMPARE(APPLICATION->instances()->count(), 2);
    }
};

static void writeFixture(const QString& path, const QByteArray& bytes)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) qFatal("Cannot write shell test fixture");
}

#include "NativeTestAccounts.h"
#include <QStandardPaths>
int main(int argc, char** argv)
{
    QStandardPaths::setTestModeEnabled(true);
    const auto original = QDir::currentPath();
    QDir().mkpath(original + "/.validation");
    QTemporaryDir data(original + "/.validation/awake-web-shell-XXXXXX");
    if (!data.isValid()) return 1;
    seedStartupAccount(data.path());
    writeFixture(data.path() + "/awakelauncher.cfg", "Language=en_US\nAwakeGpuChoiceSeen=true\nIgnoreJavaWizard=true\nAutomaticJavaDownload=true\nAutomaticJavaSwitch=true\nUserAskedAboutAutomaticJavaDownload=true\nProxyType=HTTP\nProxyAddr=127.0.0.1\nProxyPort=9\n");
    for (const auto& id : {QString("one"), QString("two")}) {
        const auto path = data.path() + "/instances/" + id;
        QDir().mkpath(path);
        writeFixture(path + "/instance.cfg", "InstanceType=OneSix\nname=" + id.toUtf8() + "\niconKey=grass\n");
        writeFixture(path + "/mmc-pack.json", R"({"formatVersion":1,"components":[{"uid":"net.minecraft","version":"1.21.8","important":true}]})");
        if (id == "one") {
            QDir().mkpath(path + "/.minecraft/screenshots");
            QImage image(600, 400, QImage::Format_RGB32);
            image.fill(Qt::darkGreen);
            if (!image.save(path + "/.minecraft/screenshots/fixture.png")) qFatal("Cannot write artwork test fixture");
        }
    }
    qputenv("AWAKE_FRONTEND", "web");
    Awake::Web::initialize();
    Q_INIT_RESOURCE(awake_web);
    auto directory = data.path().toUtf8();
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
        QTimer::singleShot(0, &app, [&] {
            AwakeWebShellTest test;
            QStringList arguments;
            for (int index = 0; index < argc; ++index) arguments.append(QString::fromLocal8Bit(argv[index]));
            const auto reportPath = original + "/AwakeWebShell-results.txt";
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
#include "AwakeWebShell_test.moc"
