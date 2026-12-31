// SPDX-License-Identifier: GPL-3.0-only
#include "AwakePopupDialog.h"

#include <QEvent>
#include <QApplication>
#include <QColor>
#include <QColorDialog>
#include <QFileDialog>
#include <QFontDialog>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLayout>
#include <QLinearGradient>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QShowEvent>
#include <QSize>
#include <QVBoxLayout>
#include <QWindow>
#include <QWizard>

#include "Application.h"
#include "awake/AwakeTheme.h"
#include "settings/SettingsObject.h"
#include "ui/MainWindow.h"

namespace {
void paintPanel(QPainter& painter, const QRectF& bounds)
{
    painter.setRenderHint(QPainter::Antialiasing);
    QLinearGradient glass(bounds.topLeft(), bounds.bottomLeft());
    glass.setColorAt(0.0, QColor(30, 33, 37, 246));
    glass.setColorAt(0.5, QColor(25, 27, 31, 248));
    glass.setColorAt(1.0, QColor(23, 25, 28, 250));
    painter.setBrush(glass);
    painter.setPen(QPen(QColor(255, 255, 255, 30), 1));
    painter.drawRoundedRect(bounds.adjusted(.5, .5, -.5, -.5), 18, 18);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(255, 255, 255, 22), 1));
    painter.drawRoundedRect(bounds.adjusted(1.5, 1.5, -1.5, -1.5), 17, 17);
}

void paintClose(QPainter& painter, const QRectF& bounds, const QPushButton* button)
{
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor(button->isDown() ? "#1e2125" : button->underMouse() ? "#30353b" : "#262a2f"));
    painter.setPen(QPen(QColor(button->hasFocus() ? "#3db4ff" : "#4a5058"), button->hasFocus() ? 2 : 1));
    painter.drawRoundedRect(bounds.adjusted(1, 1, -1, -1), 8, 8);
    painter.setPen(QPen(QColor("#eceef0"), 2, Qt::SolidLine, Qt::RoundCap));
    const auto center = bounds.center();
    painter.drawLine(center + QPointF(-4.5, -4.5), center + QPointF(4.5, 4.5));
    painter.drawLine(center + QPointF(-4.5, 4.5), center + QPointF(4.5, -4.5));
}

QString popupStyleSheet()
{
    const auto regularFont = Awake::useRegularUiFont();
    return QStringLiteral(
        "QWidget { font-family: K2D; %1 }"
        "QWidget#awakePopupPanel { background: transparent; border: none; border-radius: 18px; color: #eceef0; }"
        "QLabel { color: #d5d9dd; background: transparent; }"
        "QLabel[role=title] { font-size: 22px; font-weight: %2; color: #eceef0; }"
        "QLabel[role=muted] { color: #a5abb3; }"
        "QLineEdit, QComboBox { color: #eceef0; background: #0f1113; border: 1px solid #4a5058; border-radius: 8px; padding: 9px 12px; font-size: 14px; selection-background-color: #1f6a99; selection-color: #ffffff; }"
        "QLineEdit:focus, QComboBox:focus { border: 2px solid #3db4ff; padding: 8px 11px; }"
        "QComboBox::drop-down { border: none; width: 28px; }"
        "QComboBox QAbstractItemView { color: #eceef0; background: #0f1113; border: 1px solid #4a5058; selection-background-color: #262a2f; selection-color: #eceef0; outline: 0; padding: 4px; }"
        "QCheckBox { color: #d5d9dd; spacing: 8px; font-size: 13px; background: transparent; }"
        "QCheckBox::indicator { width: 16px; height: 16px; border-radius: 4px; border: 1px solid #4a5058; background: #0f1113; }"
        "QCheckBox::indicator:checked { background: #3db4ff; border-color: #3db4ff; }"
        "QPlainTextEdit { color: #d5d9dd; background: #0f1113; border: 1px solid #2b2f34; border-radius: 8px; padding: 10px; font-family: Consolas, monospace; font-size: 12px; selection-background-color: #1f6a99; selection-color: #ffffff; }"
        "QPushButton, QPushButton:default { font-weight: %3; color: #eceef0; background: #262a2f; border: 1px solid #4a5058; border-radius: 8px; padding: 9px 15px; }"
        "QPushButton:hover { background: #30353b; border-color: #5a616a; }"
        "QPushButton:focus { border: 2px solid #3db4ff; padding: 8px 14px; }"
        "QPushButton:disabled { color: #757c85; background: #1e2125; border-color: #2b2f34; }"
        "QPushButton[primary=true] { background: #3db4ff; border-color: #3db4ff; color: #04121c; }"
        "QPushButton[primary=true]:hover { background: #66c5ff; }"
        "QScrollArea { background: transparent; border: none; }"
        "QWidget#downloadRows { background: transparent; }"
        "QFrame#downloadRow { background: #1e2125; border: 1px solid #2b2f34; border-radius: 10px; }")
        .arg(regularFont ? QStringLiteral("font-weight: 400;") : QString{})
        .arg(600)
        .arg(regularFont ? 500 : 400);
}

class PopupPanel : public QWidget {
public:
    using QWidget::QWidget;
protected:
    void paintEvent(QPaintEvent*) override {}
};

class PopupCloseButton : public QPushButton {
public:
    using QPushButton::QPushButton;
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        paintClose(painter, rect(), this);
    }
};

// Pickers belong to the platform, and the house popups, the setup wizard and the progress window draw their own frame. A dialog
// without a layout places its own children, which the title strip would cover.
bool plainDialog(const QDialog* dialog)
{
    return dialog->isWindow() && dialog->layout() && !dialog->windowFlags().testFlag(Qt::FramelessWindowHint) && !qobject_cast<const QFileDialog*>(dialog) &&
           !qobject_cast<const QColorDialog*>(dialog) && !qobject_cast<const QFontDialog*>(dialog) && !qobject_cast<const QWizard*>(dialog);
}

Qt::Edges resizeEdges(const QWidget* dialog, QPoint pos)
{
    constexpr int grip = 8;
    Qt::Edges edges;
    if (dialog->minimumSize() == dialog->maximumSize())
        return edges;
    if (pos.x() < grip)
        edges |= Qt::LeftEdge;
    else if (pos.x() >= dialog->width() - grip)
        edges |= Qt::RightEdge;
    if (pos.y() < grip)
        edges |= Qt::TopEdge;
    else if (pos.y() >= dialog->height() - grip)
        edges |= Qt::BottomEdge;
    return edges;
}

Qt::CursorShape edgeCursor(Qt::Edges edges)
{
    if (edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge))
        return Qt::SizeFDiagCursor;
    if (edges == (Qt::RightEdge | Qt::TopEdge) || edges == (Qt::LeftEdge | Qt::BottomEdge))
        return Qt::SizeBDiagCursor;
    return edges & (Qt::LeftEdge | Qt::RightEdge) ? Qt::SizeHorCursor : Qt::SizeVerCursor;
}

void setBackdrop(bool active)
{
    for (auto* window : QApplication::topLevelWidgets())
        if (auto* main = qobject_cast<MainWindow*>(window))
            main->setModalBackdrop(active);
}

// Qt's own message and input boxes, and the older dialogs the advanced editor still opens, are created all over the launcher; dress them here
// instead of at every call site.
class StandardDialogStyle : public QObject {
public:
    using QObject::QObject;
protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        const auto type = event->type();
        // Checked before the cast: a dialog deleted while open is only a QWidget by the time it hides.
        if (type == QEvent::Hide && !event->spontaneous() && watched->isWidgetType() && watched->property("awakeBackdrop").toBool()) {
            watched->setProperty("awakeBackdrop", false);
            setBackdrop(false);
        }
        if (type != QEvent::Polish && type != QEvent::Paint && type != QEvent::WindowTitleChange && type != QEvent::Show && type != QEvent::Resize &&
            type != QEvent::MouseButtonPress && type != QEvent::MouseMove)
            return false;
        auto* dialog = qobject_cast<QDialog*>(watched);
        if (!dialog)
            return false;
        const bool standard = qobject_cast<QMessageBox*>(dialog) || qobject_cast<QInputDialog*>(dialog);
        if (type == QEvent::Polish && !dialog->property("awakeStyled").isValid()) {
            dialog->setProperty("awakeStyled", standard || plainDialog(dialog));
            if (!dialog->property("awakeStyled").toBool())
                return false;
            // The native window already exists here, built opaque, and setWindowFlags keeps it. Drop it so the next one is built translucent; otherwise the corners stay black.
            if (auto* handle = dialog->windowHandle())
                handle->destroy();
            dialog->setAttribute(Qt::WA_TranslucentBackground);
            // Tracking lets the edges show a resize cursor.
            dialog->setMouseTracking(true);
            if (standard) {
                dialog->setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
                dialog->setStyleSheet(popupStyleSheet() + QStringLiteral(
                    "QMessageBox, QInputDialog { background: transparent; border: none; }"
                    "QLabel { font-size: 13px; }"
                    "QLabel#awakeDialogTitle { font-size: 17px; font-weight: 600; color: #eceef0; }"
                    "QPushButton { min-width: 64px; }"
                    "QPushButton:default { background: #3db4ff; border-color: #3db4ff; color: #04121c; }"
                    "QPushButton:default:hover { background: #66c5ff; }"
                    "QTextEdit { color: #d5d9dd; background: #0f1113; border: 1px solid #2b2f34; border-radius: 8px; }"));
            } else {
                // The launcher theme already styles their controls; only the window itself changes.
                dialog->setWindowFlags(dialog->windowFlags() | Qt::FramelessWindowHint);
                dialog->setProperty("awakeGlass", true);
                dialog->setStyleSheet(dialog->styleSheet() + QStringLiteral(
                    "QDialog[awakeGlass=\"true\"] { background: transparent; border: none; }"
                    "QLabel#awakeDialogTitle { font-size: 17px; font-weight: 600; color: #eceef0; background: transparent; }"));
                auto* close = new PopupCloseButton(dialog);
                close->setObjectName(QStringLiteral("awakeDialogClose"));
                close->setAccessibleName(QCoreApplication::translate("AwakePopupDialog", "Close dialog"));
                close->setToolTip(QCoreApplication::translate("AwakePopupDialog", "Close (Esc)"));
                close->setFixedSize(32, 32);
                close->setAutoDefault(false);
                close->setFocusPolicy(Qt::NoFocus);
                connect(close, &QPushButton::clicked, dialog, &QDialog::reject);
            }
        }
        if (!dialog->property("awakeStyled").toBool())
            return false;
        if (type == QEvent::Paint) {
            QPainter painter(dialog);
            paintPanel(painter, dialog->rect());
        }
        if (type == QEvent::Polish || type == QEvent::WindowTitleChange) {
            // The frame that carried the title is gone, so the title moves into the panel.
            auto* title = dialog->findChild<QLabel*>(QStringLiteral("awakeDialogTitle"), Qt::FindDirectChildrenOnly);
            if (!title) {
                title = new QLabel(dialog);
                title->setObjectName(QStringLiteral("awakeDialogTitle"));
                title->move(24, 18);
            }
            title->setText(dialog->windowTitle());
            title->setVisible(!title->text().isEmpty());
            title->adjustSize();
            if (standard)
                dialog->setMinimumWidth(title->isHidden() ? 0 : title->width() + 48);
            // The close button sits in the title strip, so other dialogs keep it even without a title.
            if (dialog->layout())
                dialog->layout()->setContentsMargins(24, standard && title->isHidden() ? 22 : 56, 24, 20);
        }
        if (type == QEvent::Resize) {
            if (auto* close = dialog->findChild<QPushButton*>(QStringLiteral("awakeDialogClose"), Qt::FindDirectChildrenOnly))
                close->move(dialog->width() - close->width() - 14, 12);
        }
        if (type == QEvent::Show && !event->spontaneous() && (standard || dialog->isModal()) && !dialog->property("awakeBackdrop").toBool()) {
            dialog->setProperty("awakeBackdrop", true);
            setBackdrop(true);
        }
        if (type == QEvent::MouseMove || type == QEvent::MouseButtonPress) {
            auto* mouse = static_cast<QMouseEvent*>(event);
            const auto edges = resizeEdges(dialog, mouse->position().toPoint());
            if (type == QEvent::MouseMove) {
                const auto shape = dialog->cursor().shape();
                if (mouse->buttons() == Qt::NoButton && edges)
                    dialog->setCursor(edgeCursor(edges));
                else if (mouse->buttons() == Qt::NoButton && shape >= Qt::SizeVerCursor && shape <= Qt::SizeFDiagCursor)
                    dialog->unsetCursor();
                return false;
            }
            auto* handle = dialog->windowHandle();
            if (mouse->button() != Qt::LeftButton || !handle)
                return false;
            if (edges)
                return handle->startSystemResize(edges);
            // The platform title bar is gone, so the strip that holds the title moves the window instead.
            if (mouse->position().y() < 52)
                return handle->startSystemMove();
        }
        return false;
    }
};
}

AwakePopupDialog::AwakePopupDialog(QWidget* parent)
    : QDialog(parent ? parent : QApplication::activeWindow()),
      m_anchor(parentWidget() ? parentWidget()->window() : nullptr),
      m_panel(new PopupPanel(this)),
      m_content(new QVBoxLayout)
{
    for (auto* ancestor = parentWidget(); ancestor; ancestor = ancestor->parentWidget()) {
        if (!m_anchor || ancestor->width() * ancestor->height() > m_anchor->width() * m_anchor->height())
            m_anchor = ancestor->window();
    }
    // A detached download progress window must not constrain the full-size popup.
    for (auto* window : QApplication::topLevelWidgets()) {
        if (qobject_cast<MainWindow*>(window) && window->isVisible() &&
            (!m_anchor || window->width() * window->height() > m_anchor->width() * m_anchor->height()))
            m_anchor = window;
    }
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowModality(Qt::WindowModal);
    resize(m_panelSize + QSize(40, 40));
    m_panel->setObjectName("awakePopupPanel");
    m_panel->setStyleSheet(popupStyleSheet());
    auto* overlay = new QVBoxLayout(this);
    overlay->setContentsMargins(20, 20, 20, 20);
    overlay->addWidget(m_panel, 0, Qt::AlignCenter);
    auto* layout = new QVBoxLayout(m_panel);
    layout->setContentsMargins(24, 16, 24, 24);
    auto* top = new QHBoxLayout;
    top->addStretch();
    auto* close = new PopupCloseButton(m_panel);
    close->setObjectName(QStringLiteral("awakePopupClose"));
    m_close = close;
    QPixmap closePixmap(40, 40);
    closePixmap.setDevicePixelRatio(2.0);
    closePixmap.fill(Qt::transparent);
    {
        QPainter iconPainter(&closePixmap);
        QPen pen(QColor("#eceef0"), 2.0, Qt::SolidLine, Qt::RoundCap);
        iconPainter.setPen(pen);
        iconPainter.setRenderHint(QPainter::Antialiasing);
        iconPainter.drawLine(QPointF(5.5, 5.5), QPointF(14.5, 14.5));
        iconPainter.drawLine(QPointF(14.5, 5.5), QPointF(5.5, 14.5));
    }
    close->setIcon(QIcon(closePixmap));
    close->setIconSize(QSize(20, 20));
    close->setAccessibleName(QCoreApplication::translate("AwakePopupDialog", "Close dialog"));
    close->setToolTip(QCoreApplication::translate("AwakePopupDialog", "Close (Esc)"));
    close->setFixedSize(36, 36);
    close->setAutoDefault(false);
    close->setStyleSheet(QStringLiteral("QPushButton { font-weight: 400; padding: 0; text-align: center; } QPushButton:focus { padding: 0; }"));
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    top->addWidget(close);
    layout->addLayout(top);
    m_content->setContentsMargins(0, 0, 0, 0);
    m_content->setSpacing(16);
    layout->addLayout(m_content, 1);
    if (m_anchor)
        m_anchor->installEventFilter(this);
}

void AwakePopupDialog::styleStandardDialogs()
{
    qApp->installEventFilter(new StandardDialogStyle(qApp));
}

bool AwakePopupDialog::confirmAccountSetup(QWidget* parent)
{
    AwakePopupDialog popup(parent);
    popup.setObjectName("awakeAccountRequired");
    popup.setPanelSize(QSize(560, 340));
    const auto text = [](const char* source) { return QCoreApplication::translate("AwakePopupDialog", source); };
    auto* heading = new QLabel(text("Add an account to play"), popup.panel());
    heading->setProperty("role", "title");
    heading->setWordWrap(true);
    popup.panelLayout()->addWidget(heading);
    auto* instruction = new QLabel(text("Sign in with the Microsoft account that owns Minecraft. You can add it in the Accounts menu, then come back and press Play."), popup.panel());
    instruction->setWordWrap(true);
    popup.panelLayout()->addWidget(instruction);
    popup.panelLayout()->addStretch();
    auto* actions = new QHBoxLayout;
    actions->addStretch();
    auto* later = new QPushButton(text("Not now"), popup.panel());
    later->setObjectName("accountSetupLater");
    later->setAutoDefault(false);
    connect(later, &QPushButton::clicked, &popup, &QDialog::reject);
    actions->addWidget(later);
    auto* add = new QPushButton(text("Add account"), popup.panel());
    add->setObjectName("accountSetupAdd");
    add->setProperty("primary", true);
    add->setDefault(true);
    connect(add, &QPushButton::clicked, &popup, &QDialog::accept);
    actions->addWidget(add);
    popup.panelLayout()->addLayout(actions);
    add->setFocus();
    return popup.exec() == QDialog::Accepted;
}

void AwakePopupDialog::setPanelSize(const QSize& size)
{
    m_panelSize = size;
    if (!m_anchor)
        resize(m_panelSize + QSize(40, 40));
    syncGeometry();
}

void AwakePopupDialog::setCloseButtonVisible(bool visible)
{
    m_close->setVisible(visible);
}

void AwakePopupDialog::syncGeometry()
{
    if (m_anchor) {
        setGeometry(QRect(m_anchor->mapToGlobal(QPoint(0, 0)), m_anchor->size()));
    }
    m_panel->setFixedSize(m_panelSize.boundedTo(QSize(qMax(1, width() - 40), qMax(1, height() - 40))));
}

void AwakePopupDialog::showEvent(QShowEvent* event)
{
    syncGeometry();
    QDialog::showEvent(event);
    if (!APPLICATION->settings()->get("AwakeReduceMotion").toBool()) {
        setWindowOpacity(0);
        auto* fade = new QPropertyAnimation(this, "windowOpacity", this);
        fade->setDuration(150);
        fade->setStartValue(0.0);
        fade->setEndValue(1.0);
        fade->setEasingCurve(QEasingCurve::OutCubic);
        fade->start(QAbstractAnimation::DeleteWhenStopped);
    } else {
        setWindowOpacity(1);
    }
}

void AwakePopupDialog::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), QColor(8, 9, 11, 165));
    paintPanel(painter, m_panel->geometry());
}

bool AwakePopupDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_anchor && (event->type() == QEvent::Move || event->type() == QEvent::Resize) && isVisible())
        syncGeometry();
    return QDialog::eventFilter(watched, event);
}
