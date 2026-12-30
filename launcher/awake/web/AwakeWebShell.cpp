// SPDX-License-Identifier: GPL-3.0-only
#include "AwakeWebShell.h"
#include "AwakeWebAssets.h"
#include "AwakeWebBridge.h"
#include "AwakeWebEngine.h"
#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QEvent>
#include <QLabel>
#include <QPainter>
#include <QTimer>
#include <QVBoxLayout>

namespace Awake::Web {
Shell::Shell(QWidget* parent) : QWidget(parent)
{
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this] { repaintSoon(); });
    setObjectName("awakeWebShell");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_loading = new QLabel(this);
    m_loading->setObjectName("awakeStartupSkeleton");
    m_loading->setAccessibleName(tr("Loading Awake…"));
    QPixmap skeleton(360, 160);
    skeleton.fill(Qt::transparent);
    {
        QPainter painter(&skeleton);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 255, 255, 12));
        painter.drawRoundedRect(QRectF(0, 0, 360, 40), 8, 8);
        painter.drawRoundedRect(QRectF(0, 56, 280, 40), 8, 8);
        painter.drawRoundedRect(QRectF(0, 112, 320, 40), 8, 8);
    }
    m_loading->setPixmap(skeleton);
    m_loading->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_loading);
    m_assets = new Assets(this);
    m_engine = Engine::create(m_assets, this);
    m_engine->widget()->setObjectName("awakeWebView");
    layout->addWidget(m_engine->widget(), 1);
    m_engine->widget()->hide();
    m_timeout = new QTimer(this);
    m_timeout->setSingleShot(true);
    m_timeout->setInterval(20000);
    connect(m_timeout, &QTimer::timeout, this, [this] {
        // A page that recovers while the window is minimized cannot connect before the player returns.
        if (m_ready && m_suspended) m_timeout->start();
        else emit failed(tr("The Awake web interface did not connect. The widget interface is available."));
    });
    connect(m_engine, &Engine::recovering, this, [this] { m_timeout->start(); });
    connect(m_engine, &Engine::failed, this, [this](const QString& reason) { if (!m_stopped) emit failed(reason); });
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &Shell::shutdown);
}

Shell::~Shell()
{
    shutdown();
}

void Shell::start(Bridge* bridge)
{
    m_bridge = bridge;
    connect(bridge, &Bridge::ready, this, [this] {
        m_timeout->stop();
        if (m_stopped || m_ready) return;
        m_ready = true;
        qInfo() << "Awake frontend ready" << m_started.elapsed() << "ms";
        m_loading->hide();
        m_engine->widget()->show();
        m_engine->widget()->setFocus();
        setSuspended(m_suspended);
    });
    m_started.start();
    m_timeout->start();
    m_engine->load(bridge);
}

void Shell::shutdown()
{
    if (m_stopped) return;
    m_stopped = true;
    m_timeout->stop();
    if (m_bridge) {
        m_bridge->setActive(false);
        // Legacy fallback can be requested from the bridge's current call; let that call return before deletion.
        m_bridge->deleteLater();
    }
    m_bridge = nullptr;
    // The browser must go while QApplication and its graphics integration are still alive.
    delete m_engine;
    m_engine = nullptr;
    delete m_assets;
    m_assets = nullptr;
}

void Shell::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    setSuspended(true);
}

void Shell::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    window()->installEventFilter(this);
    // Windows also sends show events around minimizing.
    setSuspended(window()->isMinimized());
}

bool Shell::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == window()) {
        if (event->type() == QEvent::WindowStateChange)
            setSuspended(window()->isMinimized() || !isVisible());
        if (event->type() == QEvent::WindowActivate || event->type() == QEvent::WindowDeactivate || event->type() == QEvent::WindowStateChange) {
            repaintSoon();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void Shell::repaintSoon()
{
    // A composed frame can be dropped when activation changes, and an idle page presents no new one.
    for (const int delay : {0, 250, 1000})
        QTimer::singleShot(delay, this, [this] { if (m_engine) m_engine->repaint(); });
}

void Shell::setSuspended(bool suspended)
{
    if (m_stopped) return;
    m_suspended = suspended;
    if (m_timeout->isActive()) m_timeout->start();
    if (m_bridge) m_bridge->setActive(!suspended);
    m_engine->setState(!m_ready ? Engine::State::Loading : suspended ? Engine::State::Suspended : Engine::State::Active);
}

void Shell::focusSearch()
{
    if (m_stopped || !m_ready) return;
    m_engine->widget()->setFocus(Qt::ShortcutFocusReason);
    // The page decides what the shortcut means; it opens the library first when another page is shown.
    m_engine->runScript("document.dispatchEvent(new KeyboardEvent('keydown', { key: 'f', ctrlKey: true, bubbles: true, cancelable: true }))");
}
}  // namespace Awake::Web
