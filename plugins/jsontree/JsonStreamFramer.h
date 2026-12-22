/**
 * \file JsonStreamFramer.h
 * \brief Выделение документов JSON из произвольных фрагментов потока.
 */
#pragma once

#include <spotty/data/JsonFramer.h>

#include <QJsonDocument>
#include <QJsonParseError>
#include <QList>
#include <QString>

namespace spotty {

/**
 * \class JsonStreamFramer
 * \brief Собирает объекты и массивы, в том числе идущие подряд без разделителей.
 *
 * Границы чтения USB и строки терминала не обязаны совпадать с границами JSON. Одному
 * фреймеру принадлежит один источник: иначе части документов разных интерфейсов склеятся.
 */
class JsonStreamFramer
{
public:
    QList<QJsonDocument> feed(const QString &fragment, qint64 monotonicNs)
    {
        constexpr qint64 kMsToNs = 1'000'000;
        QList<QJsonDocument> documents;
        if (!m_pending.isEmpty() && m_timeoutMs > 0
            && monotonicNs - m_startedNs > qint64(m_timeoutMs) * kMsToNs) {
            ++m_counters.abandoned;
            reset();
        }

        for (const QChar ch : fragment) {
            // После обрыва число может непосредственно перейти в начало следующего
            // объекта. В корректном JSON между ними обязателен разделитель; без этого
            // восстановления незакрытый документ удерживает весь поток до тайм-аута.
            if (!m_pending.isEmpty() && !m_inString && (ch == u'{' || ch == u'[')
                && (m_lastSignificant.isDigit() || m_lastSignificant == u'.'
                    || m_lastSignificant == u'}' || m_lastSignificant == u']')) {
                ++m_counters.abandoned;
                reset();
            }
            if (m_pending.isEmpty()) {
                if (ch != u'{' && ch != u'[') {
                    if (ch == u'\n') {
                        if (m_textSinceNewline)
                            ++m_counters.textLines;
                        m_textSinceNewline = false;
                    } else if (!ch.isSpace()) {
                        m_textSinceNewline = true;
                    }
                    continue;
                }
                m_startedNs = monotonicNs;
                m_depth = 0;
                m_pendingLines = 0;
                m_inString = false;
                m_escaped = false;
                m_textSinceNewline = false;
            }

            m_pending += ch;
            if (ch == u'\n')
                ++m_pendingLines;
            if (m_inString) {
                if (m_escaped)
                    m_escaped = false;
                else if (ch == u'\\')
                    m_escaped = true;
                else if (ch == u'"')
                    m_inString = false;
            } else if (ch == u'"') {
                m_inString = true;
            } else if (ch == u'{' || ch == u'[') {
                ++m_depth;
            } else if (ch == u'}' || ch == u']') {
                --m_depth;
            }
            if (!m_inString && !ch.isSpace())
                m_lastSignificant = ch;

            if (m_pendingLines > m_maxPendingLines
                || m_pending.size() > JsonFramer::kMaxPendingBytes) {
                ++m_counters.abandoned;
                reset();
                continue;
            }
            if (m_depth > 0)
                continue;

            QJsonParseError error{};
            const QJsonDocument document = QJsonDocument::fromJson(m_pending.toUtf8(), &error);
            if (error.error == QJsonParseError::NoError
                && (document.isObject() || document.isArray())) {
                documents.append(document);
                ++m_counters.documents;
            } else {
                ++m_counters.malformed;
            }
            reset();
        }
        return documents;
    }

    /// \brief Бросить незавершённый документ, сохранив счётчики.
    void reset()
    {
        m_pending.clear();
        m_startedNs = 0;
        m_depth = 0;
        m_pendingLines = 0;
        m_inString = false;
        m_escaped = false;
        m_textSinceNewline = false;
        m_lastSignificant = QChar();
    }

    void setMaxPendingLines(int lines) { m_maxPendingLines = qMax(2, lines); }
    void setPendingTimeoutMs(int milliseconds) { m_timeoutMs = qMax(0, milliseconds); }
    const JsonFramer::Counters &counters() const { return m_counters; }

private:
    QString m_pending;
    qint64 m_startedNs = 0;
    int m_depth = 0;
    int m_pendingLines = 0;
    int m_maxPendingLines = 200;
    int m_timeoutMs = 2000;
    bool m_inString = false;
    bool m_escaped = false;
    bool m_textSinceNewline = false;
    QChar m_lastSignificant;
    JsonFramer::Counters m_counters;
};

} // namespace spotty
