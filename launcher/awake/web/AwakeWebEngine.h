// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QObject>
#include <QVariant>
#include <functional>

class QWidget;
namespace Awake::Web {
class Assets;
class Bridge;

// Process-wide setup that must happen before QApplication exists.
void initialize();

// The embedded browser behind Shell. Launcher_WEB_ENGINE picks the one implementation that is compiled in.
class Engine : public QObject {
    Q_OBJECT
public:
    enum class State { Loading, Active, Suspended };
    static Engine* create(Assets* assets, QWidget* parent);
    // WebView2 belongs to Windows, not to the launcher, so it can be missing.
    static bool runtimeInstalled();
    using QObject::QObject;

    virtual QWidget* widget() const = 0;
    // Opens awake://ui/ with the bridge reachable from the page.
    virtual void load(Bridge* bridge) = 0;
    virtual void setState(State state) = 0;
    virtual void runScript(const QString& script, const std::function<void(const QVariant&)>& done = {}) = 0;
    virtual void repaint() {}
signals:
    // The page is being loaded again after a crash; the bridge's ready signal follows when it has connected.
    void recovering();
    void failed(const QString& reason);
};
}  // namespace Awake::Web
