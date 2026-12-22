/**
 * \file SessionSettings.h
 * \brief Применение общих настроек приёма к сессиям интерфейсов.
 */
#pragma once

#include <Session.h>
#include <settings/AppSettings.h>

namespace spotty {

/**
 * \brief Настроить разбиение приёма одинаково для обоих интерфейсов.
 *
 * У каждой сессии свой пакетизатор: незавершённые данные одного интерфейса не должны
 * попадать в пакет другого, даже когда обе сессии пишут в общий буфер.
 */
inline void applyPacketizerSettings(const AppSettings &settings, Session *first, Session *second)
{
    const QByteArray delimiter = QByteArray::fromHex(settings.packetizerDelimiterHex.toLatin1());
    for (Session *session : {first, second}) {
        if (!session)
            continue;
        session->setPacketizerMode(Packetizer::Mode(settings.packetizerMode));
        session->setPacketizerTimeout(settings.packetizerTimeoutMs);
        session->setPacketizerDelimiter(delimiter);
        session->setPacketizerFixedLength(settings.packetizerFixedLength);
    }
}

} // namespace spotty
