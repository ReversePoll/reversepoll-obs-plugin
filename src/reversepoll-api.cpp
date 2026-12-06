#include "reversepoll-api.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>
#include <QRegularExpression>
#include <QDateTime>
#include <algorithm>

QString ReversePollQuestion::reactionSummary() const
{
    QStringList parts;
    for (auto it = reactions.cbegin(); it != reactions.cend(); ++it)
        if (it.value() > 0) parts << it.key() + " " + QString::number(it.value());
    return parts.join("   ");
}

qint64 ReversePollQuestion::weight() const
{
    // Mirrors calculateMessageWeight in frontend/src/components/Messages.vue: only listed
    // emojis count, the rest are displayed but never ranked. UTF-8 byte escapes keep the
    // keys independent of the compiler's source encoding.
    static const QStringList upvotes = {QString::fromUtf8("\xF0\x9F\x91\x8D"),          // 👍
                                        QString::fromUtf8("\xF0\x9F\x94\xA5"),          // 🔥
                                        QString::fromUtf8("\xF0\x9F\x98\x82"),          // 😂
                                        QString::fromUtf8("\xE2\x9D\xA4")};             // ❤
    static const QStringList downvotes = {QString::fromUtf8("\xF0\x9F\x91\x8E"),        // 👎
                                          QString::fromUtf8("\xF0\x9F\x97\xBF"),        // 🗿
                                          QString::fromUtf8("\xF0\x9F\x98\xA1")};       // 😡
    qint64 weight = boostScore;
    for (auto it = reactions.cbegin(); it != reactions.cend(); ++it) {
        // Like the overlay icons: ignore text/emoji presentation selectors (❤️ == ❤).
        QString emoji = it.key();
        emoji.remove(QChar(0xfe0e));
        emoji.remove(QChar(0xfe0f));
        if (upvotes.contains(emoji)) weight += it.value();
        else if (downvotes.contains(emoji)) weight -= it.value();
    }
    return weight;
}

static QMap<QString, int> parseReactions(const QJsonObject& object)
{
    QMap<QString, int> result;
    for (auto it = object.begin(); it != object.end(); ++it)
        if (it.value().isDouble() && it.value().toInt() > 0) result[it.key()] = it.value().toInt();
    return result;
}

ReversePollApi::ReversePollApi(QObject* parent) : QObject(parent)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(250);
    connect(&m_debounce, &QTimer::timeout, this, &ReversePollApi::refresh);
    m_reconnect.setSingleShot(true);
    connect(&m_reconnect, &QTimer::timeout, this, [this] { openRealtime(m_channelName); });
    m_watchdog.setSingleShot(true);
    connect(&m_watchdog, &QTimer::timeout, this, [this] { m_socket.abort(); });
    connect(&m_socket, &QWebSocket::connected, this, [this] {
        // Public channel subscription, as on the website. Never send the account token to WS.
        const QJsonObject data{{"channelName", m_channelName}, {"userAgent", "ReversePoll OBS"},
            {"guestId", QUuid::createUuid().toString(QUuid::WithoutBraces)}};
        const QJsonObject command{{"id", 1}, {"connect", QJsonObject{{"data", data}}}};
        m_socket.sendTextMessage(QString::fromUtf8(QJsonDocument(command).toJson(QJsonDocument::Compact)));
    });
    connect(&m_socket, &QWebSocket::textMessageReceived, this, &ReversePollApi::receiveRealtime);
    connect(&m_socket, QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::error), this,
        [this](QAbstractSocket::SocketError) {
            if (!m_connected || m_reconnect.isActive()) return;
            Q_EMIT connectionChanged(tr("WebSocket unavailable — retrying (no polling)"));
            m_reconnect.start(m_retryDelay);
            m_retryDelay = qMin(m_retryDelay * 2, 30000);
        });
    connect(&m_socket, &QWebSocket::disconnected, this, [this] {
        m_realtimeReady = false;
        m_watchdog.stop();
        if (!m_connected) return;
        Q_EMIT connectionChanged(tr("Realtime disconnected — reconnecting (no polling)"));
        if (!m_reconnect.isActive()) {
            m_reconnect.start(m_retryDelay);
            m_retryDelay = qMin(m_retryDelay * 2, 30000);
        }
    });
}

void ReversePollApi::stop()
{
    m_connected = false;
    m_reconnect.stop();
    m_debounce.stop();
    m_watchdog.stop();
    m_socket.abort();
    m_realtimeReady = false;
    m_channelName.clear();
    m_retryDelay = 1000;
    m_activeQuestions.clear();
    m_answeredQuestions.clear();
    m_reactionUpdates = {};
    m_questionEvents.clear();
    ++m_generation;
    m_pendingReads = 0;
    Q_EMIT loadingChanged(false);
    Q_EMIT questionSubmissionFinished(false);
    m_refreshPending = false;
    m_pageWindowDirty = false;
    m_token.clear();
    Q_EMIT activeQuestionsReady({});
    Q_EMIT answeredQuestionsReady({});
    Q_EMIT connectionChanged(tr("Disconnected"));
}

void ReversePollApi::configure(QString baseUrl, QString token)
{
    stop();
    m_baseUrl = baseUrl.trimmed();
    while (m_baseUrl.endsWith('/')) m_baseUrl.chop(1);
    m_token = token.trimmed();
    m_activePage = m_answeredPage = 1;
    m_activeHasMore = m_answeredHasMore = false;
    if (!validateConfiguration()) {
        Q_EMIT operationFailed(tr("Enter an HTTP(S) site URL and dedicated rp_obs_ token from Channel → OBS Studio."));
        return;
    }
    m_connected = true;
}

void ReversePollApi::openRealtime(const QString& channel)
{
    if (!m_connected || channel.isEmpty()) return;
    m_reconnect.stop();
    m_channelName = channel;
    QUrl url(m_baseUrl);
    url.setScheme(url.scheme() == "https" ? "wss" : "ws");
    url.setPath("/connection/websocket");
    m_watchdog.start(15000);
    m_socket.open(url);
}

void ReversePollApi::scheduleRefresh()
{
    // Fixed coalescing window: a continuous stream cannot postpone synchronization forever.
    if (!m_debounce.isActive()) m_debounce.start();
}

void ReversePollApi::publishCachedQuestions()
{
    // Pin only within the received page; do not fetch questions from other pages.
    std::stable_partition(m_activeQuestions.begin(), m_activeQuestions.end(), [](const auto& question) {
        return question.status == "picked_for_answer";
    });
    Q_EMIT activeQuestionsReady(m_activeQuestions);
    Q_EMIT answeredQuestionsReady(m_answeredQuestions);
}

static QString eventDate(const QJsonValue& value)
{
    // Older deployments serialized DateTimeImmutable as {date, timezone, ...}.
    return value.isObject() ? value.toObject().value("date").toString() : value.toString();
}

void ReversePollApi::applyQuestionEvent(const QJsonObject& data)
{
    const QString type = data.value("type").toString();
    const QString id = data.value("question_id").toString(data.value("id").toString());
    auto erase = [](auto& list, const QString& key) {
        list.erase(std::remove_if(list.begin(), list.end(), [&](const auto& q) { return q.id == key; }), list.end());
    };
    bool membershipChanged = false;
    if (type == "message" || type == "question:answered") {
        if (id.isEmpty() || !data.value("message").isString() || !data.value("username").isString()) return;
        ReversePollQuestion question{id, data.value("username").toString(), data.value("message").toString(),
            type == "message" ? "new" : "answered", eventDate(data.value("created_at")),
            data.value("answer_text").toString(), parseReactions(data.value("reactions").toObject()),
            static_cast<qint64>(data.value("total_boost_score").toDouble()), eventDate(data.value("answered_at"))};
        auto& target = type == "message" ? m_activeQuestions : m_answeredQuestions;
        const int page = type == "message" ? m_activePage : m_answeredPage;
        // Do not inject first-page arrivals into a historical page. Loaded rows still receive patches.
        bool present = false;
        for (const auto& q : target) if (q.id == id) present = true;
        erase(m_activeQuestions, id);
        erase(m_answeredQuestions, id);
        if (page == 1 || present) target.push_back(question);
        membershipChanged = true;
    } else if (type == "question:removed") {
        if (id.isEmpty()) return;
        erase(m_activeQuestions, id);
        erase(m_answeredQuestions, id);
        membershipChanged = true;
    } else {
        for (auto* list : {&m_activeQuestions, &m_answeredQuestions}) {
            for (auto& question : *list) {
                if (type == "boost_update") {
                    const auto update = data.value("updates").toObject().value(question.id).toObject();
                    if (update.value("ranking_score").isDouble())
                        question.boostScore = static_cast<qint64>(update.value("ranking_score").toDouble());
                } else if (question.id == id) {
                    if (type == "question:update" && data.value("message").isString()) question.message = data.value("message").toString();
                    if (type == "question:answer_update") question.answerText = data.value("answer_text").toString();
                    if (type == "question:pick_for_respond") question.status = "picked_for_answer";
                    if (type == "question:unpicked") question.status = "new";
                }
            }
        }
        membershipChanged = type == "boost_update";
    }
    sortQuestions();
    for (auto* list : {&m_activeQuestions, &m_answeredQuestions}) {
        if (list->size() > 50) {
            (list == &m_activeQuestions ? m_activeHasMore : m_answeredHasMore) = true;
            list->resize(50);
        }
    }
    // Exact page boundaries cannot be recovered from a bounded snapshot alone.
    // Never silently refetch on an event: allow the owner to reload explicitly.
    Q_EMIT pageReady("active", m_activePage, m_activeHasMore);
    Q_EMIT pageReady("answered", m_answeredPage, m_answeredHasMore);
    if (membershipChanged && (m_activeHasMore || m_answeredHasMore || m_activePage > 1 || m_answeredPage > 1))
        m_pageWindowDirty = true;
    if (m_pageWindowDirty) Q_EMIT pageWindowChanged();
}

void ReversePollApi::sortQuestions()
{
    // Mirrors compareQuestions in frontend/src/components/Messages.vue: picked questions
    // first, newest first; then weight, newest first. A missing date ranks as oldest.
    const auto created = [](const ReversePollQuestion& question) {
        const auto date = QDateTime::fromString(question.createdAt, Qt::ISODateWithMs);
        return date.isValid() ? date.toMSecsSinceEpoch() : qint64(0);
    };
    std::sort(m_activeQuestions.begin(), m_activeQuestions.end(), [&](const auto& a, const auto& b) {
        const bool aPicked = a.status == "picked_for_answer";
        const bool bPicked = b.status == "picked_for_answer";
        if (aPicked != bPicked) return aPicked;
        if (!aPicked && a.weight() != b.weight()) return a.weight() > b.weight();
        if (created(a) != created(b)) return created(a) > created(b);
        return a.id < b.id;
    });
    std::sort(m_answeredQuestions.begin(), m_answeredQuestions.end(), [](const auto& a, const auto& b) {
        const auto at = QDateTime::fromString(a.answeredAt, Qt::ISODateWithMs);
        const auto bt = QDateTime::fromString(b.answeredAt, Qt::ISODateWithMs);
        if (at != bt) return at > bt;
        return a.id < b.id;
    });
}

void ReversePollApi::receiveRealtime(const QString& frame)
{
    if (!m_connected) return;
    // Centrifugo JSON protocol: newline-delimited replies, application-level ping/pong.
    for (const auto& line : frame.split('\n', Qt::SkipEmptyParts)) {
        QJsonParseError error;
        const auto doc = QJsonDocument::fromJson(line.toUtf8(), &error);
        if (error.error != QJsonParseError::NoError || !doc.isObject()) {
            m_socket.abort();
            return;
        }
        const auto reply = doc.object();
        if (reply.isEmpty()) {
            m_socket.sendTextMessage("{}");
            continue;
        }
        if (reply.value("id").toInt() == 1) {
            const auto connected = reply.value("connect").toObject();
            if (reply.contains("error") || !connected.value("subs").toObject().contains(m_channelName)) {
                Q_EMIT operationFailed(tr("Centrifugo did not grant the channel subscription."));
                m_socket.abort();
                return;
            }
            m_realtimeReady = true;
            m_retryDelay = 1000;
            m_watchdog.stop();
            // Wait for protocol traffic, with a grace interval beyond the advertised ping.
            const int ping = connected.value("ping").toInt();
            if (ping > 0) m_watchdog.start(qMin(ping, 3600) * 1000 + 10000);
            Q_EMIT connectionChanged(tr("Connected — Centrifugo realtime"));
            scheduleRefresh(); // Close bootstrap/reconnect gaps after the subscription is active.
            continue;
        }
        const auto push = reply.value("push").toObject();
        if (push.contains("disconnect")) {
            m_socket.abort();
            return;
        }
        if (push.value("channel").toString() != m_channelName) continue;
        if (push.contains("unsubscribe")) {
            m_socket.abort();
            return;
        }
        const auto data = push.value("pub").toObject().value("data").toObject();
        const auto type = data.value("type").toString();
        if (type == "reaction_batch_update") {
            const auto updates = data.value("updates").toObject();
            for (auto it = updates.begin(); it != updates.end(); ++it) {
                if (!it.value().isObject()) continue;
                // Retain only visible or in-flight snapshot updates, never an unbounded channel history.
                bool visible = false;
                for (auto* questions : {&m_activeQuestions, &m_answeredQuestions}) {
                    for (auto& question : *questions) {
                        if (question.id == it.key()) {
                            question.reactions = parseReactions(it.value().toObject());
                            visible = true;
                        }
                    }
                }
                if ((visible || m_pendingReads > 0) && m_reactionUpdates.size() < 2000)
                    m_reactionUpdates.insert(it.key(), it.value());
            }
            // Reactions weigh as much as boosts: re-rank without waiting for another event.
            sortQuestions();
            publishCachedQuestions();
        } else if (type == "message" || type.startsWith("question:") || type == "boost_update") {
            if (m_pendingReads > 0) {
                // Bounded journal for replay over in-flight snapshots. Overflow forces recovery,
                // rather than dropping events and pretending the snapshot is current.
                if (m_questionEvents.size() >= 2000) { m_socket.abort(); return; }
                m_questionEvents.push_back(data);
            }
            applyQuestionEvent(data);
            publishCachedQuestions();
        }
    }
    if (m_watchdog.isActive() && m_realtimeReady) m_watchdog.start();
}

bool ReversePollApi::validateConfiguration() const
{
    const QUrl url(m_baseUrl);
    return url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty()
        && !url.hasQuery() && !url.hasFragment()
        && (url.path().isEmpty() || url.path() == "/")
        && (url.scheme() == "https" || url.scheme() == "http")
        && QRegularExpression("^rp_obs_[a-f0-9]{64}$").match(m_token).hasMatch();
}

QNetworkRequest ReversePollApi::request(const QString& path) const
{
    QNetworkRequest result(QUrl(m_baseUrl + path));
    result.setRawHeader("Accept", "application/json");
    result.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    result.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    result.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    result.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    result.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    result.setTransferTimeout(10000);
    return result;
}

bool ReversePollApi::checkReply(QNetworkReply* reply, const QByteArray& payload)
{
    const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (code == 401 || code == 403) {
        stop();
        Q_EMIT operationFailed(tr("Access denied (%1). Create a valid OBS token in Channel → OBS Studio and reconnect.").arg(code));
        return false;
    }
    if (reply->error() != QNetworkReply::NoError || code < 200 || code >= 300) {
        const QString serverError = QJsonDocument::fromJson(payload).object().value("error").toString().left(300);
        // Never display request URLs/headers or HTML error bodies (may contain credentials).
        Q_EMIT operationFailed(serverError.isEmpty()
            ? tr("Request failed (HTTP %1, network code %2). Check URL, server availability and TLS.").arg(code).arg(reply->error())
            : tr("HTTP %1: %2").arg(code).arg(serverError));
        return false;
    }
    return true;
}

void ReversePollApi::refresh()
{
    if (!m_connected) return;
    if (m_pendingReads != 0) {
        m_refreshPending = true;
        return;
    }
    m_pendingReads = 2;
    Q_EMIT loadingChanged(true);
    m_pageWindowDirty = false;
    m_reactionUpdates = {};
    m_questionEvents.clear();
    getQuestions("active");
    getQuestions("answered");
}

void ReversePollApi::finishRead()
{
    --m_pendingReads;
    if (m_pendingReads == 0) Q_EMIT loadingChanged(false);
    if (m_pendingReads == 0 && m_refreshPending) {
        m_refreshPending = false;
        refresh();
    }
}

void ReversePollApi::changePage(const QString& status, int delta)
{
    if (!m_connected || m_pendingReads != 0) return;
    int& page = status == "active" ? m_activePage : m_answeredPage;
    const bool more = status == "active" ? m_activeHasMore : m_answeredHasMore;
    if ((delta == 1 && more) || (delta == -1 && page > 1)) {
        page += delta;
        refresh();
    }
}

void ReversePollApi::getQuestions(const QString& status)
{
    const int page = status == "active" ? m_activePage : m_answeredPage;
    QUrlQuery query;
    query.addQueryItem("status", status);
    query.addQueryItem("page", QString::number(page));
    const auto generation = m_generation;
    auto* reply = m_network.get(request("/api/obs/questions?" + query.toString(QUrl::FullyEncoded)));
    connect(reply, &QNetworkReply::finished, this, [this, reply, status, generation, page]() {
        reply->deleteLater();
        if (generation != m_generation) return;
        const QByteArray payload = reply->readAll();
        if (!checkReply(reply, payload)) {
            if (generation == m_generation) finishRead();
            return;
        }
        QJsonParseError error;
        const QJsonDocument document = QJsonDocument::fromJson(payload, &error);
        const auto object = document.object();
        if (error.error != QJsonParseError::NoError || !document.isObject()
            || !object.value("questions").isArray() || !object.value("has_more").isBool()
            || object.value("page").toInt() != page) {
            Q_EMIT operationFailed(tr("Invalid questions response. Check backend version and API URL."));
            finishRead();
            return;
        }
        QVector<ReversePollQuestion> questions;
        for (const QJsonValue& value : object.value("questions").toArray()) {
            const auto item = value.toObject();
            if (!item.value("id").isString() || !item.value("message").isString()
                || !item.value("username").isString() || !item.value("status").isString()) {
                Q_EMIT operationFailed(tr("Invalid question in server response."));
                finishRead();
                return;
            }
            questions.push_back({item.value("id").toString(), item.value("username").toString(),
                item.value("message").toString(), item.value("status").toString(),
                item.value("created_at").toString(), item.value("answer_text").toString(),
                parseReactions(item.value("reactions").toObject()),
                static_cast<qint64>(item.value("total_boost_score").toDouble()), item.value("answered_at").toString()});
        }
        const bool more = object.value("has_more").toBool();
        for (auto& question : questions) {
            if (m_reactionUpdates.contains(question.id))
                question.reactions = parseReactions(m_reactionUpdates.value(question.id).toObject());
        }
        if (status == "active") {
            m_activeHasMore = more;
            m_activeQuestions = std::move(questions);
        } else {
            m_answeredHasMore = more;
            m_answeredQuestions = std::move(questions);
        }
        for (const auto& event : m_questionEvents) applyQuestionEvent(event);
        // Apply reactions last: full question payloads may contain an older reaction snapshot.
        for (auto* list : {&m_activeQuestions, &m_answeredQuestions})
            for (auto& question : *list)
                if (m_reactionUpdates.contains(question.id))
                    question.reactions = parseReactions(m_reactionUpdates.value(question.id).toObject());
        // HTTP orders by boost only; rank the loaded page by weight like the website.
        sortQuestions();
        publishCachedQuestions();
        Q_EMIT pageReady(status, page, more);
        if (m_pageWindowDirty) Q_EMIT pageWindowChanged();
        const auto channel = object.value("channel_name").toString();
        if (m_channelName.isEmpty() && !channel.isEmpty()) openRealtime(channel);
        if (channel.isEmpty()) Q_EMIT operationFailed(tr("Backend does not provide channel_name. Update the backend and reconnect for realtime."));
        if (!m_realtimeReady) Q_EMIT connectionChanged(tr("Questions loaded — connecting to realtime"));
        finishRead();
    });
}

void ReversePollApi::send(const QString& method, const QString& path, const QByteArray& body, const QJsonObject& confirmedEvent)
{
    const bool creating = method == "POST" && path == "/api/obs/questions";
    if (!m_connected) {
        Q_EMIT operationFailed(tr("Connect to the API first."));
        if (creating) Q_EMIT questionSubmissionFinished(false);
        return;
    }
    const auto generation = m_generation;
    auto* reply = m_network.sendCustomRequest(request(path), method.toUtf8(), body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation, confirmedEvent, creating]() {
        reply->deleteLater();
        if (generation != m_generation) return;
        const auto payload = reply->readAll();
        if (!checkReply(reply, payload)) {
            if (creating) Q_EMIT questionSubmissionFinished(false);
            return;
        }
        const auto response = QJsonDocument::fromJson(payload).object();
        if (!response.value("success").toBool()) {
            Q_EMIT operationFailed(tr("Server did not confirm the operation."));
            if (creating) Q_EMIT questionSubmissionFinished(false);
            return;
        }
        const auto event = creating ? response.value("question").toObject() : confirmedEvent;
        if (!event.isEmpty()) {
            // Confirmed writes also update locally if their WS publication is missed.
            // Replay over an in-flight snapshot too, so it cannot resurrect the deleted row.
            if (m_pendingReads > 0) {
                if (m_questionEvents.size() >= 2000) {
                    m_socket.abort();
                    if (creating) Q_EMIT questionSubmissionFinished(true);
                    return;
                }
                m_questionEvents.push_back(event);
            }
            applyQuestionEvent(event);
            publishCachedQuestions();
        }
        if (creating) Q_EMIT questionSubmissionFinished(true);
    });
}

void ReversePollApi::createQuestion(const QString& message)
{
    send("POST", "/api/obs/questions",
         QJsonDocument(QJsonObject{{"message", message.trimmed()}}).toJson(QJsonDocument::Compact));
}

void ReversePollApi::markAnswered(const QString& id, const QString& answerText)
{
    send("POST", "/api/obs/questions/" + QString::fromLatin1(QUrl::toPercentEncoding(id)) + "/answered",
         QJsonDocument(QJsonObject{{"answer_text", answerText}}).toJson(QJsonDocument::Compact));
}

void ReversePollApi::updateAnswer(const QString& id, const QString& answerText)
{
    send("PATCH", "/api/obs/questions/" + QString::fromLatin1(QUrl::toPercentEncoding(id)) + "/answer",
         QJsonDocument(QJsonObject{{"answer_text", answerText}}).toJson(QJsonDocument::Compact));
}

void ReversePollApi::pick(const QString& id) { send("POST", "/api/obs/questions/" + QString::fromLatin1(QUrl::toPercentEncoding(id)) + "/respond"); }
void ReversePollApi::unpick(const QString& id) { send("POST", "/api/obs/questions/" + QString::fromLatin1(QUrl::toPercentEncoding(id)) + "/unpick"); }
void ReversePollApi::remove(const QString& id)
{
    send("DELETE", "/api/obs/questions/" + QString::fromLatin1(QUrl::toPercentEncoding(id)), {},
        {{"type", "question:removed"}, {"question_id", id}});
}
