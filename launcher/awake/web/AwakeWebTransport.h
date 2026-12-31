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
//   page    {v, type: "hello", id}                   starts a session; an older page's session ends here
//   native  {v, type: "welcome", id, session, methods, signals}    id repeats the greeting that is answered
//   page    {type: "call", session, id, method, args}    ids only ever increase within a session
//   native  {type: "result", session, id, value} or {type: "error", session, id, code}
//   native  {type: "event", session, name, args}
//
// Only Bridge's own Q_INVOKABLE methods can be called, and only with exactly the declared JSON types.
class Transport final : public QObject {
    Q_OBJECT
public:
    static constexpr int version = 1;
    // Instance notes may have 1 MiB of characters, and JSON writes some characters as six.
    static constexpr qsizetype maxMessageSize = 8 * 1024 * 1024;
    using Post = std::function<void(const QString& json)>;
    Transport(Bridge* bridge, Post post, QObject* parent = nullptr);
    // The caller has already checked that the message came from the bundled page.
    void receive(const QString& json);
    // A suspended page cannot receive anything, so messages wait here until it resumes.
    void setPaused(bool paused);
private:
    void hello(double id);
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
