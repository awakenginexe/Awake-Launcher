// SPDX-License-Identifier: GPL-3.0-only
// Microsoft Edge WebView2 (Evergreen) implementation of the embedded browser.
//
// WebView2 raises its events on this thread. Nothing here calls into the launcher from inside one of those events: a dialog
// opened there would block every later event, and closing the interface would destroy the browser that is still calling us.
// Work is therefore queued to the Qt event loop.
#include "AwakeWebEngine.h"
#include "Application.h"
#include "AwakeWebAssets.h"
#include "AwakeWebBridge.h"
#include "AwakeWebPolicy.h"
#include "AwakeWebShell.h"
#include "AwakeWebTransport.h"
#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QJsonDocument>
#include <QPalette>
#include <QPointer>
#include <QWidget>
#include <QWindow>
#include <WebView2.h>
// Qt defines __has_attribute for MSVC, which this header takes to mean that __attribute__ works.
#pragma push_macro("__has_attribute")
#undef __has_attribute
#include <WebView2EnvironmentOptions.h>
#pragma pop_macro("__has_attribute")
#include <shlwapi.h>
#include <wrl.h>

QT_BEGIN_NAMESPACE
// Exported by Qt Gui for Qt Test; it runs a key press through the application's shortcuts.
Q_GUI_EXPORT bool qt_sendShortcutOverrideEvent(QObject* o, ulong timestamp, int k, Qt::KeyboardModifiers mods, const QString& text = QString(),
                                               bool autorep = false, ushort count = 1);
QT_END_NAMESPACE

namespace Awake::Web {
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;

void initialize() {}

namespace {
constexpr auto pageUrl = L"awake://ui/";
constexpr QRgb background = 0xff0f1113;

QString take(LPWSTR text)
{
    const auto value = QString::fromWCharArray(text ? text : L"");
    CoTaskMemFree(text);
    return value;
}

template <typename T, typename Source>
ComPtr<T> as(const Source& source)
{
    ComPtr<T> result;
    if (source) source.As(&result);
    return result;
}

QString runtimeVersion()
{
    LPWSTR version = nullptr;
    return SUCCEEDED(GetAvailableCoreWebView2BrowserVersionString(nullptr, &version)) ? take(version) : QString();
}

// The child window that carries the browser.
class Host final : public QWidget {
public:
    std::function<void()> resized;
    explicit Host(QWidget* parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_DontCreateNativeAncestors);
        setAttribute(Qt::WA_NativeWindow);
        setFocusPolicy(Qt::StrongFocus);
        // Shown at a window edge until the browser has painted the new size.
        auto colors = palette();
        colors.setColor(QPalette::Window, QColor(background));
        setPalette(colors);
        setAutoFillBackground(true);
    }
protected:
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override
    {
        // Physical pixels, so this also covers a move to a monitor with another scale.
        if (static_cast<MSG*>(message)->message == WM_SIZE) resized();
        return QWidget::nativeEvent(type, message, result);
    }
};

// The browser's window would swallow the mouse at the frameless launcher's edges. This invisible frame above it asks the
// launcher window which edge the pointer is on and lets it do the resizing.
LRESULT CALLBACK edgeProcedure(HWND edges, UINT message, WPARAM wide, LPARAM low)
{
    if (message == WM_NCHITTEST || message == WM_NCLBUTTONDOWN || message == WM_NCLBUTTONDBLCLK)
        return SendMessageW(GetAncestor(edges, GA_ROOT), message, wide, low);
    return DefWindowProcW(edges, message, wide, low);
}

HWND createEdges(HWND parent)
{
    static const auto registered = [] {
        WNDCLASSW type{};
        type.lpfnWndProc = edgeProcedure;
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = L"AwakeWindowEdges";
        return RegisterClassW(&type);
    }();
    if (!registered) return nullptr;
    const auto edges = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE, L"AwakeWindowEdges", nullptr, WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 0, 0, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    // Fully transparent windows get no mouse input, so this is the least visible opacity that still does.
    if (edges) SetLayeredWindowAttributes(edges, 0, 1, LWA_ALPHA);
    return edges;
}

class WebViewEngine final : public Engine, public QAbstractNativeEventFilter {
public:
    WebViewEngine(Assets* assets, QWidget* parent) : Engine(parent), m_assets(assets), m_host(new Host(parent))
    {
        m_host->resized = [this] { fit(); };
        m_edges = createEdges(reinterpret_cast<HWND>(m_host->winId()));
        qApp->installNativeEventFilter(this);
    }

    ~WebViewEngine() override
    {
        close();
        delete m_host;
    }

    QWidget* widget() const override { return m_host; }

    void load(Bridge* bridge) override
    {
        m_transport = new Transport(bridge, [this](const QString& json) {
            if (m_view) m_view->PostWebMessageAsJson(reinterpret_cast<LPCWSTR>(json.utf16()));
        }, this);
        m_host->window()->installEventFilter(this);
        const auto version = runtimeVersion();
        if (version.isEmpty()) {
            fail(Shell::tr("The Microsoft Edge WebView2 Runtime is not installed. The widget interface is available."));
            return;
        }
        qInfo() << "Awake frontend engine: WebView2" << version;
        create();
    }

    void setState(State state) override
    {
        m_state = state;
        if (!m_controller) return;
        const auto view3 = as<ICoreWebView2_3>(m_view);
        if (state == State::Suspended) {
            m_transport->setPaused(true);
            m_controller->put_IsVisible(FALSE);
            // TrySuspend and Resume manage WebView2's memory target themselves.
            if (view3) {
                const auto result = view3->TrySuspend(Callback<ICoreWebView2TrySuspendCompletedHandler>(
                    [self = QPointer(this), generation = m_generation](HRESULT status, BOOL suspended) -> HRESULT {
                        if (self && self->m_generation == generation && self->m_state == State::Suspended &&
                            qEnvironmentVariableIsSet("AWAKE_STARTUP_TIMING"))
                            qInfo() << "WebView2 suspended:" << (SUCCEEDED(status) && suspended);
                        return S_OK;
                    }).Get());
                if (FAILED(result)) qWarning() << "WebView2 suspension request failed:" << Qt::hex << result;
            }
            return;
        }
        if (view3) view3->Resume();
        m_controller->put_IsVisible(state == State::Active);
        m_transport->setPaused(false);
        if (state == State::Active) takeFocus();
    }

    void runScript(const QString& script, const std::function<void(const QVariant&)>& done) override
    {
        if (!m_view) return;
        m_view->ExecuteScript(reinterpret_cast<LPCWSTR>(script.utf16()),
                              Callback<ICoreWebView2ExecuteScriptCompletedHandler>([self = QPointer(this), done](HRESULT, LPCWSTR json) -> HRESULT {
            if (!self || !done) return S_OK;
            // The result is any JSON value; only an array or object can be parsed on its own.
            const auto value = QJsonDocument::fromJson("[" + QString::fromWCharArray(json ? json : L"null").toUtf8() + "]").array().at(0).toVariant();
            QMetaObject::invokeMethod(self, [done, value] { done(value); }, Qt::QueuedConnection);
            return S_OK;
        }).Get());
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (m_controller && event->type() == QEvent::Move) m_controller->NotifyParentWindowPositionChanged();
        return Engine::eventFilter(watched, event);
    }

private:
    void fail(const QString& reason)
    {
        QMetaObject::invokeMethod(this, [this, reason] { emit failed(reason); }, Qt::QueuedConnection);
    }

    void failStart(const char* step, HRESULT result)
    {
        qWarning() << "Awake web engine could not start:" << step << Qt::hex << static_cast<quint32>(result);
        fail(Shell::tr("The Awake web interface could not start. The widget interface is available."));
    }

    void fit()
    {
        RECT area;
        if (!m_controller || !GetClientRect(window(), &area)) return;
        m_controller->put_Bounds(area);
        const auto root = GetAncestor(window(), GA_ROOT);
        const bool resizable = m_edges && root != window() && !IsZoomed(root) && !m_host->window()->isFullScreen();
        if (resizable) {
            const int width = MulDiv(5, GetDpiForWindow(root), USER_DEFAULT_SCREEN_DPI);
            const auto frame = CreateRectRgn(0, 0, area.right, area.bottom);
            const auto page = CreateRectRgn(width, 0, area.right - width, area.bottom - width);
            CombineRgn(frame, frame, page, RGN_DIFF);
            DeleteObject(page);
            if (!SetWindowRgn(m_edges, frame, FALSE)) DeleteObject(frame);  // The window owns it only on success.
            SetWindowPos(m_edges, HWND_TOP, 0, 0, area.right, area.bottom, SWP_NOACTIVATE);
        }
        if (m_edges) ShowWindow(m_edges, resizable ? SW_SHOWNA : SW_HIDE);
    }

    // Qt keeps the keyboard on its own windows, often without a focus event (activateWindow, Alt+Tab), so whenever one of them
    // receives it on behalf of the browser, it is handed on once Qt has finished.
    bool nativeEventFilter(const QByteArray&, void* message, qintptr*) override
    {
        const auto* native = static_cast<MSG*>(message);
        if (native->message == WM_SETFOCUS && m_controller && (native->hwnd == window() || native->hwnd == GetAncestor(window(), GA_ROOT))) takeFocus();
        return false;
    }

    void takeFocus()
    {
        QMetaObject::invokeMethod(this, [this] {
            if (m_controller && m_state == State::Active && m_host->hasFocus()) m_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        }, Qt::QueuedConnection);
    }

    // Null once Qt has destroyed the window while closing. winId() would try to create it again, without end.
    HWND window() const { return reinterpret_cast<HWND>(m_host->internalWinId()); }

    void close()
    {
        ++m_generation;
        m_view.Reset();
        if (auto controller = std::exchange(m_controller, {})) controller->Close();
        m_environment.Reset();
    }

    void create()
    {
        if (qEnvironmentVariableIsSet("AWAKE_STARTUP_TIMING")) m_startup.start();
        auto options = Make<CoreWebView2EnvironmentOptions>();
        auto scheme = Make<CoreWebView2CustomSchemeRegistration>(L"awake");
        scheme->put_TreatAsSecure(TRUE);
        scheme->put_HasAuthorityComponent(TRUE);
        ICoreWebView2CustomSchemeRegistration* schemes[] = {scheme.Get()};
        options->SetCustomSchemeRegistrations(1, schemes);
        // Browser files stay beside the launcher's own data, apart from instances, and hold no page storage (see InPrivate below).
        const auto folder = QDir::toNativeSeparators(QDir(APPLICATION->dataRoot()).absoluteFilePath("webview2"));
        const auto result = CreateCoreWebView2EnvironmentWithOptions(
            nullptr, reinterpret_cast<LPCWSTR>(folder.utf16()), options.Get(),
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
                [self = QPointer(this), generation = m_generation](HRESULT created, ICoreWebView2Environment* environment) -> HRESULT {
                    if (self && self->m_generation == generation) self->environmentCreated(created, environment);
                    return S_OK;
                }).Get());
        if (FAILED(result)) failStart("environment", result);
    }

    void environmentCreated(HRESULT created, ICoreWebView2Environment* environment)
    {
        ComPtr<ICoreWebView2Environment10> environment10;
        if (!window()) return;
        if (FAILED(created) || !environment) return failStart("environment", FAILED(created) ? created : E_POINTER);
        if (const auto hr = environment->QueryInterface(IID_PPV_ARGS(&environment10)); FAILED(hr)) return failStart("environment interface", hr);
        if (m_startup.isValid()) qInfo() << "Startup phase: WebView2 environment" << m_startup.restart() << "ms";
        m_environment = environment;
        ComPtr<ICoreWebView2ControllerOptions> options;
        if (const auto hr = environment10->CreateCoreWebView2ControllerOptions(&options); FAILED(hr) || !options)
            return failStart("controller options", hr);
        if (const auto hr = options->put_IsInPrivateModeEnabled(TRUE); FAILED(hr)) return failStart("private session", hr);
        const auto result = environment10->CreateCoreWebView2ControllerWithOptions(
            window(), options.Get(),
            Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                [self = QPointer(this), generation = m_generation](HRESULT made, ICoreWebView2Controller* controller) -> HRESULT {
                    if (self && self->m_generation == generation) self->controllerCreated(made, controller);
                    else if (controller) controller->Close();  // the interface closed while the browser was starting
                    return S_OK;
                }).Get());
        if (FAILED(result)) failStart("controller", result);
    }

    void controllerCreated(HRESULT made, ICoreWebView2Controller* controller)
    {
        // The window was closed while the browser was starting. Any other cause is still reported by Shell's connect timer.
        if (made == E_ABORT) return;
        if (FAILED(made) || !controller) return failStart("controller", FAILED(made) ? made : E_POINTER);
        if (m_startup.isValid()) qInfo() << "Startup phase: WebView2 controller" << m_startup.restart() << "ms";
        m_controller = controller;
        if (const auto hr = m_controller->get_CoreWebView2(&m_view); FAILED(hr) || !m_view) return failStart("browser view", hr);
        if (const auto controller2 = as<ICoreWebView2Controller2>(m_controller))
            controller2->put_DefaultBackgroundColor({255, static_cast<BYTE>(qRed(background)), static_cast<BYTE>(qGreen(background)), static_cast<BYTE>(qBlue(background))});
        if (const auto controller4 = as<ICoreWebView2Controller4>(m_controller)) controller4->put_AllowExternalDrop(FALSE);
        if (!restrict() || !listen()) return failStart("browser policy", E_FAIL);
        fit();
        setState(m_state);
        if (const auto result = m_view->Navigate(pageUrl); FAILED(result)) failStart("page", result);
    }

    bool restrict()
    {
        ComPtr<ICoreWebView2Settings> settings;
        if (FAILED(m_view->get_Settings(&settings)) || !settings) return false;
        settings->put_AreDevToolsEnabled(FALSE);
        settings->put_AreDefaultContextMenusEnabled(FALSE);
        settings->put_AreDefaultScriptDialogsEnabled(FALSE);
        if (FAILED(settings->put_AreHostObjectsAllowed(FALSE))) return false;
        settings->put_IsBuiltInErrorPageEnabled(FALSE);
        settings->put_IsStatusBarEnabled(FALSE);
        settings->put_IsZoomControlEnabled(FALSE);
        if (const auto more = as<ICoreWebView2Settings3>(settings)) more->put_AreBrowserAcceleratorKeysEnabled(FALSE);
        if (const auto more = as<ICoreWebView2Settings4>(settings)) {
            more->put_IsGeneralAutofillEnabled(FALSE);
            more->put_IsPasswordAutosaveEnabled(FALSE);
        }
        if (const auto more = as<ICoreWebView2Settings5>(settings)) more->put_IsPinchZoomEnabled(FALSE);
        if (const auto more = as<ICoreWebView2Settings6>(settings)) more->put_IsSwipeNavigationEnabled(FALSE);
        return true;
    }

    bool listen()
    {
        EventRegistrationToken token;
        // Every request the page makes is answered here, so nothing reaches the network.
        const auto view22 = as<ICoreWebView2_22>(m_view);
        const auto filter = view22
            ? view22->AddWebResourceRequestedFilterWithRequestSourceKinds(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL, COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL)
            : m_view->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
        if (FAILED(filter) || FAILED(m_view->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) { return serve(args); }).Get(), &token))) return false;

        if (FAILED(m_view->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                LPWSTR source = nullptr, json = nullptr;
                args->get_Source(&source);
                args->get_WebMessageAsJson(&json);
                const auto message = take(json);
                if (!internalUrl(QUrl(take(source)))) return S_OK;
                QMetaObject::invokeMethod(m_transport, [transport = m_transport, message] { transport->receive(message); }, Qt::QueuedConnection);
                return S_OK;
            }).Get(), &token))) return false;

        if (FAILED(m_view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
                LPWSTR uri = nullptr;
                BOOL user = FALSE;
                args->get_Uri(&uri);
                args->get_IsUserInitiated(&user);
                const QUrl url(take(uri));
                if (url == QUrl("awake://ui/") || url == QUrl("awake://ui/index.html")) return S_OK;
                args->put_Cancel(TRUE);
                if (user && externalUrl(url)) QMetaObject::invokeMethod(this, [url] { QDesktopServices::openUrl(url); }, Qt::QueuedConnection);
                return S_OK;
            }).Get(), &token))) return false;
        if (FAILED(m_view->add_FrameNavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) { return args->put_Cancel(TRUE); }).Get(), &token))) return false;
        if (FAILED(m_view->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                BOOL ok = FALSE;
                COREWEBVIEW2_WEB_ERROR_STATUS status{};
                args->get_IsSuccess(&ok);
                args->get_WebErrorStatus(&status);
                if (!ok && status != COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED) {
                    qWarning() << "Awake frontend load failed:" << static_cast<int>(status);
                    fail(Shell::tr("The bundled Awake interface could not be loaded. The widget interface is available."));
                }
                return S_OK;
            }).Get(), &token))) return false;
        if (FAILED(m_view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) { return args->put_Handled(TRUE); }).Get(), &token))) return false;
        if (FAILED(m_view->add_PermissionRequested(Callback<ICoreWebView2PermissionRequestedEventHandler>(
            [](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args) { return args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY); }).Get(), &token))) return false;
        if (const auto view4 = as<ICoreWebView2_4>(m_view)) {
            if (FAILED(view4->add_DownloadStarting(Callback<ICoreWebView2DownloadStartingEventHandler>(
                [](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* args) { return args->put_Cancel(TRUE); }).Get(), &token))) return false;
        }

        if (FAILED(m_view->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
            [this](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT {
                COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
                args->get_ProcessFailedKind(&kind);
                QMetaObject::invokeMethod(this, [this, kind, generation = m_generation] { if (generation == m_generation) recover(kind); }, Qt::QueuedConnection);
                return S_OK;
            }).Get(), &token))) return false;
        if (FAILED(m_controller->add_AcceleratorKeyPressed(Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
            [this](ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs* args) { return key(args); }).Get(), &token))) return false;
        return true;
    }

    HRESULT serve(ICoreWebView2WebResourceRequestedEventArgs* args)
    {
        ComPtr<ICoreWebView2WebResourceRequest> request;
        LPWSTR uri = nullptr, method = nullptr;
        if (FAILED(args->get_Request(&request)) || !request) return E_FAIL;
        request->get_Uri(&uri);
        request->get_Method(&method);
        const QUrl url(take(uri));
        if (take(method) != "GET" || !internalUrl(url)) {
            respond(args, 403, L"Forbidden", {}, {});
            return S_OK;
        }
        ComPtr<ICoreWebView2Deferral> deferral;
        if (FAILED(args->GetDeferral(&deferral)) || !deferral) {
            respond(args, 503, L"Unavailable", {}, {});
            return S_OK;
        }
        m_assets->fetch(url, [self = QPointer(this), generation = m_generation, held = ComPtr<ICoreWebView2WebResourceRequestedEventArgs>(args), deferral](const QByteArray& mime, const QByteArray& bytes) {
            if (self && self->m_generation == generation) {
                if (mime.isEmpty()) self->respond(held.Get(), 404, L"Not Found", {}, {});
                else self->respond(held.Get(), 200, L"OK", mime, bytes);
            }
            deferral->Complete();
        });
        return S_OK;
    }

    void respond(ICoreWebView2WebResourceRequestedEventArgs* args, int status, LPCWSTR reason, const QByteArray& mime, const QByteArray& bytes)
    {
        if (!m_environment) return;
        const auto headers = QString("Content-Type: %1\r\nContent-Security-Policy: %2\r\nX-Content-Type-Options: nosniff")
            .arg(QString::fromLatin1(mime.isEmpty() ? QByteArray("text/plain") : mime), QString::fromLatin1(Assets::contentSecurityPolicy));
        ComPtr<IStream> body;
        body.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.constData()), static_cast<UINT>(bytes.size())));
        ComPtr<ICoreWebView2WebResourceResponse> response;
        if (SUCCEEDED(m_environment->CreateWebResourceResponse(body.Get(), status, reason, reinterpret_cast<LPCWSTR>(headers.utf16()), &response)))
            args->put_Response(response.Get());
    }

    // The browser has the keyboard, so launcher shortcuts such as Ctrl+N are passed on from here. Editing keys stay with the page.
    HRESULT key(ICoreWebView2AcceleratorKeyPressedEventArgs* args)
    {
        COREWEBVIEW2_KEY_EVENT_KIND kind{};
        COREWEBVIEW2_PHYSICAL_KEY_STATUS status{};
        UINT code = 0;
        args->get_KeyEventKind(&kind);
        args->get_PhysicalKeyStatus(&status);
        args->get_VirtualKey(&code);
        const bool letterOrDigit = (code >= '0' && code <= '9') || (code >= 'A' && code <= 'Z');
        const bool control = GetKeyState(VK_CONTROL) < 0, alt = GetKeyState(VK_MENU) < 0, shift = GetKeyState(VK_SHIFT) < 0;
        if (kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN || status.WasKeyDown || !letterOrDigit || !control || alt || QByteArray("ACVXYZ").contains(static_cast<char>(code)))
            return S_OK;
        args->put_Handled(TRUE);
        QMetaObject::invokeMethod(this, [this, code, shift] {
            qt_sendShortcutOverrideEvent(m_host->window()->windowHandle(), 0, static_cast<int>(code), shift ? Qt::ControlModifier | Qt::ShiftModifier : Qt::ControlModifier);
        }, Qt::QueuedConnection);
        return S_OK;
    }

    void recover(COREWEBVIEW2_PROCESS_FAILED_KIND kind)
    {
        qWarning() << "Awake web process failed:" << static_cast<int>(kind);
        const bool browser = kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED;
        // WebView2 restarts its GPU, utility, and other helper processes itself.
        // A page that is only slow, as on a busy computer, answers again later. Reloading it would discard what the player typed.
        if (!browser && kind != COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED) return;
        if (!m_recovery.isValid() || m_recovery.elapsed() > 60000) {
            m_recovery.start();
            m_recoveries = 0;
        }
        if (++m_recoveries > 3) {
            emit failed(Shell::tr("The Awake web renderer stopped. The widget interface is available."));
            return;
        }
        // The page says hello again and asks for a fresh snapshot, so no launcher state is lost.
        emit recovering();
        if (browser) {
            close();
            create();
        } else if (FAILED(m_view->Reload())) {
            emit failed(Shell::tr("The Awake web renderer stopped. The widget interface is available."));
        }
    }

    Assets* m_assets;
    Host* m_host;
    HWND m_edges = nullptr;
    Transport* m_transport = nullptr;
    ComPtr<ICoreWebView2Environment> m_environment;
    ComPtr<ICoreWebView2Controller> m_controller;
    ComPtr<ICoreWebView2> m_view;
    State m_state = State::Loading;
    int m_generation = 0;
    QElapsedTimer m_startup, m_recovery;
    int m_recoveries = 0;
};
}

bool Engine::runtimeInstalled() { return !runtimeVersion().isEmpty(); }
Engine* Engine::create(Assets* assets, QWidget* parent) { return new WebViewEngine(assets, parent); }
}  // namespace Awake::Web
