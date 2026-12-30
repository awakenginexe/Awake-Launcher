#include "AwakeTitleBar.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QMouseEvent>
#include <QPainter>
#include <QIcon>
#include <QPainterPath>
#include <QFontDatabase>
#include "Application.h"
#include "BuildConfig.h"

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
constexpr int titleBarHeight = 40;

class BrandTitleLabel final : public QLabel {
public:
    using QLabel::QLabel;
protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const auto split = text().lastIndexOf(' ');
        const auto brand = split < 0 ? text() : text().first(split);
        const auto version = split < 0 ? QString() : text().sliced(split + 1);
        QPainterPath brandPath;
        brandPath.addText(0, 0, font(), brand);
        QPainterPath versionPath;
        versionPath.addText(fontMetrics().horizontalAdvance(brand + ' '), 0, font(), version);
        const auto bounds = brandPath.united(versionPath).boundingRect();
        painter.translate(0, (height() - bounds.height()) / 2.0 - bounds.top());
        painter.fillPath(brandPath, Qt::white);
        const auto versionBounds = versionPath.boundingRect();
        QLinearGradient gradient(versionBounds.topLeft(), versionBounds.topRight());
        gradient.setColorAt(0, QColor("#8fd4ff"));
        gradient.setColorAt(1, QColor("#3db4ff"));
        painter.fillPath(versionPath, gradient);
    }
};

// Windows caption button. Its symbol is drawn: one the interface font lacks would make Qt search every installed font at startup.
class CaptionButton final : public QPushButton {
public:
    enum class Symbol { Minimize, Maximize, Close };
    CaptionButton(Symbol symbol, const QString& name, QWidget* parent) : QPushButton(parent), m_symbol(symbol)
    {
        setFixedSize(46, titleBarHeight);
        setToolTip(name);
        setAccessibleName(name);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const bool close = m_symbol == Symbol::Close;
        if (isDown()) painter.fillRect(rect(), close ? QColor("#a82a20") : QColor(255, 255, 255, 14));
        else if (underMouse()) painter.fillRect(rect(), close ? QColor("#c42b1c") : QColor(255, 255, 255, 24));
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(underMouse() ? QColor("#ffffff") : QColor("#a5abb3"), 1));
        const QRectF box(width() / 2 - 4.5, height() / 2 - 4.5, 9, 9);
        if (m_symbol == Symbol::Minimize) {
            painter.drawLine(QPointF(box.left(), box.center().y()), QPointF(box.right(), box.center().y()));
        } else if (close) {
            painter.drawLine(box.topLeft(), box.bottomRight());
            painter.drawLine(box.topRight(), box.bottomLeft());
        } else if (window()->isMaximized()) {
            painter.drawRoundedRect(box.adjusted(0, 2, -2, 0), 1, 1);
            painter.drawPolyline(QPolygonF{{box.left() + 2.5, box.top()}, box.topRight(), {box.right(), box.bottom() - 2.5}});
        } else {
            painter.drawRoundedRect(box, 1, 1);
        }
    }

private:
    Symbol m_symbol;
};
}

AwakeTitleBar::AwakeTitleBar(QWidget* targetWindow, QWidget* parent)
    : QWidget(parent), m_window(targetWindow)
{
    setObjectName("awakeTitleBar");
    setFixedHeight(titleBarHeight);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(14, 0, 0, 0);
    layout->setSpacing(8);

    // App Logo
    m_logoLabel = new QLabel(this);
    m_logoLabel->setObjectName("titleBarLogo");
    m_logoLabel->setFixedSize(24, 24);
    m_logoLabel->setPixmap(APPLICATION->logo().pixmap(24, 24));
    layout->addWidget(m_logoLabel, 0, Qt::AlignVCenter);

    static const int bayonFont = QFontDatabase::addApplicationFont(QStringLiteral(":/awake/fonts/Bayon-Regular.ttf"));
    Q_UNUSED(bayonFont);
    const QString titleText = APPLICATION->applicationDisplayName().toUpper();

    m_titleLabel = new BrandTitleLabel(titleText, this);
    m_titleLabel->setObjectName("awakeBrandTitle");
    QFont titleFont(QStringLiteral("Bayon"));
    titleFont.setPixelSize(22);
    m_titleLabel->setFont(titleFont);
    m_titleLabel->setStyleSheet(QStringLiteral("font-family: 'Bayon'; font-size: 22px; font-weight: 400;"));
    layout->addWidget(m_titleLabel, 0, Qt::AlignVCenter);

    layout->addStretch();

    auto* controls = new QHBoxLayout;
    controls->setSpacing(0);
    m_minButton = new CaptionButton(CaptionButton::Symbol::Minimize, tr("Minimize"), this);
    m_maxButton = new CaptionButton(CaptionButton::Symbol::Maximize, tr("Maximize"), this);
    m_closeButton = new CaptionButton(CaptionButton::Symbol::Close, tr("Close"), this);
    for (auto* button : {m_minButton, m_maxButton, m_closeButton}) controls->addWidget(button);
    layout->addLayout(controls);

    connect(m_minButton, &QPushButton::clicked, this, [this]() {
        if (m_window) m_window->showMinimized();
    });

    connect(m_maxButton, &QPushButton::clicked, this, [this]() {
        if (!m_window) return;
        if (m_window->isMaximized()) {
            m_window->showNormal();
        } else {
            m_window->showMaximized();
        }
    });

    connect(m_closeButton, &QPushButton::clicked, this, [this]() {
        if (m_window) m_window->close();
    });
}

void AwakeTitleBar::setTitle(const QString& title)
{
    if (m_titleLabel) {
        m_titleLabel->setText(title.toUpper());
    }
}

void AwakeTitleBar::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_window) {
#if defined(Q_OS_WIN)
        ReleaseCapture();
        SendMessage(reinterpret_cast<HWND>(m_window->winId()), WM_NCLBUTTONDOWN, HTCAPTION, 0);
        event->accept();
        return;
#else
        m_dragPosition = event->globalPosition().toPoint() - m_window->frameGeometry().topLeft();
        event->accept();
#endif
    } else {
        QWidget::mousePressEvent(event);
    }
}

void AwakeTitleBar::mouseMoveEvent(QMouseEvent* event)
{
    if (event->buttons() & Qt::LeftButton && !m_dragPosition.isNull() && m_window) {
        m_window->move(event->globalPosition().toPoint() - m_dragPosition);
        event->accept();
    } else {
        QWidget::mouseMoveEvent(event);
    }
}

void AwakeTitleBar::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_window) {
        if (m_window->isMaximized()) {
            m_window->showNormal();
        } else {
            m_window->showMaximized();
        }
        event->accept();
    } else {
        QWidget::mouseDoubleClickEvent(event);
    }
}

void AwakeTitleBar::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter(this).fillRect(rect(), QColor("#0b0c0e"));
}
