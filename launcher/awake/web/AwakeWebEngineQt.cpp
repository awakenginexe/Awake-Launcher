// SPDX-License-Identifier: GPL-3.0-only
// Qt WebEngine implementation of the embedded browser, for platforms without Microsoft Edge WebView2.
#include "AwakeWebEngine.h"
#include "AwakeWebAssets.h"
#include "AwakeWebBridge.h"
#include "AwakeWebPolicy.h"
#include "AwakeWebShell.h"
#include <QBuffer>
#include <QDebug>
#include <QDesktopServices>
#include <QWebChannel>
#include <QWebEngineCertificateError>
#include <QWebEngineDownloadRequest>
#include <QWebEngineFileSystemAccessRequest>
#include <QWebEnginePage>
#include <QWebEnginePermission>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineUrlRequestInfo>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineUrlRequestJob>
#include <QWebEngineUrlScheme>
#include <QWebEngineUrlSchemeHandler>
#include <QWebEngineView>
#include <QPointer>
#ifdef Q_OS_WIN
#include <QQuickWindow>
#endif

namespace Awake::Web {
void initialize()
{
#ifdef Q_OS_WIN
    // Keep GPU compositing available for the glass UI; WARP makes scrolling and blur CPU-bound.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
    auto flags = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
    // Reusing partially rasterized tiles can corrupt textbox repaints on WARP.
    if (!flags.split(' ').contains("--disable-partial-raster"))
        flags += " --disable-partial-raster";
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags);
#endif
    QWebEngineUrlScheme scheme("awake");
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Host);
    scheme.setFlags(QWebEngineUrlScheme::SecureScheme | QWebEngineUrlScheme::CorsEnabled);
    QWebEngineUrlScheme::registerScheme(scheme);
}

namespace {
class SchemeHandler final : public QWebEngineUrlSchemeHandler {
public:
    SchemeHandler(Assets* assets, QObject* parent) : QWebEngineUrlSchemeHandler(parent), m_assets(assets) {}
    void requestStarted(QWebEngineUrlRequestJob* request) override
    {
        if (request->requestMethod() != "GET" || !internalUrl(request->requestUrl())) {
            request->fail(QWebEngineUrlRequestJob::RequestDenied);
            return;
        }
        m_assets->fetch(request->requestUrl(), [job = QPointer(request)](const QByteArray& mime, const QByteArray& bytes) {
            if (!job) return;
            if (mime.isEmpty()) {
                job->fail(QWebEngineUrlRequestJob::UrlNotFound);
                return;
            }
            auto* buffer = new QBuffer(job);
            buffer->setData(bytes);
            buffer->open(QIODevice::ReadOnly);
            job->setAdditionalResponseHeaders({{"Content-Security-Policy", Assets::contentSecurityPolicy}, {"X-Content-Type-Options", "nosniff"}});
            job->reply(mime, buffer);
        });
    }
private:
    Assets* m_assets;
};

class RequestBoundary final : public QWebEngineUrlRequestInterceptor {
public:
    using QWebEngineUrlRequestInterceptor::QWebEngineUrlRequestInterceptor;
    void interceptRequest(QWebEngineUrlRequestInfo& info) override
    {
        info.block(!internalUrl(info.requestUrl()) ||
                   (!info.initiator().isEmpty() && !internalUrl(info.initiator())) || info.requestMethod() != "GET");
    }
};

class Page final : public QWebEnginePage {
public:
    Page(QWebEngineProfile* profile, QObject* parent) : QWebEnginePage(profile, parent) {}
protected:
    bool acceptNavigationRequest(const QUrl& url, NavigationType type, bool mainFrame) override
    {
        if (mainFrame && (url == QUrl("awake://ui/") || url == QUrl("awake://ui/index.html"))) return true;
        if (type == NavigationTypeLinkClicked && mainFrame && externalUrl(url)) QDesktopServices::openUrl(url);
        return false;
    }
    QWebEnginePage* createWindow(WebWindowType) override { return nullptr; }
    QStringList chooseFiles(FileSelectionMode, const QStringList&, const QStringList&) override { return {}; }
    void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level, const QString& message, int line, const QString& source) override
    {
        if (level == ErrorMessageLevel) qWarning() << "Awake frontend error:" << source << line << message;
    }
};

class QtEngine final : public Engine {
    Q_OBJECT
public:
    QtEngine(Assets* assets, QWidget* parent) : Engine(parent)
    {
#ifdef Q_OS_WIN
        // shortcut: near-opaque layering targets NVIDIA's overlay heuristic; verify after driver updates.
        // AWAKE_OPAQUE_WINDOW=1 turns the layering off, to tell whether it is behind a vanishing interface.
        if (!qEnvironmentVariableIsSet("AWAKE_OPAQUE_WINDOW")) parent->window()->setWindowOpacity(254.0 / 255.0);
#endif
        m_profile = new QWebEngineProfile(this);
        m_profile->setHttpCacheType(QWebEngineProfile::MemoryHttpCache);
        m_profile->setPersistentCookiesPolicy(QWebEngineProfile::NoPersistentCookies);
        m_profile->setUrlRequestInterceptor(new RequestBoundary(m_profile));
        m_profile->installUrlSchemeHandler("awake", new SchemeHandler(assets, m_profile));
        connect(m_profile, &QWebEngineProfile::downloadRequested, this, [](QWebEngineDownloadRequest* request) { request->cancel(); });
        m_view = new QWebEngineView(parent);
        auto* page = new Page(m_profile, m_view);
        m_view->setPage(page);
        page->setBackgroundColor(QColor("#0f1113"));
        auto* settings = page->settings();
        settings->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows, false);
        settings->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, false);
        settings->setAttribute(QWebEngineSettings::JavascriptCanPaste, false);
        settings->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, false);
        settings->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
        settings->setAttribute(QWebEngineSettings::AllowRunningInsecureContent, false);
        settings->setAttribute(QWebEngineSettings::PluginsEnabled, false);
        settings->setAttribute(QWebEngineSettings::DnsPrefetchEnabled, false);
        settings->setAttribute(QWebEngineSettings::ScreenCaptureEnabled, false);
        settings->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, false);
        m_view->setContextMenuPolicy(Qt::NoContextMenu);
        connect(page, &QWebEnginePage::certificateError, this, [](QWebEngineCertificateError error) { error.rejectCertificate(); });
        // Qt 6.11's permission metatype references an unexported move-helper destructor on MSVC.
        // Keep this reference-only slot connection free of typed metatype registration.
        connect(page, SIGNAL(permissionRequested(QWebEnginePermission)), this, SLOT(denyPermission(QWebEnginePermission)));
        connect(page, &QWebEnginePage::fileSystemAccessRequested, this, [](QWebEngineFileSystemAccessRequest request) { request.reject(); });
        connect(page, &QWebEnginePage::renderProcessTerminated, this, [this](QWebEnginePage::RenderProcessTerminationStatus status, int exitCode) {
            qWarning() << "Awake web renderer terminated:" << status << "exit code:" << exitCode;
            emit failed(Shell::tr("The Awake web renderer stopped. The widget interface is available."));
        });
        // Only the first load counts: Qt also reports a refused navigation as a failed load, although the page stays.
        connect(m_view, &QWebEngineView::loadFinished, this, [this](bool ok) {
            if (!ok) emit failed(Shell::tr("The bundled Awake interface could not be loaded. The widget interface is available."));
        }, Qt::SingleShotConnection);
    }

    ~QtEngine() override
    {
        disconnect(m_view->page(), nullptr, this, nullptr);
        m_view->stop();
        m_view->hide();
        m_view->page()->setVisible(false);
        m_view->page()->setWebChannel(nullptr);
        // The page and view must go before their profile.
        delete m_view;
        delete m_profile;
    }

    QWidget* widget() const override { return m_view; }

    void load(Bridge* bridge) override
    {
        auto* channel = new QWebChannel(m_view->page());
        channel->registerObject("awake", bridge);
        m_view->page()->setWebChannel(channel);
        m_view->setUrl(QUrl("awake://ui/"));
    }

    void setState(State state) override
    {
        m_view->page()->setVisible(state == State::Active);
        m_view->page()->setLifecycleState(state == State::Suspended ? QWebEnginePage::LifecycleState::Frozen : QWebEnginePage::LifecycleState::Active);
    }

    void runScript(const QString& script, const std::function<void(const QVariant&)>& done) override
    {
        if (done) m_view->page()->runJavaScript(script, done);
        else m_view->page()->runJavaScript(script);
    }

    void repaint() override { m_view->update(); }

private slots:
    void denyPermission(const QWebEnginePermission& permission)
    {
        QWebEnginePermission denied(permission);
        denied.deny();
    }

private:
    QWebEngineProfile* m_profile;
    QWebEngineView* m_view;
};
}

bool Engine::runtimeInstalled() { return true; }
Engine* Engine::create(Assets* assets, QWidget* parent) { return new QtEngine(assets, parent); }
}  // namespace Awake::Web

#include "AwakeWebEngineQt.moc"
