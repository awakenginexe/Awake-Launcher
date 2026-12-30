// SPDX-License-Identifier: GPL-3.0-only
#include "AwakeWebTransport.h"
#include "AwakeWebBridge.h"
#include <QDebug>
#include <QJsonDocument>
#include <QMetaMethod>
#include <QUuid>
#include <cmath>
#include <limits>

namespace Awake::Web {
namespace {
bool convert(const QJsonValue& value, int type, QVariant& out)
{
    out = value.toVariant();
    switch (type) {
        case QMetaType::QString: return value.isString();
        case QMetaType::Bool: return value.isBool();
        case QMetaType::QVariantMap: return value.isObject();
        case QMetaType::QVariantList: return value.isArray();
        case QMetaType::QVariant: return true;
        case QMetaType::Int: {
            const auto number = value.toDouble(std::numeric_limits<double>::quiet_NaN());
            if (!(std::abs(number) <= std::numeric_limits<int>::max()) || number != std::floor(number)) return false;
            out = static_cast<int>(number);
            return true;
        }
        default: return false;
    }
}

QList<QMetaMethod> bridgeMethods(QMetaMethod::MethodType type)
{
    QList<QMetaMethod> found;
    const auto& meta = Bridge::staticMetaObject;
    for (int index = meta.methodOffset(); index < meta.methodCount(); ++index)
        if (meta.method(index).methodType() == type) found.append(meta.method(index));
    return found;
}

QJsonArray names(QMetaMethod::MethodType type)
{
    QJsonArray result;
    for (const auto& method : bridgeMethods(type))
        if (const auto name = QString::fromLatin1(method.name()); !result.contains(name)) result.append(name);
    return result;
}
}

Transport::Transport(Bridge* bridge, Post post, QObject* parent) : QObject(parent), m_bridge(bridge), m_post(std::move(post))
{
    connect(bridge, &Bridge::stateChanged, this, [this](const QVariantMap& state) { event("stateChanged", {state}, "stateChanged"); });
    connect(bridge, &Bridge::modalChanged, this, [this](bool active) { event("modalChanged", {active}, "modalChanged"); });
    connect(bridge, &Bridge::operationFailed, this, [this](const QString& operation, const QString& detail) { event("operationFailed", {operation, detail}); });
    connect(bridge, &Bridge::ready, this, [this] { event("ready", {}); });
    connect(bridge, &Bridge::catalogFinished, this, [this](const QString& requestId, const QVariantMap& response) { event("catalogFinished", {requestId, response}); });
    connect(bridge, &Bridge::modProgress, this, [this](const QString& requestId, const QVariantMap& state) {
        event("modProgress", {requestId, state}, "modProgress:" + requestId);
    });
    connect(bridge, &Bridge::editorChanged, this, [this](const QString& id, const QString& section) { event("editorChanged", {id, section}); });
    connect(bridge, &Bridge::editorRequested, this, [this](const QString& id, const QString& section) { event("editorRequested", {id, section}); });
    connect(bridge, &Bridge::accountsRequested, this, [this] { event("accountsRequested", {}); });
}

void Transport::receive(const QString& json)
{
    if (json.size() > maxMessageSize) {
        qWarning() << "Awake frontend message ignored:" << json.size() << "characters";
        return;
    }
    const auto message = QJsonDocument::fromJson(json.toUtf8()).object();
    const auto type = message.value("type").toString();
    if (type == "hello") {
        if (message.value("v").toInt() == version) hello(message.value("id").toDouble());
        else m_post(QJsonDocument(QJsonObject{{"v", version}, {"type", "error"}, {"code", "version"}}).toJson(QJsonDocument::Compact));
    } else if (type == "call" && !m_session.isEmpty() && message.value("session").toString() == m_session) {
        call(message);
    } else {
        qWarning() << "Awake frontend message ignored: unknown type or ended session";
    }
}

void Transport::hello(double id)
{
    m_session = QUuid::createUuid().toString(QUuid::Id128);
    m_lastId = 0;
    m_waiting.clear();
    send({{"v", version}, {"type", "welcome"}, {"id", id}, {"methods", names(QMetaMethod::Method)}, {"signals", names(QMetaMethod::Signal)}});
}

void Transport::call(const QJsonObject& message)
{
    const auto id = message.value("id").toDouble();
    if (id <= 0 || id > 9007199254740991.0 || id != std::floor(id))
        return reply(id, "error", "code", "arguments");
    if (!(id > m_lastId)) return reply(id, "error", "code", "duplicate");
    m_lastId = id;
    if (!m_bridge) return reply(id, "error", "code", "closed");
    if (!message.value("method").isString() || !message.value("args").isArray()) return reply(id, "error", "code", "arguments");
    const auto name = message.value("method").toString().toLatin1();
    const auto args = message.value("args").toArray();
    for (const auto& method : bridgeMethods(QMetaMethod::Method)) {
        if (method.name() != name || method.parameterCount() != args.size()) continue;
        QVariant values[6];
        QGenericArgument passed[6];
        if (args.size() > 6) break;
        for (int index = 0; index < args.size(); ++index) {
            const auto type = method.parameterType(index);
            if (!convert(args.at(index), type, values[index])) {
                qWarning() << "Awake frontend call rejected:" << name << "argument" << index;
                return reply(id, "error", "code", "arguments");
            }
            passed[index] = QGenericArgument(method.parameterMetaType(index).name(),
                                             type == QMetaType::QVariant ? static_cast<const void*>(&values[index]) : values[index].constData());
        }
        QVariantMap result;
        const auto session = m_session;
        const QPointer<Transport> self(this);
        const auto returned = method.returnType() == QMetaType::Void ? QGenericReturnArgument() : QGenericReturnArgument("QVariantMap", &result);
        const auto invoked = method.invoke(m_bridge, Qt::DirectConnection, returned, passed[0], passed[1], passed[2], passed[3], passed[4], passed[5]);
        // The call can close the web interface, or show a dialog during which the page reloads.
        if (!self || m_session != session) return;
        if (!invoked) return reply(id, "error", "code", "method");
        reply(id, "result", "value", QJsonObject::fromVariantMap(result));
        return;
    }
    qWarning() << "Awake frontend call rejected: unknown method or argument count";
    reply(id, "error", "code", "method");
}

void Transport::reply(double id, const QString& type, const QString& key, const QJsonValue& value)
{
    send({{"type", type}, {"id", id}, {key, value}});
}

void Transport::event(const QString& name, const QVariantList& args, const QString& latestKey)
{
    if (!m_session.isEmpty()) send({{"type", "event"}, {"name", name}, {"args", QJsonArray::fromVariantList(args)}}, latestKey);
}

void Transport::send(QJsonObject message, const QString& latestKey)
{
    message.insert("session", m_session);
    if (m_paused) {
        if (!latestKey.isEmpty()) m_waiting.removeIf([&](const auto& waiting) { return waiting.first == latestKey; });
        m_waiting.append({latestKey, message});
        return;
    }
    m_post(QString::fromUtf8(QJsonDocument(message).toJson(QJsonDocument::Compact)));
}

void Transport::setPaused(bool paused)
{
    m_paused = paused;
    if (paused) return;
    for (const auto& [key, message] : std::exchange(m_waiting, {})) send(message, key);
}
}  // namespace Awake::Web
