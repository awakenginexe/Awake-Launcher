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
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this] { updateArtworkFocus(); repaintSoon(); });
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
        painter.setBrush(QColor(96, 165, 250, 28));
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
    connect(m_timeout, &QTimer::timeout, this, [this] { emit failed(tr("The Awake web interface did not connect. The widget interface is available.")); });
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
        if (m_stopped || m_ready) return;
        m_ready = true;
        m_timeout->stop();
        qInfo() << "Awake frontend ready" << m_started.elapsed() << "ms";
        m_loading->hide();
        m_engine->widget()->show();
        m_engine->widget()->setFocus();
        setSuspended(m_suspended);
        updateArtworkFocus();
    });
    m_started.start();
    m_timeout->start(20000);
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
    updateArtworkFocus();
}

void Shell::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    window()->installEventFilter(this);
    // Windows also sends show events around minimizing.
    setSuspended(window()->isMinimized());
    updateArtworkFocus();
}

bool Shell::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == window()) {
        if (event->type() == QEvent::WindowStateChange)
            setSuspended(window()->isMinimized() || !isVisible());
        if (event->type() == QEvent::WindowActivate || event->type() == QEvent::WindowDeactivate || event->type() == QEvent::WindowStateChange) {
            updateArtworkFocus();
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

void Shell::updateArtworkFocus()
{
    if (!m_bridge) return;
    m_bridge->setArtworkFocused(!m_suspended && isVisible() && !window()->isMinimized() && window()->isActiveWindow() && qApp->applicationState() == Qt::ApplicationActive);
}

void Shell::setSuspended(bool suspended)
{
    if (m_stopped) return;
    m_suspended = suspended;
    if (m_bridge) m_bridge->setActive(!suspended);
    m_engine->setState(!m_ready ? Engine::State::Loading : suspended ? Engine::State::Suspended : Engine::State::Active);
}

void Shell::focusSearch()
{
    if (m_stopped || !m_ready) return;
    m_engine->widget()->setFocus(Qt::ShortcutFocusReason);
    m_engine->runScript("(() => { const search = document.getElementById('instance-search'); if (search && !search.disabled) { search.focus(); search.select(); } })()");
}
}  // namespace Awake::Web
