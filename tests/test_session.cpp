/**
 * \file test_session.cpp
 * \brief Тесты spotty::Session.
 */
#include "support/FakeInterfacePlugin.h"
#include "support/TestSupport.h"
#include "../src/ui/SessionSettings.h"

#include <InterfaceRegistry.h>
#include <PluginManager.h>
#include <Session.h>
#include <settings/SettingsStore.h>

#include <QPointer>
#include <QStringList>

#include <gtest/gtest.h>

using namespace spotty;
using spotty::test::FakeChannel;
using spotty::test::FakeInterfacePlugin;
using spotty::test::TempDir;
using spotty::test::waitFor;

namespace {

/// \brief Идентификатор устройства, с которым работают все тесты этого файла.
const QString kDeviceId = QStringLiteral("fake:a");

/**
 * \struct Fixture
 * \brief Обвязка «плагин + реестр + сессия» с одним доступным устройством.
 */
struct Fixture
{
    TempDir dir;
    PluginManager plugins;
    FakeInterfacePlugin plugin;
    SettingsStore store;
    InterfaceRegistry registry;
    Session session;

    Fixture()
        : store(dir.filePath(QStringLiteral("interfaces.json")))
        , registry(&plugins, &store)
        , session(&plugins, &registry)
    {
        EXPECT_TRUE(plugins.addPlugin(&plugin));
        store.load();
        plugin.devices = {FakeInterfacePlugin::makeDevice(QStringLiteral("a"),
                                                          QStringLiteral("dev-a"))};
        registry.refresh();
    }

    /// \brief Открыть устройство и дождаться перехода в открытое состояние.
    bool openDevice()
    {
        session.setInterfaceId(kDeviceId);
        session.open();
        return waitFor([this] { return session.state() == ChannelState::Open; });
    }

    /// \brief Изобразить приход данных и дождаться их появления в буфере.
    bool receive(const QByteArray &data)
    {
        FakeChannel *channel = plugin.lastChannel;
        if (!channel)
            return false;

        const qint64 before = session.buffer()->nextLineNumber();
        QMetaObject::invokeMethod(channel, "injectData", Qt::QueuedConnection,
                                  Q_ARG(QByteArray, data));
        return waitFor([&] { return session.buffer()->nextLineNumber() > before; });
    }
};

} // namespace

TEST(Session, StartsClosedAndInactive)
{
    Fixture fixture;

    EXPECT_EQ(fixture.session.state(), ChannelState::Closed);
    EXPECT_FALSE(fixture.session.isActive());
    EXPECT_TRUE(fixture.session.interfaceId().isEmpty());
}

TEST(Session, ClosingDrainsQueuedBytesBeforeHistorySwitch)
{
    Fixture fixture;
    TerminalBuffer first;
    TerminalBuffer second;
    fixture.session.buffer()->setMirror(&first);
    ASSERT_TRUE(fixture.openDevice());
    auto *channel = fixture.plugin.lastChannel;
    ASSERT_NE(channel, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(channel, "injectData", Qt::BlockingQueuedConnection,
                                          Q_ARG(QByteArray, QByteArrayLiteral("last bytes\n"))));
    fixture.session.close();
    fixture.session.buffer()->setMirror(&second);
    QCoreApplication::processEvents();
    bool found = false;
    for (qint64 i = first.firstLineNumber(); i < first.nextLineNumber(); ++i)
        found = found || first.line(i)->text == QStringLiteral("last bytes");
    EXPECT_TRUE(found);
    EXPECT_EQ(second.lineCount(), 0);
}

TEST(Session, OpeningWithoutInterfaceReportsError)
{
    Fixture fixture;

    QStringList errors;
    QObject::connect(&fixture.session, &Session::errorOccurred,
                     [&](const QString &message) { errors.append(message); });

    fixture.session.open();

    EXPECT_EQ(errors.size(), 1);
    EXPECT_EQ(fixture.session.state(), ChannelState::Closed);
}

TEST(Session, OpensSelectedInterface)
{
    Fixture fixture;

    ASSERT_TRUE(fixture.openDevice());
    EXPECT_TRUE(fixture.session.isActive());
    EXPECT_EQ(fixture.session.interfaceId(), kDeviceId);
}

TEST(Session, OpenAnnouncesItselfInTheBuffer)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());

    // Сообщение об открытии — часть журнала: без него непонятно, где начался сеанс.
    ASSERT_GT(fixture.session.buffer()->lineCount(), 0);
    EXPECT_EQ(fixture.session.buffer()->line(0)->direction, DataDirection::System);
}

TEST(Session, ChannelReceivesNormalisedSettings)
{
    Fixture fixture;
    // Записан только один ключ; второй должен прийти из умолчаний схемы.
    fixture.registry.setSettingsFor(kDeviceId,
                                    {{QStringLiteral("speed"), 4800}});

    ASSERT_TRUE(fixture.openDevice());
    ASSERT_NE(fixture.plugin.lastChannel, nullptr);

    EXPECT_EQ(fixture.plugin.lastChannel->lastSettings.value(QStringLiteral("speed")).toInt(),
              4800);
    EXPECT_EQ(fixture.plugin.lastChannel->lastSettings.value(QStringLiteral("mode")).toString(),
              QStringLiteral("8N1"));
}

TEST(Session, MissingRequiredSettingBlocksOpenWithoutTouchingTheChannel)
{
    Fixture fixture;
    fixture.plugin.requireMode = true;
    // "mode" присутствует в сохранённых настройках, но пуст — это именно то, что реестр
    // отдал бы после normalized(), если пользователь стёр значение поля в UI.
    fixture.registry.setSettingsFor(kDeviceId, {{QStringLiteral("mode"), QString()}});

    QStringList missingIds;
    QList<QStringList> missingFields;
    QObject::connect(&fixture.session, &Session::requiredSettingsMissing,
                     [&](const QString &id, const QStringList &fields) {
        missingIds.append(id);
        missingFields.append(fields);
    });

    fixture.session.setInterfaceId(kDeviceId);
    fixture.session.open();

    ASSERT_EQ(missingIds.size(), 1);
    EXPECT_EQ(missingIds.first(), kDeviceId);
    ASSERT_EQ(missingFields.first().size(), 1);
    EXPECT_EQ(missingFields.first().first(), QStringLiteral("mode"));

    // Открытие не должно было даже попытаться создать канал — обязательное поле пусто,
    // значит попытка connect() (аналог JLINK_Connect() у настоящего плагина) заведомо
    // напрасна и не должна происходить вовсе.
    EXPECT_EQ(fixture.plugin.lastChannel, nullptr);
    EXPECT_EQ(fixture.session.state(), ChannelState::Closed);
    EXPECT_FALSE(fixture.session.isActive());
}

TEST(Session, FailedOpenReportsErrorAndState)
{
    Fixture fixture;
    fixture.plugin.failNextOpen = true;

    QStringList errors;
    QObject::connect(&fixture.session, &Session::errorOccurred,
                     [&](const QString &message) { errors.append(message); });

    fixture.session.setInterfaceId(kDeviceId);
    fixture.session.open();

    ASSERT_TRUE(waitFor([&] { return fixture.session.state() == ChannelState::Error; }));
    EXPECT_FALSE(errors.isEmpty());
}

TEST(Session, SendReachesTheChannel)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());

    fixture.session.send(QByteArrayLiteral("AT\r\n"));

    FakeChannel *channel = fixture.plugin.lastChannel;
    ASSERT_NE(channel, nullptr);
    EXPECT_TRUE(waitFor([&] { return channel->written == QByteArrayLiteral("AT\r\n"); }));
}

TEST(Session, SendOnClosedChannelReportsError)
{
    Fixture fixture;

    QStringList errors;
    QObject::connect(&fixture.session, &Session::errorOccurred,
                     [&](const QString &message) { errors.append(message); });

    fixture.session.send(QByteArrayLiteral("data"));

    EXPECT_EQ(errors.size(), 1);
}

TEST(Session, SentDataIsEchoedIntoTheBuffer)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());
    const qint64 before = fixture.session.buffer()->nextLineNumber();

    fixture.session.send(QByteArrayLiteral("ping"));

    ASSERT_TRUE(waitFor([&] {
        return fixture.session.buffer()->nextLineNumber() > before;
    }));
    EXPECT_EQ(fixture.session.buffer()->line(before)->direction, DataDirection::Tx);
}

TEST(Session, EchoCanBeDisabled)
{
    Fixture fixture;
    fixture.session.setEchoEnabled(false);
    ASSERT_TRUE(fixture.openDevice());
    const qint64 before = fixture.session.buffer()->nextLineNumber();

    fixture.session.send(QByteArrayLiteral("ping"));

    FakeChannel *channel = fixture.plugin.lastChannel;
    ASSERT_TRUE(waitFor([&] { return !channel->written.isEmpty(); }));
    // Данные ушли, но в терминале их быть не должно.
    EXPECT_EQ(fixture.session.buffer()->nextLineNumber(), before);
}

TEST(Session, ReceivedDataLandsInTheBuffer)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());
    const qint64 before = fixture.session.buffer()->nextLineNumber();

    ASSERT_TRUE(fixture.receive(QByteArrayLiteral("hello\n")));

    ASSERT_NE(fixture.session.buffer()->line(before), nullptr);
    EXPECT_EQ(fixture.session.buffer()->line(before)->direction, DataDirection::Rx);
    EXPECT_EQ(fixture.session.buffer()->line(before)->text, QStringLiteral("hello"));
}

TEST(Session, SharedBufferKeepsSourceAndEchoForBothInterfaces)
{
    Fixture first;
    Fixture second;
    TerminalBuffer shared;

    first.session.setSharedBuffer(&shared, 0);
    second.session.setSharedBuffer(&shared, 1);
    ASSERT_TRUE(first.openDevice());
    ASSERT_TRUE(second.openDevice());
    shared.clear();

    // Нумерация строк сквозная и clear() её не сбрасывает (см. Doxygen у
    // TerminalBuffer::clear()) — а к этому моменту в буфере уже есть две строки «открыт»,
    // по одной на сессию. Считать номера от firstLineNumber(), а не от нуля: буквальный
    // line(0) целится в уже вытесненную строку и line() тихо возвращает nullptr.
    const qint64 base = shared.firstLineNumber();

    ASSERT_TRUE(first.receive(QByteArrayLiteral("from-a\n")));
    ASSERT_TRUE(second.receive(QByteArrayLiteral("from-b\n")));
    ASSERT_EQ(shared.lineCount(), 2);
    EXPECT_EQ(shared.line(base)->source, 0);
    EXPECT_EQ(shared.line(base)->text, QStringLiteral("from-a"));
    EXPECT_EQ(shared.line(base + 1)->source, 1);
    EXPECT_EQ(shared.line(base + 1)->text, QStringLiteral("from-b"));

    first.session.send(QByteArrayLiteral("echo-a"));
    ASSERT_TRUE(waitFor([&] { return shared.lineCount() == 3; }));
    EXPECT_EQ(shared.line(base + 2)->direction, DataDirection::Tx);
    EXPECT_EQ(shared.line(base + 2)->source, 0);

    second.session.send(QByteArrayLiteral("echo-b"));
    ASSERT_TRUE(waitFor([&] { return shared.lineCount() == 4; }));
    EXPECT_EQ(shared.line(base + 3)->direction, DataDirection::Tx);
    EXPECT_EQ(shared.line(base + 3)->source, 1);
}

TEST(Session, DataLoggedSignalCarriesRawBytes)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());

    QByteArray logged;
    QObject::connect(&fixture.session, &Session::dataLogged,
                     [&](const QByteArray &data, DataDirection) { logged.append(data); });

    // Журналу поток отдаётся до пакетизации и разбора, ровно как пришёл.
    ASSERT_TRUE(fixture.receive(QByteArrayLiteral("\x1b[31mred\n")));

    EXPECT_EQ(logged, QByteArrayLiteral("\x1b[31mred\n"));
}

TEST(Session, ObservedTransmitKeepsItsPlaceBetweenReceivedData)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());
    const qint64 before = fixture.session.buffer()->nextLineNumber();
    FakeChannel *channel = fixture.plugin.lastChannel;

    QList<DataDirection> logged;
    QObject::connect(&fixture.session, &Session::dataLogged,
                     [&](const QByteArray &, DataDirection direction) { logged.append(direction); });

    // Приём задерживается в очереди сессии, и отправка, минуя её, обогнала бы уже пришедший
    // ответ: для перехвата порядок двух направлений и есть содержание.
    QMetaObject::invokeMethod(channel, "injectData", Qt::QueuedConnection,
                              Q_ARG(QByteArray, QByteArrayLiteral("first\n")));
    QMetaObject::invokeMethod(channel, "injectTransmitted", Qt::QueuedConnection,
                              Q_ARG(QByteArray, QByteArrayLiteral("command\r\n")));
    QMetaObject::invokeMethod(channel, "injectData", Qt::QueuedConnection,
                              Q_ARG(QByteArray, QByteArrayLiteral("reply\n")));

    ASSERT_TRUE(waitFor([&] { return fixture.session.buffer()->nextLineNumber() >= before + 3; }));

    const TerminalBuffer *buffer = fixture.session.buffer();
    EXPECT_EQ(buffer->line(before)->direction, DataDirection::Rx);
    EXPECT_EQ(buffer->line(before)->text, QStringLiteral("first"));
    EXPECT_EQ(buffer->line(before + 1)->direction, DataDirection::Tx);
    EXPECT_EQ(buffer->line(before + 1)->text, QStringLiteral("command"));
    EXPECT_EQ(buffer->line(before + 2)->direction, DataDirection::Rx);
    EXPECT_EQ(buffer->line(before + 2)->text, QStringLiteral("reply"));

    const QList<DataDirection> expected{DataDirection::Rx, DataDirection::Tx, DataDirection::Rx};
    EXPECT_EQ(logged, expected);
}

TEST(Session, ObservedTransmitDoesNotDependOnEcho)
{
    Fixture fixture;
    fixture.session.setEchoEnabled(false);
    ASSERT_TRUE(fixture.openDevice());
    const qint64 before = fixture.session.buffer()->nextLineNumber();

    QMetaObject::invokeMethod(fixture.plugin.lastChannel, "injectTransmitted",
                              Qt::QueuedConnection,
                              Q_ARG(QByteArray, QByteArrayLiteral("seen\n")));

    // Это не эхо собственной отправки, а содержание перехвата: прятать его вместе с эхо
    // значило бы оставить от перехвата только половину обмена.
    ASSERT_TRUE(waitFor([&] { return fixture.session.buffer()->nextLineNumber() > before; }));
    EXPECT_EQ(fixture.session.buffer()->line(before)->direction, DataDirection::Tx);
}

TEST(Session, StatisticsCountTraffic)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());

    ASSERT_TRUE(fixture.receive(QByteArrayLiteral("12345\n")));
    fixture.session.send(QByteArrayLiteral("ab"));

    ASSERT_TRUE(waitFor([&] { return fixture.session.statistics().bytesSent == 2; }));
    EXPECT_EQ(fixture.session.statistics().bytesReceived, 6);
}

TEST(Session, DoesNotPublishStatisticsForEveryPacketWhileOpen)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());

    int notifications = 0;
    QObject::connect(&fixture.session, &Session::statisticsChanged,
                     [&] { ++notifications; });

    // Изменения счётчика видны немедленно через statistics(), но пользовательский
    // интерфейс получает их с частотой m_rateTimer. Иначе несколько пришедших подряд
    // пакетов вынуждали бы статусную строку делать столько же отдельных раскладок.
    fixture.session.buffer()->append(QByteArrayLiteral("first\n"), DataDirection::Rx,
                                     0, /*terminatesLine=*/true);
    fixture.session.buffer()->append(QByteArrayLiteral("second\n"), DataDirection::Rx,
                                     0, /*terminatesLine=*/true);

    EXPECT_EQ(fixture.session.statistics().bytesReceived, 13);
    EXPECT_EQ(notifications, 0);
}

TEST(Session, FixedLengthPacketizerSplitsIncomingData)
{
    Fixture fixture;
    fixture.session.setPacketizerMode(Packetizer::Mode::FixedLength);
    fixture.session.setPacketizerFixedLength(2);
    ASSERT_TRUE(fixture.openDevice());

    const qint64 before = fixture.session.buffer()->nextLineNumber();
    ASSERT_TRUE(fixture.receive(QByteArrayLiteral("abcdef")));

    // Три пакета по два байта — три строки, хотя переводов строк в данных не было.
    EXPECT_TRUE(waitFor([&] {
        return fixture.session.buffer()->nextLineNumber() - before == 3;
    }));
}

TEST(Session, DelimiterPacketizerSplitsIncomingData)
{
    Fixture fixture;
    fixture.session.setPacketizerMode(Packetizer::Mode::Delimiter);
    fixture.session.setPacketizerDelimiter(QByteArrayLiteral(";"));
    ASSERT_TRUE(fixture.openDevice());

    const qint64 before = fixture.session.buffer()->nextLineNumber();
    ASSERT_TRUE(fixture.receive(QByteArrayLiteral("one;two;")));

    EXPECT_TRUE(waitFor([&] {
        return fixture.session.buffer()->nextLineNumber() - before == 2;
    }));
}

TEST(Session, CloseStopsTheChannel)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());

    fixture.session.close();

    EXPECT_EQ(fixture.session.state(), ChannelState::Closed);
    EXPECT_FALSE(fixture.session.isActive());
}

TEST(Session, ReopenAfterCloseWorks)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());
    fixture.session.close();

    fixture.session.open();

    EXPECT_TRUE(waitFor([&] { return fixture.session.state() == ChannelState::Open; }));
}

TEST(Session, LostDeviceBecomesUnavailable)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());

    fixture.plugin.devices.clear();
    fixture.registry.refresh();

    // Именно Unavailable, а не Closed: пользователь порт не закрывал.
    EXPECT_TRUE(waitFor([&] {
        return fixture.session.state() == ChannelState::Unavailable;
    }));
}

TEST(Session, ReturningDeviceIsReopenedAutomatically)
{
    Fixture fixture;
    const auto device = FakeInterfacePlugin::makeDevice(QStringLiteral("a"),
                                                        QStringLiteral("dev-a"));
    ASSERT_TRUE(fixture.openDevice());

    fixture.plugin.devices.clear();
    fixture.registry.refresh();
    ASSERT_TRUE(waitFor([&] {
        return fixture.session.state() == ChannelState::Unavailable;
    }));

    fixture.plugin.devices = {device};
    fixture.registry.refresh();

    // Ради этого перехода и различаются Closed и Unavailable.
    EXPECT_TRUE(waitFor([&] { return fixture.session.state() == ChannelState::Open; }));
}

TEST(Session, ExplicitCloseDisablesAutomaticReopen)
{
    Fixture fixture;
    const auto device = FakeInterfacePlugin::makeDevice(QStringLiteral("a"),
                                                        QStringLiteral("dev-a"));
    ASSERT_TRUE(fixture.openDevice());

    fixture.session.close();

    fixture.plugin.devices.clear();
    fixture.registry.refresh();
    fixture.plugin.devices = {device};
    fixture.registry.refresh();

    // Открывать порт, который пользователь только что закрыл, значило бы спорить с ним.
    waitFor([] { return false; }, 200);
    EXPECT_EQ(fixture.session.state(), ChannelState::Closed);
}

TEST(Session, OpeningAbsentDeviceWaitsForIt)
{
    Fixture fixture;
    const auto device = FakeInterfacePlugin::makeDevice(QStringLiteral("a"),
                                                        QStringLiteral("dev-a"));

    fixture.plugin.devices.clear();
    fixture.registry.refresh();

    fixture.session.setInterfaceId(kDeviceId);
    fixture.session.open();

    EXPECT_EQ(fixture.session.state(), ChannelState::Unavailable);

    // Намерение запомнено: устройство появится — порт откроется сам.
    fixture.plugin.devices = {device};
    fixture.registry.refresh();

    EXPECT_TRUE(waitFor([&] { return fixture.session.state() == ChannelState::Open; }));
}

TEST(Session, ChangingInterfaceClosesTheOldOneWithoutClearingOutput)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());
    ASSERT_TRUE(fixture.receive(QByteArrayLiteral("before-switch\n")));

    fixture.session.setInterfaceId(QStringLiteral("fake:other"));

    EXPECT_EQ(fixture.session.state(), ChannelState::Closed);
    EXPECT_EQ(fixture.session.interfaceId(), QStringLiteral("fake:other"));
    ASSERT_EQ(fixture.session.buffer()->lineCount(), 3);
    EXPECT_EQ(fixture.session.buffer()->line(1)->text, QStringLiteral("before-switch"));
    EXPECT_EQ(fixture.session.buffer()->line(2)->direction, DataDirection::System);
}

TEST(Session, ControlLinesAreReported)
{
    Fixture fixture;
    ASSERT_TRUE(fixture.openDevice());

    EXPECT_TRUE(waitFor([&] {
        return fixture.session.controlLines().value(QStringLiteral("CTS")).toBool();
    }));
}

TEST(Session, UnknownInterfaceReportsError)
{
    Fixture fixture;

    QStringList errors;
    QObject::connect(&fixture.session, &Session::errorOccurred,
                     [&](const QString &message) { errors.append(message); });

    fixture.session.setInterfaceId(QStringLiteral("fake:missing"));
    fixture.session.open();

    // Устройства нет в реестре — сессия сообщает об этом, а не молчит.
    EXPECT_FALSE(errors.isEmpty() && fixture.session.state() == ChannelState::Open);
}

TEST(Session, DestroyingOpenSessionStopsCleanly)
{
    // Поток ввода-вывода должен останавливаться в деструкторе: иначе он пережил бы
    // объекты, на которые ссылается.
    auto fixture = std::make_unique<Fixture>();
    ASSERT_TRUE(fixture->openDevice());

    QPointer<FakeChannel> channel = fixture->plugin.lastChannel;
    ASSERT_FALSE(channel.isNull());

    fixture.reset();

    EXPECT_TRUE(waitFor([&] { return channel.isNull(); }));
}

TEST(Session, DestructionDoesNotDeliverQueuedStateCallbacks)
{
    Fixture fixture;
    auto *session = new Session(&fixture.plugins, &fixture.registry);
    session->setInterfaceId(kDeviceId);
    session->open();
    ASSERT_TRUE(waitFor([&] { return session->state() == ChannelState::Open; }));
    int callbacks = 0;
    QObject::connect(session, &Session::stateChanged, QCoreApplication::instance(),
                     [&](ChannelState, const QString &) { ++callbacks; });
    delete session;
    EXPECT_EQ(callbacks, 0);
}

namespace {

/**
 * \brief Две независимые сессии, которые выводят данные в общий терминал.
 */
struct DualSessionFixture : Fixture
{
    Session second;
    FakeChannel *firstChannel = nullptr;
    FakeChannel *secondChannel = nullptr;

    DualSessionFixture()
        : second(&plugins, &registry)
    {
    }

    bool openBoth()
    {
        if (!openDevice())
            return false;
        firstChannel = plugin.lastChannel;
        second.setSharedBuffer(session.buffer(), 1);
        second.setInterfaceId(kDeviceId);
        second.open();
        if (!waitFor([this] { return second.state() == ChannelState::Open; }))
            return false;
        secondChannel = plugin.lastChannel;
        session.buffer()->clear();
        return firstChannel && secondChannel;
    }

    bool inject(FakeChannel *channel, const QByteArray &data)
    {
        return QMetaObject::invokeMethod(channel, "injectData", Qt::BlockingQueuedConnection,
                                         Q_ARG(QByteArray, data));
    }

    bool hasLine(quint8 source, const QString &text, bool requireComplete = true) const
    {
        const TerminalBuffer *buffer = session.buffer();
        for (qint64 i = buffer->firstLineNumber(); i < buffer->nextLineNumber(); ++i) {
            const auto *line = buffer->line(i);
            if (line && line->source == source && line->text == text
                && (!requireComplete || line->complete))
                return true;
        }
        return false;
    }
};

} // namespace

TEST(SessionSettings, FixedLengthSplitsBothSourcesWithoutMixingTheirPendingData)
{
    DualSessionFixture fixture;
    AppSettings settings;
    settings.packetizerMode = int(Packetizer::Mode::FixedLength);
    settings.packetizerFixedLength = 2;
    applyPacketizerSettings(settings, &fixture.session, &fixture.second);
    ASSERT_TRUE(fixture.openBoth());

    ASSERT_TRUE(fixture.inject(fixture.firstChannel, QByteArrayLiteral("a")));
    ASSERT_TRUE(fixture.inject(fixture.secondChannel, QByteArrayLiteral("bc")));
    ASSERT_TRUE(waitFor([&] { return fixture.hasLine(1, QStringLiteral("bc")); }));
    EXPECT_FALSE(fixture.hasLine(0, QStringLiteral("a"), false));
    ASSERT_TRUE(fixture.inject(fixture.firstChannel, QByteArrayLiteral("d")));
    EXPECT_TRUE(waitFor([&] { return fixture.hasLine(0, QStringLiteral("ad")); }));
}

TEST(SessionSettings, ChangedDelimiterAndTimeoutApplyToBothOpenSessions)
{
    int received = 0;
    DualSessionFixture fixture;
    ASSERT_TRUE(fixture.openBoth());
    AppSettings settings;
    settings.packetizerMode = int(Packetizer::Mode::Delimiter);
    settings.packetizerDelimiterHex = QStringLiteral("3B");
    applyPacketizerSettings(settings, &fixture.session, &fixture.second);
    ASSERT_TRUE(fixture.inject(fixture.firstChannel, QByteArrayLiteral("one;")));
    ASSERT_TRUE(fixture.inject(fixture.secondChannel, QByteArrayLiteral("two;")));
    ASSERT_TRUE(waitFor([&] {
        return fixture.hasLine(0, QStringLiteral("one;"))
            && fixture.hasLine(1, QStringLiteral("two;"));
    }));

    settings.packetizerMode = int(Packetizer::Mode::InterByteTimeout);
    settings.packetizerTimeoutMs = 200;
    applyPacketizerSettings(settings, &fixture.session, &fixture.second);
    QObject::connect(&fixture.session, &Session::dataReceived, &fixture.session,
                     [&](const QByteArray &, qint64) { ++received; });
    QObject::connect(&fixture.second, &Session::dataReceived, &fixture.second,
                     [&](const QByteArray &, qint64) { ++received; });
    ASSERT_TRUE(fixture.inject(fixture.firstChannel, QByteArrayLiteral("three")));
    ASSERT_TRUE(fixture.inject(fixture.secondChannel, QByteArrayLiteral("four")));
    ASSERT_TRUE(waitFor([&] { return received == 2; }));
    EXPECT_FALSE(fixture.hasLine(0, QStringLiteral("three"), false));
    EXPECT_FALSE(fixture.hasLine(1, QStringLiteral("four"), false));
    EXPECT_TRUE(waitFor([&] {
        return fixture.hasLine(0, QStringLiteral("three"))
            && fixture.hasLine(1, QStringLiteral("four"));
    }));
}
