// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <functional>

namespace Awake::Web {
class Bridge;

// Versioned JSON messages between the bundled page and Bridge, for engines without QWebChannel.
//
//   page    {v, type: "hello"}                       starts a session; an older page's session ends here
//   native  {v, type: "welcome", session, methods, signals}
//   page    {type: "call", session, id, method, args}    ids only ever increase within a session
//   native  {type: "result", session, id, value} or {type: "error", session, id, code}
//   native  {type: "event", session, name, args}
//
// Only Bridge's own Q_INVOKABLE methods can be called, and only with exactly the declared JSON types.
class Transport final : public QObject {
    Q_OBJECT
public:
    static constexpr int version = 1;
    static constexpr qsizetype maxMessageSize = 1024 * 1024;
    using Post = std::function<void(const QString& json)>;
    Transport(Bridge* bridge, Post post, QObject* parent = nullptr);
    // The caller has already checked that the message came from the bundled page.
    void receive(const QString& json);
    // A suspended page cannot receive anything, so messages wait here until it resumes.
    void setPaused(bool paused);
private:
    void hello();
    void call(const QJsonObject& message);
    void reply(double id, const QString& type, const QString& key, const QJsonValue& value);
    void event(const QString& name, const QVariantList& args, const QString& latestKey = {});
    void send(QJsonObject message, const QString& latestKey = {});
    QPointer<Bridge> m_bridge;
    Post m_post;
    QString m_session;
    double m_lastId = 0;
    bool m_paused = false;
    QList<QPair<QString, QJsonObject>> m_waiting;
};
}  // namespace Awake::Web
