// SPDX-License-Identifier: GPL-3.0-only
#include "AwakeTheme.h"
#include <QCoreApplication>
#include <QFontDatabase>
#include <QLocale>
#include "Application.h"
#include "settings/SettingsObject.h"
#include "DesignTokens.h"

namespace Awake {
bool useRegularUiFont()
{
    auto language = APPLICATION->settings()->get("Language").toString();
    if (language.isEmpty()) language = QLocale().name();
    return language.startsWith("en", Qt::CaseInsensitive) || language.startsWith("th", Qt::CaseInsensitive);
}
QString Theme::id()
{
    return "awake-dark";
}
QString Theme::name()
{
    return QCoreApplication::translate("AwakeTheme", "Awake Dark");
}
QPalette Theme::colorScheme()
{
    return palette();
}
QColor Theme::fadeColor()
{
    return color(Color::Background);
}
QString Theme::appStyleSheet()
{
    static const auto fonts = [] {
        for (const auto& file : {"K2D-Regular.ttf", "K2D-Medium.ttf", "K2D-SemiBold.ttf", "K2D-Bold.ttf"})
            QFontDatabase::addApplicationFont(QStringLiteral(":/awake/fonts/") + file);
        return true;
    }();
    Q_UNUSED(fonts);
#ifdef Q_OS_WIN
    const auto traditional = APPLICATION->settings()->get("Language").toString() == "zh_TW";
    QFontDatabase::setApplicationFallbackFontFamilies(QChar::Script_Han,
        traditional ? QStringList{"Microsoft JhengHei UI", "Microsoft JhengHei", "Microsoft YaHei UI", "Microsoft YaHei"}
                    : QStringList{"Microsoft YaHei UI", "Microsoft YaHei", "Microsoft JhengHei UI", "Microsoft JhengHei"});
#endif
    auto stylesheet = QString(R"(
        /* Global & Dialog Base */
        QWidget {
            font-family: "K2D", "Segoe UI", -apple-system, BlinkMacSystemFont, "Segoe UI Variable Text", sans-serif;
            font-size: 12px;
            color: #eceef0;
        }
        QDialog, QMainWindow {
            background-color: #0f1113;
            color: #eceef0;
        }
        QDialog#PageDialog, QDialog#NewInstanceDialog, QDialog#SetupWizard, QWizard#SetupWizard {
            background-color: #17191c;
        }
        PageContainer, QWidget#PageContainer, QWidget#pageContainer {
            background-color: #17191c;
        }
        QWidget#modalHeaderBar {
            background: rgba(30, 33, 37, 0.70);
            border-bottom: 1px solid rgba(255, 255, 255, 0.11);
            border-top-left-radius: 10px;
            border-top-right-radius: 10px;
        }
        QLabel#modalTitleLabel {
            font-size: 13px;
            font-weight: 600;
            color: #eceef0;
            letter-spacing: 0.3px;
        }
        QPushButton#modalCloseButton {
            background: transparent;
            color: #a5abb3;
            border: none;
            border-radius: 6px;
            font-size: 13px;
            font-weight: bold;
            min-width: 28px;
            max-width: 28px;
            min-height: 28px;
            max-height: 28px;
            padding: 0;
        }
        QPushButton#modalCloseButton:hover {
            background: rgba(255, 107, 107, 0.22);
            color: #ff8a8a;
        }
        QPushButton#modalCloseButton:pressed {
            background: rgba(255, 107, 107, 0.38);
            color: #ffffff;
        }
        QFrame#instanceInfoCard {
            background: rgba(30, 33, 37, 0.65);
            border: 1px solid rgba(255, 255, 255, 0.11);
            border-radius: 10px;
        }
        QFrame#versionFilterCard, QFrame#loaderFilterCard {
            background: rgba(30, 33, 37, 0.50);
            border: 1px solid rgba(255, 255, 255, 0.10);
            border-radius: 8px;
        }
        QLineEdit#versionSearch {
            background: #0f1113;
            border: 1px solid rgba(255, 255, 255, 0.14);
            border-radius: 6px;
            padding: 6px 10px;
            color: #eceef0;
            margin-bottom: 4px;
        }
        QLineEdit#versionSearch:focus {
            border-color: #3db4ff;
            background: #1e2125;
        }
        QToolButton#iconButton {
            background: rgba(38, 42, 47, 0.75);
            border: 1.5px solid rgba(255, 255, 255, 0.17);
            border-radius: 12px;
            padding: 4px;
            min-width: 64px;
            max-width: 64px;
            min-height: 64px;
            max-height: 64px;
        }
        QToolButton#iconButton:hover {
            background: rgba(61, 180, 255, 0.20);
            border-color: rgba(61, 180, 255, 0.55);
        }
        /* Login Hero & Setup Wizard */
        QWizard QPushButton {
            min-width: 84px;
            min-height: 30px;
            padding: 6px 16px;
            border-radius: 6px;
            font-weight: 500;
        }
        QFrame#loginHeroCard {
            background: transparent;
            border: none;
        }
        QLabel#loginBadge {
            background: transparent;
            border: none;
        }
        QLabel#loginTitle {
            font-size: 24px;
            font-weight: 700;
            color: #eceef0;
        }
        QLabel#loginSubtitle {
            font-size: 13px;
            color: #a5abb3;
            line-height: 1.4;
        }
        QWidget#LoginWizardPage QPushButton#pushButton {
            background: #3db4ff;
            color: #04121c;
            border: 1px solid rgba(255, 255, 255, 0.20);
            border-radius: 8px;
            font-size: 13px;
            font-weight: 600;
            min-height: 44px;
            padding: 0 20px;
        }
        QWidget#LoginWizardPage QPushButton#pushButton:hover {
            background: #66c5ff;
            border-color: rgba(255, 255, 255, 0.35);
        }
        QWidget#LoginWizardPage QPushButton#pushButton:pressed {
            background: #2b9fe8;
        }
        QWidget#LoginWizardPage QPushButton#pushButton:focus {
            border: 2px solid #eceef0;
        }
        QLabel#loginSkipHint {
            color: #a5abb3;
            font-size: 12px;
        }
        Line#line {
            border: none;
            background: rgba(255, 255, 255, 0.10);
            max-height: 1px;
            min-height: 1px;
            margin: 4px 0;
        }
        QToolBar {
            border: none;
            spacing: 6px;
            padding: 8px;
            background: transparent;
        }
        QMenu, QToolTip {
            background: #17191c;
            color: #eceef0;
            border: 1px solid rgba(255, 255, 255, 0.11);
            border-radius: 6px;
            padding: 4px;
        }
        QMenu::item {
            padding: 7px 20px;
            border-radius: 4px;
        }
        QMenu::item:selected {
            background: rgba(61, 180, 255, 0.20);
            color: #66c5ff;
        }

        /* Settings Page Navigation Sidebar */
        PageView, QListView#pageList {
            background: #17191c;
            border: none;
            border-right: 1px solid rgba(255, 255, 255, 0.07);
            padding: 8px 6px;
            outline: none;
        }
        PageView::item, QListView#pageList::item {
            padding: 7px 12px;
            border-radius: 6px;
            margin: 2px 2px;
            color: #a5abb3;
            border: 1px solid transparent;
        }
        PageView::item:hover, QListView#pageList::item:hover {
            background: rgba(255, 255, 255, 0.06);
            color: #eceef0;
        }
        PageView::item:selected, QListView#pageList::item:selected {
            background: rgba(61, 180, 255, 0.18);
            color: #66c5ff;
            font-weight: 600;
            border-left: 3px solid #3db4ff;
        }

        /* Page Headers & Headings */
        QLabel#pageHeader {
            font-size: 16px;
            font-weight: 600;
            color: #eceef0;
            padding-bottom: 4px;
        }

        /* Group Boxes - Modern Card Appearance */
        QGroupBox {
            font-size: 12px;
            font-weight: 600;
            color: #66c5ff;
            border: 1px solid rgba(255, 255, 255, 0.10);
            border-radius: 8px;
            margin-top: 18px;
            padding-top: 20px;
            padding-bottom: 12px;
            padding-left: 14px;
            padding-right: 14px;
            background: rgba(30, 33, 37, 0.50);
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            subcontrol-position: top left;
            left: 12px;
            top: 2px;
            padding: 0 6px;
            color: #66c5ff;
            font-weight: 600;
            background: transparent;
        }
    )") + QString(R"(
        /* Inputs & Controls */
        QLineEdit, QSpinBox, QDoubleSpinBox {
            background: #0f1113;
            color: #eceef0;
            border: 1px solid rgba(255, 255, 255, 0.11);
            border-radius: 6px;
            padding: 6px 10px;
            selection-background-color: #1f6a99;
            selection-color: #ffffff;
        }
        QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover {
            border-color: rgba(61, 180, 255, 0.35);
        }
        QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus {
            border: 1px solid #3db4ff;
            background: #1e2125;
        }
        QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled {
            background: rgba(255, 255, 255, 0.02);
            color: #757c85;
            border-color: rgba(255, 255, 255, 0.04);
        }

        /* Combo Boxes */
        QComboBox {
            background: #0f1113;
            color: #eceef0;
            border: 1px solid rgba(255, 255, 255, 0.11);
            border-radius: 6px;
            padding: 5px 10px;
            min-height: 22px;
        }
        QComboBox:hover {
            border-color: rgba(61, 180, 255, 0.35);
        }
        QComboBox:focus {
            border: 1px solid #3db4ff;
        }
        QComboBox::drop-down {
            subcontrol-origin: padding;
            subcontrol-position: top right;
            width: 22px;
            border-left: none;
        }
        QComboBox QAbstractItemView {
            background: #17191c;
            color: #eceef0;
            border: 1px solid rgba(255, 255, 255, 0.14);
            selection-background-color: rgba(61, 180, 255, 0.22);
            selection-color: #66c5ff;
            border-radius: 6px;
            padding: 4px;
            outline: none;
        }

        /* Buttons */
        QPushButton {
            background: rgba(255, 255, 255, 0.07);
            color: #eceef0;
            border: 1px solid rgba(255, 255, 255, 0.10);
            border-radius: 6px;
            padding: 6px 14px;
            font-weight: 500;
        }
        QPushButton:hover {
            background: rgba(255, 255, 255, 0.13);
            border-color: rgba(61, 180, 255, 0.30);
            color: #ffffff;
        }
        QPushButton:pressed {
            background: rgba(255, 255, 255, 0.05);
        }
        QPushButton:default {
            background: #3db4ff;
            color: #04121c;
            font-weight: 600;
            border: 1px solid #3db4ff;
        }
        QPushButton:default:hover {
            background: #66c5ff;
            border-color: #66c5ff;
        }
        QPushButton:disabled {
            background: rgba(255, 255, 255, 0.02);
            color: #757c85;
            border-color: transparent;
        }
        QToolButton {
            background: transparent;
            color: #eceef0;
            border: 1px solid transparent;
            border-radius: 6px;
            padding: 5px;
        }
        QToolButton:hover {
            background: rgba(255, 255, 255, 0.08);
        }

        /* Checkboxes & Radio Buttons */
        QCheckBox, QRadioButton {
            spacing: 8px;
            color: #c9ced4;
        }
        QCheckBox:hover, QRadioButton:hover {
            color: #eceef0;
        }
        QCheckBox:disabled, QRadioButton:disabled {
            color: #757c85;
        }
        QCheckBox::indicator {
            width: 15px;
            height: 15px;
            border-radius: 4px;
            border: 1px solid rgba(61, 180, 255, 0.35);
            background: rgba(30, 33, 37, 0.70);
        }
        QCheckBox::indicator:hover {
            border-color: #3db4ff;
            background: rgba(61, 180, 255, 0.15);
        }
        QCheckBox::indicator:checked {
            background: #3db4ff;
            border-color: #66c5ff;
            image: url(:/awake/icons/check.svg);
        }
        QRadioButton::indicator {
            width: 15px;
            height: 15px;
            border-radius: 8px;
            border: 1px solid rgba(61, 180, 255, 0.35);
            background: rgba(30, 33, 37, 0.70);
        }
        QRadioButton::indicator:hover {
            border-color: #3db4ff;
            background: rgba(61, 180, 255, 0.15);
        }
        QRadioButton::indicator:checked {
            background: #66c5ff;
            border: 4px solid #0f1113;
            border-radius: 8px;
        }

        /* Tab Widgets */
        QTabWidget::pane {
            border: 1px solid rgba(255, 255, 255, 0.10);
            border-radius: 8px;
            background: rgba(30, 33, 37, 0.38);
            padding: 8px;
        }
        QTabBar::tab {
            background: transparent;
            color: #a5abb3;
            padding: 7px 16px;
            border-bottom: 2px solid transparent;
            font-weight: 500;
        }
        QTabBar::tab:hover {
            color: #eceef0;
        }
        QTabBar::tab:selected {
            color: #66c5ff;
            border-bottom: 2px solid #3db4ff;
            font-weight: 600;
        }

        /* Trees & Tables */
        QHeaderView::section {
            background: #17191c;
            color: #a5abb3;
            padding: 6px 10px;
            border: none;
            border-right: 1px solid rgba(255, 255, 255, 0.06);
            border-bottom: 1px solid rgba(255, 255, 255, 0.08);
            font-weight: 600;
            font-size: 11px;
        }
        QTreeView, QTableView {
            background: #0f1113;
            color: #eceef0;
            border: 1px solid rgba(255, 255, 255, 0.08);
            border-radius: 6px;
            gridline-color: rgba(255, 255, 255, 0.04);
            selection-background-color: rgba(61, 180, 255, 0.20);
            selection-color: #66c5ff;
            outline: none;
        }
        QTreeView::item, QTableView::item {
            padding: 5px 8px;
        }
        QTreeView::item:hover, QTableView::item:hover {
            background: rgba(255, 255, 255, 0.06);
        }
        QTreeView::item:selected, QTableView::item:selected {
            background: rgba(61, 180, 255, 0.20);
            color: #66c5ff;
        }

        /* Scrollbars */
        QScrollBar:vertical {
            background: transparent;
            width: 8px;
            margin: 0;
        }
        QScrollBar::handle:vertical {
            background: rgba(255, 255, 255, 0.16);
            border-radius: 4px;
            min-height: 28px;
        }
        QScrollBar::handle:vertical:hover {
            background: rgba(61, 180, 255, 0.50);
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0;
        }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
            background: transparent;
        }
        QScrollBar:horizontal {
            background: transparent;
            height: 8px;
            margin: 0;
        }
        QScrollBar::handle:horizontal {
            background: rgba(255, 255, 255, 0.16);
            border-radius: 4px;
            min-width: 28px;
        }
        QScrollBar::handle:horizontal:hover {
            background: rgba(61, 180, 255, 0.50);
        }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
            width: 0;
        }
        QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
            background: transparent;
        }

        /* Dialog Button Box */
        QDialogButtonBox {
            dialogbuttonbox-buttons-have-icons: 0;
        }
        QDialogButtonBox QPushButton {
            min-width: 78px;
            padding: 6px 16px;
        }

        /* Splitters */
        QSplitter::handle {
            background: rgba(255, 255, 255, 0.06);
            width: 1px;
        }

        /* Retain existing labels / fallback widget definitions */
        QLabel { background: transparent; }
        QLabel#awakeHeading { font-size: 13px; font-weight: 600; color: #eceef0; }
        QLabel#awakeDetailName { font-size: 40px; font-weight: 700; }
        QLabel#awakeWordmark { font-size: 17px; font-weight: 700; letter-spacing: 2px; }
        QLabel#awakeMark { font-size: 25px; font-weight: 700; color: #04121c; background: #3db4ff; border-radius: 10px; }
        QLabel#awakeWorldDescription { font-size: 14px; color: #c9ced4; }
        QLabel#awakeRuntime, QLabel#awakeArtworkCaption { font-size: 11px; color: #a5abb3; }
        QLabel#awakeEmptyHint { font-size: 12px; color: #a5abb3; padding-top: 6px; }
        QWidget#awakeNavigation QAbstractItemView { background: transparent; border: none; }
        QLineEdit#awakeSearch { background: rgba(255,255,255,14); border: 1px solid rgba(255,255,255,28); border-radius: 10px; padding: 7px 9px; }
        QLineEdit#awakeSearch:hover { background: rgba(255,255,255,19); border-color: rgba(255, 255, 255, 31); }
        QLineEdit#awakeSearch:focus { background: rgba(255,255,255,22); border: 1px solid #3db4ff; }
        QWidget#awakeNavigation QComboBox { background: rgba(255,255,255,10); border: 1px solid rgba(255,255,255,24); border-radius: 8px; padding: 6px 8px; }
        QWidget#awakeNavigation QComboBox:hover { background: rgba(255,255,255,16); border-color: rgba(255, 255, 255, 28); }
        QWidget#awakeNavigation QCheckBox, QWidget#awakeLaunchDock QCheckBox { color: #a5abb3; font-size: 11px; }
        QLabel#awakeMuted { color: #a5abb3; }
        QWidget#awakeDetails { background: #17191c; border-radius: 7px; }
        QToolButton#awakeLaunch { background: #3db4ff; color: #04121c; font-weight: 600; padding: 11px; }
        QToolButton#awakeLaunch:hover { background: #66c5ff; }
        QToolButton#awakeLaunch:disabled { background: #1e2125; color: #757c85; }
        QToolButton#awakeLaunch:focus { border: 2px solid #eceef0; }
        QToolButton#btnPrimaryLaunch {
            background: #3db4ff;
            color: #04121c;
            font-weight: 600;
            border: 1px solid rgba(255, 255, 255, 0.20);
            border-radius: 6px;
            padding: 5px 14px;
        }
        QToolButton#btnPrimaryLaunch:hover {
            background: #66c5ff;
            border-color: rgba(255, 255, 255, 0.35);
        }
        QToolButton#btnPrimaryLaunch:disabled {
            background: #1e2125;
            color: #757c85;
            border-color: transparent;
        }
        QToolButton#btnPrimaryLaunch:focus {
            border: 2px solid #eceef0;
        }
        QWidget#awakeOuterContainer {
            background-color: #0f1113;
        }
    )") + QString(R"(
        /* AwakeTitleBar - Discord-style custom title bar */
        QWidget#awakeTitleBar {
            background-color: #0f1113;
            border-bottom: 1px solid rgba(255, 255, 255, 0.10);
        }
        QLabel#titleBarLogo {
              margin: 0;
        }
        QLabel#titleBarText {
            font-size: 11px;
            font-weight: 600;
            color: #a5abb3;
            letter-spacing: 0.4px;
        }
        /* ProgressDialog - Modern Download Status Popup */
        QDialog#ProgressDialog {
            background-color: #17191c;
            border: 1px solid rgba(255, 255, 255, 0.15);
            border-radius: 12px;
        }
        QLabel#globalStatusLabel {
            font-size: 13px;
            font-weight: 600;
            color: #eceef0;
        }
        QLabel#globalStatusDetailsLabel {
            font-size: 11px;
            color: #a5abb3;
        }
        QProgressBar#globalProgressBar, SubTaskProgressBar QProgressBar {
            background-color: rgba(23, 25, 28, 0.85);
            border: 1px solid rgba(255, 255, 255, 0.13);
            border-radius: 8px;
            text-align: center;
            color: #eceef0;
            font-size: 11px;
            font-weight: 600;
            min-height: 18px;
            max-height: 18px;
        }
        QProgressBar#globalProgressBar::chunk, SubTaskProgressBar QProgressBar::chunk {
            background: #3db4ff;
            border-radius: 7px;
        }
        QPushButton#skipButton {
            background-color: rgba(255, 107, 107, 0.14);
            border: 1px solid rgba(255, 107, 107, 0.35);
            border-radius: 8px;
            color: #ffb3b3;
            font-size: 12px;
            font-weight: 600;
            padding: 7px 18px;
        }
        QPushButton#skipButton:hover {
            background-color: rgba(255, 107, 107, 0.28);
            border-color: rgba(255, 107, 107, 0.60);
            color: #ffffff;
        }
        QPushButton#skipButton:pressed {
            background-color: rgba(255, 107, 107, 0.42);
        }
        QScrollArea#taskProgressScrollArea {
            background: transparent;
            border: 1px solid rgba(255, 255, 255, 0.07);
            border-radius: 8px;
        }
        QWidget#taskProgressContainer {
            background: transparent;
        }
        SubTaskProgressBar {
            background: rgba(30, 33, 37, 0.50);
            border-radius: 6px;
            padding: 4px;
        }
        SubTaskProgressBar QLabel {
            font-size: 11px;
            color: #c9ced4;
        }

        /* Modern Dark Glass Menus */
        QMenu {
            background-color: #17191c;
            border: 1px solid rgba(255, 255, 255, 0.14);
            border-radius: 8px;
            padding: 6px;
            color: #eceef0;
        }
        QMenu::item {
            padding: 6px 20px 6px 12px;
            border-radius: 5px;
            color: #c9ced4;
            font-size: 12px;
        }
        QMenu::item:selected {
            background-color: rgba(61, 180, 255, 0.20);
            color: #ffffff;
        }
        QMenu::item:disabled {
            color: #4a5058;
        }
        QMenu::separator {
            height: 1px;
            background: rgba(255, 255, 255, 0.08);
            margin: 4px 6px;
        }
    )");
    if (useRegularUiFont()) {
        stylesheet += "QWidget { font-family: K2D; font-weight: 400; }";
    }
    return stylesheet;
}
}  // namespace Awake
