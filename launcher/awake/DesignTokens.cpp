// SPDX-License-Identifier: GPL-3.0-only
#include "DesignTokens.h"

namespace Awake {
QColor color(Color token)
{
    switch (token) {
        case Color::Background:
            return QColor("#0f1113");
        case Color::Elevated:
            return QColor("#17191c");
        case Color::Secondary:
            return QColor("#1e2125");
        case Color::Text:
            return QColor("#eceef0");
        case Color::SecondaryText:
            return QColor("#a5abb3");
        case Color::DisabledText:
            return QColor("#757c85");
        case Color::Border:
            return QColor("#757c85");
        case Color::Accent:
            return QColor("#3db4ff");
        case Color::AccentHover:
            return QColor("#66c5ff");
        case Color::Success:
            return QColor("#5fd38d");
        case Color::Warning:
            return QColor("#f2b84b");
        case Color::Error:
            return QColor("#ff6b6b");
        case Color::Selection:
            return QColor("#1f3a4d");
        case Color::Focus:
            return QColor("#66c5ff");
    }
    return {};
}

QPalette palette()
{
    QPalette result;
    result.setColor(QPalette::Window, color(Color::Background));
    result.setColor(QPalette::WindowText, color(Color::Text));
    result.setColor(QPalette::Base, color(Color::Elevated));
    result.setColor(QPalette::AlternateBase, color(Color::Secondary));
    result.setColor(QPalette::Text, color(Color::Text));
    result.setColor(QPalette::Button, color(Color::Secondary));
    result.setColor(QPalette::ButtonText, color(Color::Text));
    result.setColor(QPalette::Light, color(Color::Border));
    result.setColor(QPalette::Mid, color(Color::Border));
    result.setColor(QPalette::Dark, color(Color::Border));
    result.setColor(QPalette::Shadow, color(Color::Background));
    result.setColor(QPalette::ToolTipBase, color(Color::Secondary));
    result.setColor(QPalette::ToolTipText, color(Color::Text));
    result.setColor(QPalette::PlaceholderText, color(Color::SecondaryText));
    result.setColor(QPalette::Highlight, color(Color::Selection));
    result.setColor(QPalette::HighlightedText, color(Color::Text));
    result.setColor(QPalette::Link, color(Color::Accent));
    result.setColor(QPalette::BrightText, color(Color::Error));
    for (auto role : { QPalette::WindowText, QPalette::Text, QPalette::ButtonText })
        result.setColor(QPalette::Disabled, role, color(Color::DisabledText));
    return result;
}
}  // namespace Awake
