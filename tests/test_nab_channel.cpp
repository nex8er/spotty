/**
 * \file test_nab_channel.cpp
 * \brief Проверка чтения NAB без USB-устройства.
 */
#include "NabChannel.h"

#include <QEventLoop>
#include <QTimer>
#include <gtest/gtest.h>

namespace {

int remainingChunks = 0;
int reads = 0;
bool partialTimeout = false;

} // namespace

namespace spotty {

LibusbKLibrary &LibusbKLibrary::instance()
{
    static LibusbKLibrary library;
    return library;
}

bool LibusbKLibrary::open(const QString &, int, void **handle, PipeInfo *input, PipeInfo *output,
                          QString *)
{
    *handle = &reads;
    *input = {0x81, 64};
    *output = {0x01, 64};
    return true;
}

void LibusbKLibrary::close(void *) {}

bool LibusbKLibrary::setTransferTimeout(void *, quint8, int, QString *) { return true; }

LibusbKLibrary::TransferResult LibusbKLibrary::read(void *, quint8, int, QByteArray *data)
{
    ++reads;
    if (remainingChunks-- > 0) {
        *data = QByteArray(64, 'x');
        return {!partialTimeout, partialTimeout ? 1u : 0u, data->size()};
    }
    data->clear();
    return {false, 1, 0};
}

LibusbKLibrary::TransferResult LibusbKLibrary::write(void *, quint8, const QByteArray &data)
{
    return {true, 0, data.size()};
}

bool LibusbKLibrary::isTimeoutError(quint32 errorCode) { return errorCode == 1; }
bool LibusbKLibrary::isDisconnectError(quint32) { return false; }
QString LibusbKLibrary::errorText(quint32) { return {}; }

} // namespace spotty

TEST(NabChannel, DrainsShortPacketsWithoutWaitingBetweenReads)
{
    remainingChunks = 128;
    reads = 0;
    partialTimeout = false;
    spotty::NabChannel channel(QStringLiteral("test"), 0);
    QString error;
    ASSERT_TRUE(channel.open({}, &error));

    QEventLoop loop;
    qsizetype received = 0;
    QObject::connect(&channel, &spotty::IInterfaceChannel::dataReceived, &loop,
                     [&](const QByteArray &data, qint64) {
                         received += data.size();
                         if (received == 128 * 64)
                             loop.quit();
                     });
    QTimer::singleShot(500, &loop, &QEventLoop::quit);
    loop.exec();
    EXPECT_EQ(received, 128 * 64);
    channel.close();
}

TEST(NabChannel, DeliversPartialDataOnTimeoutAndCanCloseFromReceiver)
{
    remainingChunks = 1;
    reads = 0;
    partialTimeout = true;
    spotty::NabChannel channel(QStringLiteral("test"), 0);
    QString error;
    ASSERT_TRUE(channel.open({}, &error));

    QEventLoop loop;
    QByteArray received;
    QObject::connect(&channel, &spotty::IInterfaceChannel::dataReceived, &loop,
                     [&](const QByteArray &data, qint64) {
                         received = data;
                         channel.close();
                         loop.quit();
                     });
    QTimer::singleShot(500, &loop, &QEventLoop::quit);
    loop.exec();
    EXPECT_EQ(received, QByteArray(64, 'x'));
    EXPECT_EQ(channel.state(), spotty::ChannelState::Closed);
    EXPECT_EQ(reads, 1);
}

TEST(NabChannel, BacksOffWhileNoDataIsAvailable)
{
    remainingChunks = 0;
    reads = 0;
    partialTimeout = false;
    spotty::NabChannel channel(QStringLiteral("test"), 0);
    QString error;
    ASSERT_TRUE(channel.open({}, &error));

    QEventLoop loop;
    QTimer::singleShot(70, &loop, &QEventLoop::quit);
    loop.exec();
    EXPECT_GE(reads, 1);
    EXPECT_LE(reads, 12);
    channel.close();
}
