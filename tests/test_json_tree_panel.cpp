/**
 * \file test_json_tree_panel.cpp
 * \brief Тесты проводки панели разбора JSON: чтение потока, троттлинг, настройки.
 */
#include "JsonRateDelegate.h"
#include "JsonClock.h"
#include "JsonStreamFramer.h"
#include "JsonTreePanel.h"
#include "JsonTreePlugin.h"
#include "JsonTreeView.h"
#include "SchemaForm.h"

#include "support/FakePanelHost.h"
#include "support/TestSupport.h"

#include <spotty/data/JsonTreeModel.h>
#include <terminal/TerminalBuffer.h>

#include <gtest/gtest.h>

#include <utility>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFormLayout>
#include <QLabel>
#include <QScrollArea>
#include <QScrollBar>
#include <QScopeGuard>
#include <QToolButton>
#include <QTreeWidget>
#include <QTranslator>
#include <QVBoxLayout>

using namespace spotty;

namespace {

/// \brief Строка терминала, пришедшая от устройства и завершённая переводом строки.
TerminalLine incoming(const QString &text, qint64 monotonicNs = 0, bool complete = true)
{
    TerminalLine line;
    line.text = text;
    line.monotonicNs = monotonicNs;
    line.direction = DataDirection::Rx;
    line.complete = complete;
    return line;
}

/// \brief Прокрутить очередь событий, пока не отработают таймеры троттлинга.
void settle(int milliseconds = 400)
{
    const QDeadlineTimer deadline(milliseconds);
    while (!deadline.hasExpired())
        QApplication::processEvents(QEventLoop::AllEvents, 20);
}

/// \brief Панель вместе со всем, что ей нужно; порядок разрушения важен.
struct Fixture
{
    test::TempDir dir;
    test::FakePanelHost host{dir.path()};
    JsonTreePlugin plugin;
    QWidget *panel = nullptr;

    Fixture()
    {
        host.id = QStringLiteral("jsontree");
        panel = plugin.createPanel(QStringLiteral("jsontree"), &host, nullptr);
        panel->show();
    }

    ~Fixture() { delete panel; }

    QTreeWidget *tree() const { return panel->findChild<QTreeWidget *>(); }
};

} // namespace

TEST(JsonTreePanel, ParsesIncomingLinesIntoTheTree)
{
    Fixture fixture;
    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"temp":23.5,"ok":true})")));
    settle();

    QTreeWidget *tree = fixture.tree();
    ASSERT_NE(tree, nullptr);
    EXPECT_EQ(tree->topLevelItemCount(), 2);
}

TEST(JsonTreePanel, IncompleteLineIsNotParsedAndNotSkipped)
{
    // Записанная ловушка плоттера: недописанную строку нельзя ни разбирать сейчас, ни
    // считать пройденной. Половина документа — это мусор, а пропустив её, мы потеряли бы
    // данные насовсем.
    Fixture fixture;
    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"temp":2)"), 0,
                                             /*complete=*/false));
    settle(200);
    EXPECT_EQ(fixture.tree()->topLevelItemCount(), 0);

    // Строка достроилась, и следующий сигнал обязан её перечитать.
    fixture.host.terminalLines[0] = incoming(QStringLiteral(R"({"temp":23.5})"));
    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"other":1})"), 1000));
    settle();

    EXPECT_EQ(fixture.tree()->topLevelItemCount(), 2);
}

TEST(JsonTreePanel, OutgoingLinesAreIgnored)
{
    Fixture fixture;
    TerminalLine sent = incoming(QStringLiteral(R"({"temp":1})"));
    sent.direction = DataDirection::Tx;
    fixture.host.appendTerminalLine(sent);
    settle(200);

    // Своё отправленное — не телеметрия устройства.
    EXPECT_EQ(fixture.tree()->topLevelItemCount(), 0);
}

TEST(JsonTreePanel, PauseStopsParsingAndDoesNotCatchUpAfterwards)
{
    Fixture fixture;
    auto *panel = qobject_cast<JsonTreePanel *>(fixture.panel);
    ASSERT_NE(panel, nullptr);

    auto *pause = panel->findChildren<QToolButton *>().value(0);
    ASSERT_NE(pause, nullptr);
    pause->click();
    ASSERT_TRUE(panel->isPaused());

    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"hidden":1})")));
    settle(200);
    EXPECT_EQ(fixture.tree()->topLevelItemCount(), 0);

    pause->click();
    ASSERT_FALSE(panel->isPaused());
    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"shown":1})"), 1000));
    settle();

    // Пропущенное во время паузы не догоняет: номер строки двигался и на паузе.
    ASSERT_EQ(fixture.tree()->topLevelItemCount(), 1);
    EXPECT_EQ(fixture.tree()->topLevelItem(0)->text(0), QStringLiteral("shown"));
}

TEST(JsonTreePanel, TreeIsNotRebuiltOnEveryDocument)
{
    // Сигнал модели приходит на каждый документ, а перерисовка обязана идти по таймеру:
    // иначе поток интерфейса уходит в отрисовку целиком (записанная ловушка плоттера).
    Fixture fixture;
    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"a":1})")));

    // Сразу после прихода строки дерево ещё пусто — обработчик только взвёл таймер.
    EXPECT_EQ(fixture.tree()->topLevelItemCount(), 0);

    settle();
    EXPECT_EQ(fixture.tree()->topLevelItemCount(), 1);
}

TEST(JsonTreePanel, NodeItemsAreCreatedOnce)
{
    Fixture fixture;
    for (int i = 0; i < 20; ++i) {
        fixture.host.appendTerminalLine(
            incoming(QStringLiteral(R"({"a":%1})").arg(i), i * 1'000'000));
    }
    settle();

    // Узел создаётся при появлении пути, дальше меняется только значение.
    ASSERT_EQ(fixture.tree()->topLevelItemCount(), 1);
    EXPECT_EQ(fixture.tree()->topLevelItem(0)->text(1), QStringLiteral("19"));
}

TEST(JsonTreePanel, ArrayIdentityKeyFromSettingsRebuildsTheTree)
{
    Fixture fixture;
    fixture.host.appendTerminalLine(
        incoming(QStringLiteral(R"({"s":[{"id":1,"v":10},{"id":2,"v":20}]})")));
    settle();

    // Без ключа элементы различаются по позициям в массиве.
    ASSERT_EQ(fixture.tree()->topLevelItemCount(), 1);
    EXPECT_EQ(fixture.tree()->topLevelItem(0)->childCount(), 2);
    EXPECT_EQ(fixture.tree()->topLevelItem(0)->child(0)->text(0), QStringLiteral("[0]"));
    EXPECT_EQ(fixture.tree()->topLevelItem(0)->child(1)->text(0), QStringLiteral("[1]"));

    fixture.host.settings.insert(QStringLiteral("arrayKey"), QStringLiteral("id"));
    Q_EMIT fixture.host.settingsReset();

    fixture.host.appendTerminalLine(
        incoming(QStringLiteral(R"({"s":[{"id":1,"v":10},{"id":2,"v":20}]})"), 1'000'000));
    settle();

    // С ключом — ветка на каждый элемент.
    ASSERT_EQ(fixture.tree()->topLevelItemCount(), 1);
    EXPECT_EQ(fixture.tree()->topLevelItem(0)->childCount(), 2);
    EXPECT_EQ(fixture.tree()->topLevelItem(0)->child(0)->text(0), QStringLiteral("1"));
    EXPECT_EQ(fixture.tree()->topLevelItem(0)->child(0)->childCount(), 2);
}

TEST(JsonTreePanel, ShowsEveryAccessPointInNestedWifiList)
{
    Fixture fixture;
    fixture.host.appendTerminalLine(incoming(QStringLiteral(
        R"({"wifi":[{"wifiList":[{"bssid":"aa:01","rssi":-62},)"
        R"({"bssid":"bb:02","rssi":-83},{"bssid":"cc:03","rssi":-86}]}]})")));
    settle();
    const auto lists = fixture.tree()->findItems(QStringLiteral("wifiList"),
                                                Qt::MatchExactly | Qt::MatchRecursive);
    ASSERT_EQ(lists.size(), 1);
    ASSERT_EQ(lists.first()->childCount(), 3);
    EXPECT_EQ(lists.first()->child(0)->text(0), QStringLiteral("[0]"));
    EXPECT_EQ(lists.first()->child(1)->text(0), QStringLiteral("[1]"));
    EXPECT_EQ(lists.first()->child(2)->text(0), QStringLiteral("[2]"));
}

TEST(JsonTreePanel, ArrayDisplaySettingSwitchesBetweenElementsAndMergedFields)
{
    Fixture fixture;
    const QString document = QStringLiteral(R"({"wifiList":[{"bssid":"aa"},{"bssid":"bb"}]})");
    fixture.host.appendTerminalLine(incoming(document));
    settle();
    const auto list = [&] {
        return fixture.tree()->findItems(QStringLiteral("wifiList"), Qt::MatchExactly);
    };
    ASSERT_EQ(list().size(), 1);
    EXPECT_EQ(list().first()->childCount(), 2);
    EXPECT_TRUE(list().first()->text(1).isEmpty());

    fixture.host.settings.insert(QStringLiteral("showArrayElements"), false);
    Q_EMIT fixture.host.settingsReset();
    fixture.host.appendTerminalLine(incoming(document));
    settle();
    ASSERT_EQ(list().size(), 1);
    EXPECT_EQ(list().first()->text(1), QStringLiteral("2 element(s)"));
    ASSERT_EQ(list().first()->childCount(), 1);
    EXPECT_EQ(list().first()->child(0)->text(0), QStringLiteral("bssid"));
    EXPECT_EQ(list().first()->child(0)->text(1), QStringLiteral("bb"));

    fixture.host.settings.insert(QStringLiteral("showArrayElements"), true);
    Q_EMIT fixture.host.settingsReset();
    fixture.host.appendTerminalLine(incoming(document));
    settle();
    ASSERT_EQ(list().size(), 1);
    EXPECT_EQ(list().first()->childCount(), 2);
    EXPECT_TRUE(list().first()->text(1).isEmpty());
}

TEST(JsonTreePanel, HiddenArraysShowTheirCurrentSizesWithoutRebuildingTheTree)
{
    Fixture fixture;
    fixture.host.settings.insert(QStringLiteral("showArrayElements"), false);
    Q_EMIT fixture.host.settingsReset();
    fixture.host.appendTerminalLine(incoming(QStringLiteral(
        R"({"wifiList":[{"rssi":-62},{"rssi":-62}],"empty":[],"scalar":[1,2,3],)"
        R"("mixed":[{"v":1},2]})")));
    settle();
    const auto item = [&](const QString &name) {
        return fixture.tree()->findItems(name, Qt::MatchExactly).value(0);
    };
    QTreeWidgetItem *array = item(QStringLiteral("wifiList"));
    ASSERT_NE(array, nullptr);
    EXPECT_EQ(array->text(1), QStringLiteral("2 element(s)"));
    for (const auto &[name, text] : {std::pair{"empty", "0 element(s)"},
                                    {"scalar", "3 element(s)"}, {"mixed", "2 element(s)"}}) {
        QTreeWidgetItem *node = item(QLatin1String(name));
        ASSERT_NE(node, nullptr);
        EXPECT_EQ(node->text(1), QLatin1String(text));
    }

    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"wifiList":[{"rssi":-62}]})")));
    settle();
    EXPECT_EQ(item(QStringLiteral("wifiList")), array);
    EXPECT_EQ(array->text(1), QStringLiteral("1 element(s)"));

    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"wifiList":[]})")));
    settle();
    EXPECT_EQ(item(QStringLiteral("wifiList")), array);
    EXPECT_EQ(array->text(1), QStringLiteral("0 element(s)"));
}

TEST(JsonTreePanel, EveryColumnCarriesTheNodeIndex)
{
    // Регрессия: индекс узла записывался только в первую колонку, а делегат получает
    // индекс той ячейки, которую рисует. В колонке частоты узел выходил невалидным, и
    // колонка оставалась пустой — при том, что данные в модели были.
    Fixture fixture;
    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"temp":1})")));
    settle();

    QTreeWidgetItem *item = fixture.tree()->topLevelItem(0);
    ASSERT_NE(item, nullptr);
    for (int column = 0; column < fixture.tree()->columnCount(); ++column) {
        const QVariant node = item->data(column, JsonRateDelegate::kNodeRole);
        EXPECT_TRUE(node.isValid()) << "колонка " << column << " без индекса узла";
        EXPECT_GT(node.toInt(), 0) << "колонка " << column << " с индексом корня";
    }
}

TEST(JsonTreePanel, ValuesKeepUpdatingWhileRateWindowFills)
{
    // Значения не должны ждать накопления окна для расчёта частоты.
    Fixture fixture;
    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"temp":1})"), 0));
    settle(200);

    QTreeWidgetItem *item = fixture.tree()->topLevelItem(0);
    ASSERT_NE(item, nullptr);
    const int node = item->data(2, JsonRateDelegate::kNodeRole).toInt();

    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"temp":2})"), 100'000'000));
    settle(200);

    JsonTreeModel *model = fixture.panel->findChild<JsonTreeModel *>();
    ASSERT_EQ(model, nullptr); // Модель принадлежит плагину, а не панели.

    // Значение обновилось — значит документ дошёл; частота считается по тем же отсчётам.
    EXPECT_EQ(item->text(1), QStringLiteral("2"));
    EXPECT_GT(node, 0);
}

TEST(JsonTreePanel, ExpandAndCollapseButtonsWorkOnNestedTree)
{
    Fixture fixture;
    fixture.host.appendTerminalLine(
        incoming(QStringLiteral(R"({"status":{"ok":true,"code":0}})")));
    settle();

    QTreeWidgetItem *branch = fixture.tree()->topLevelItem(0);
    ASSERT_NE(branch, nullptr);
    ASSERT_EQ(branch->childCount(), 2);

    const auto buttonWithTip = [&fixture](const QString &fragment) -> QToolButton * {
        for (QToolButton *button : fixture.panel->findChildren<QToolButton *>()) {
            if (button->toolTip().contains(fragment))
                return button;
        }
        return nullptr;
    };

    QToolButton *collapse = buttonWithTip(QStringLiteral("Collapse"));
    QToolButton *expand = buttonWithTip(QStringLiteral("Expand"));
    ASSERT_NE(collapse, nullptr);
    ASSERT_NE(expand, nullptr);

    collapse->click();
    EXPECT_FALSE(branch->isExpanded());

    expand->click();
    EXPECT_TRUE(branch->isExpanded());
}

TEST(JsonTreePanel, FlashSettingsSurviveThroughTheHost)
{
    // Кнопка пишет настройку, а применение читает её обратно — без блокировки сигналов
    // применение отменяло бы само себя.
    test::TempDir dir;
    test::FakePanelHost host(dir.path());
    host.id = QStringLiteral("jsontree");
    host.settings.insert(QStringLiteral("flashOnChange"), false);
    host.settings.insert(QStringLiteral("flashMs"), 700);

    JsonTreePlugin plugin;
    QWidget *panel = plugin.createPanel(QStringLiteral("jsontree"), &host, nullptr);
    panel->show();

    EXPECT_FALSE(host.settings.value(QStringLiteral("flashOnChange")).toBool());
    EXPECT_EQ(host.settings.value(QStringLiteral("flashMs")).toInt(), 700);

    delete panel;
}

TEST(JsonTreePanel, SchemaCarriesTheDocumentedKeys)
{
    JsonTreePlugin plugin;
    const SettingsSchema schema = plugin.settingsSchema();

    const SettingsField *arrayKey = schema.field(QStringLiteral("arrayKey"));
    const SettingsField *maxNodes = schema.field(QStringLiteral("maxNodes"));
    const SettingsField *timeout = schema.field(QStringLiteral("pendingTimeoutMs"));
    const SettingsField *rateUnit = schema.field(QStringLiteral("rateUnit"));
    const SettingsField *staleTimeout = schema.field(QStringLiteral("staleTimeoutMs"));
    const SettingsField *showArrayElements = schema.field(QStringLiteral("showArrayElements"));
    ASSERT_NE(arrayKey, nullptr);
    ASSERT_NE(maxNodes, nullptr);
    ASSERT_NE(timeout, nullptr);
    ASSERT_NE(rateUnit, nullptr);
    ASSERT_NE(staleTimeout, nullptr);
    ASSERT_NE(showArrayElements, nullptr);

    // Ключ идентификации — текст, а не список: автоопределения нет намеренно, а список с
    // пустым умолчанием был бы неотличим от «ничего нет».
    EXPECT_EQ(arrayKey->type, SettingsField::Text);
    EXPECT_TRUE(arrayKey->defaultValue.toString().isEmpty());
    EXPECT_EQ(maxNodes->type, SettingsField::Integer);
    EXPECT_EQ(maxNodes->defaultValue.toInt(), JsonTreeModel::kDefaultMaxNodes);
    EXPECT_EQ(timeout->defaultValue.toInt(), 2000);
    EXPECT_EQ(rateUnit->type, SettingsField::Choice);
    EXPECT_EQ(rateUnit->defaultValue.toString(), QStringLiteral("hz"));
    ASSERT_EQ(rateUnit->options.size(), 2);
    EXPECT_EQ(rateUnit->options.at(1).value.toString(), QStringLiteral("ms"));
    EXPECT_EQ(staleTimeout->type, SettingsField::Integer);
    EXPECT_EQ(staleTimeout->defaultValue.toInt(), JsonTreeModel::kDefaultStaleTimeoutMs);
    EXPECT_EQ(showArrayElements->type, SettingsField::Toggle);
    EXPECT_TRUE(showArrayElements->defaultValue.toBool());
}

TEST(JsonTreePanel, StaleTimeoutHidesWithoutNewDataAndSettingsRestoreVisibility)
{
    Fixture fixture;
    fixture.host.settings.insert(QStringLiteral("staleTimeoutMs"), 100);
    Q_EMIT fixture.host.settingsReset();
    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"temperature":20})")));
    auto *hide = fixture.panel->findChildren<QToolButton *>().value(2);
    ASSERT_NE(hide, nullptr);
    hide->setChecked(true);
    settle(500);
    QTreeWidgetItem *item = fixture.tree()->topLevelItem(0);
    ASSERT_NE(item, nullptr);
    EXPECT_TRUE(item->isHidden());

    fixture.host.settings.insert(QStringLiteral("staleTimeoutMs"), 5000);
    Q_EMIT fixture.host.settingsReset();
    EXPECT_FALSE(item->isHidden());
}

TEST(JsonTreePanel, SettingsHintsWrapAcrossTheFormAndRemainReachable)
{
    QTranslator translator;
    const QPalette originalPalette = qApp->palette();
    const auto restorePalette = qScopeGuard([&] { qApp->setPalette(originalPalette); });
    const QString translationPath = qEnvironmentVariable("SPOTTY_TEST_QM");
    if (!translationPath.isEmpty() && translator.load(translationPath))
        qApp->installTranslator(&translator);
    JsonTreePlugin plugin;
    QScrollArea scroll;
    scroll.setObjectName(QStringLiteral("schemaScroll"));
    scroll.setFrameShape(QFrame::NoFrame);
    QFile sheet(qEnvironmentVariable("SPOTTY_TEST_QSS"));
    if (!sheet.fileName().isEmpty() && sheet.open(QIODevice::ReadOnly)) {
        scroll.setStyleSheet(QString::fromUtf8(sheet.readAll()));
        QFont font = scroll.font();
        font.setPointSize(13);
        scroll.setFont(font);
        QFile paletteFile(sheet.fileName() + QStringLiteral(".pal"));
        if (paletteFile.open(QIODevice::ReadOnly)) {
            const auto colors = QString::fromUtf8(paletteFile.readAll()).split(u' ', Qt::SkipEmptyParts);
            if (colors.size() >= 6) {
                QPalette palette = scroll.palette();
                palette.setColor(QPalette::Window, QColor(colors[0]));
                palette.setColor(QPalette::WindowText, QColor(colors[1]));
                palette.setColor(QPalette::Base, QColor(colors[2]));
                palette.setColor(QPalette::Text, QColor(colors[1]));
                palette.setColor(QPalette::Button, QColor(colors[3]));
                palette.setColor(QPalette::ButtonText, QColor(colors[1]));
                palette.setColor(QPalette::Highlight, QColor(colors[4]));
                qApp->setPalette(palette);
                scroll.setPalette(palette);
            }
        }
    }
    scroll.setWidgetResizable(true);
    scroll.viewport()->setAutoFillBackground(false);
    auto *page = new QWidget(&scroll);
    page->setAutoFillBackground(false);
    auto *layout = new QVBoxLayout(page);
    auto *form = new SchemaForm(plugin.settingsSchema(), {}, page);
    layout->addWidget(form);
    layout->addStretch(1);
    scroll.setWidget(page);
    scroll.resize(460, 300);
    scroll.show();
    QCoreApplication::processEvents();
    const QString snapshotDir = qEnvironmentVariable("SPOTTY_TEST_SNAPSHOT_DIR");
    if (!snapshotDir.isEmpty())
        scroll.grab().save(QDir(snapshotDir).filePath(QStringLiteral("json-settings.png")));

    const auto hints = form->findChildren<QLabel *>(QStringLiteral("hintLabel"));
    ASSERT_FALSE(hints.isEmpty());
    for (QLabel *hint : hints) {
        auto *layout = qobject_cast<QFormLayout *>(hint->parentWidget()->layout());
        ASSERT_NE(layout, nullptr);
        int row = -1;
        QFormLayout::ItemRole role = QFormLayout::LabelRole;
        layout->getWidgetPosition(hint, &row, &role);
        EXPECT_GE(row, 0);
        EXPECT_EQ(role, QFormLayout::SpanningRole);
        EXPECT_GE(hint->height(), hint->heightForWidth(hint->width())) << qPrintable(hint->text());
    }
    EXPECT_GT(scroll.verticalScrollBar()->maximum(), 0);
    for (QWidget *widget : page->findChildren<QWidget *>()) {
        if (widget->minimumSizeHint().width() > 150)
            fprintf(stderr, "WIDGET %s min=%d size=%d text=%s\n", widget->metaObject()->className(), widget->minimumSizeHint().width(), widget->width(), qPrintable(widget->property("text").toString()));
    }
    EXPECT_EQ(scroll.horizontalScrollBar()->maximum(), 0);
    scroll.verticalScrollBar()->setValue(scroll.verticalScrollBar()->maximum());
    QCoreApplication::processEvents();
    EXPECT_EQ(scroll.verticalScrollBar()->value(), scroll.verticalScrollBar()->maximum());
    if (!snapshotDir.isEmpty())
        scroll.grab().save(QDir(snapshotDir).filePath(QStringLiteral("json-settings-bottom.png")));
    qApp->removeTranslator(&translator);
}

TEST(JsonTreePanel, PluginDeclaresOneRailPanel)
{
    JsonTreePlugin plugin;
    const QList<PanelDescriptor> panels = plugin.panels();

    ASSERT_EQ(panels.size(), 1);
    EXPECT_EQ(panels.first().id, QStringLiteral("jsontree"));
    EXPECT_EQ(panels.first().placement, PanelPlacement::Rail);
}

TEST(JsonRateDelegateTest, FormatsRateForReading)
{
    // Прочерк отличает «частоты ещё нет» от честно измеренной низкой частоты.
    EXPECT_EQ(formatRate(0.0), QStringLiteral("—"));
    EXPECT_EQ(formatRate(12.4), QStringLiteral("12"));
    EXPECT_EQ(formatRate(1.37), QStringLiteral("1.4"));
    EXPECT_EQ(formatRate(0.03), QStringLiteral("0.0"));
    EXPECT_EQ(formatRate(0.0, true), QStringLiteral("—"));
    EXPECT_EQ(formatRate(2.0, true), QStringLiteral("500"));
    EXPECT_EQ(formatRate(100.0, true), QStringLiteral("10.0"));
    EXPECT_EQ(formatRate(1000.0, true), QStringLiteral("1.00"));
    EXPECT_EQ(formatRate(1000000.0, true), QStringLiteral("0.001"));
}

TEST(JsonTreePanel, RateUnitSettingUpdatesDelegateAndHeader)
{
    Fixture fixture;
    auto *delegate = fixture.panel->findChild<JsonRateDelegate *>();
    ASSERT_NE(delegate, nullptr);
    EXPECT_FALSE(delegate->periodMs());
    EXPECT_EQ(fixture.tree()->headerItem()->text(2), QStringLiteral("Rate (Hz)"));

    fixture.host.settings.insert(QStringLiteral("rateUnit"), QStringLiteral("ms"));
    Q_EMIT fixture.host.settingsReset();
    EXPECT_TRUE(delegate->periodMs());
    EXPECT_EQ(fixture.tree()->headerItem()->text(2), QStringLiteral("Period (ms)"));

    fixture.host.settings.insert(QStringLiteral("rateUnit"), QStringLiteral("hz"));
    Q_EMIT fixture.host.settingsReset();
    EXPECT_FALSE(delegate->periodMs());
    EXPECT_EQ(fixture.tree()->headerItem()->text(2), QStringLiteral("Rate (Hz)"));
}

TEST(JsonRateDelegateTest, StripsTextSoItCanDrawItItself)
{
    // Проверять раскладку пикселями бесполезно — она зависит от стиля и таблицы стилей,
    // поэтому initStyleOption() зовётся напрямую, как в тесте квадратика плоттера.
    JsonTreeModel model;
    JsonRateDelegate delegate(&model);

    QTreeWidget tree;
    tree.setColumnCount(3);
    auto *item = new QTreeWidgetItem(&tree);
    item->setText(0, QStringLiteral("temp"));

    QStyleOptionViewItem option;
    const QModelIndex index = tree.model()->index(0, 0);

    struct Probe : JsonRateDelegate
    {
        using JsonRateDelegate::initStyleOption;
        using JsonRateDelegate::JsonRateDelegate;
    };
    Probe probe(&model);
    probe.initStyleOption(&option, index);

    EXPECT_TRUE(option.text.isEmpty());
}

TEST(JsonTreePanel, FixedLengthFragmentsPreserveSpacesInsideStrings)
{
    Fixture fixture;
    TerminalLine first = incoming(QStringLiteral(R"({"message":"hello )"));
    first.raw = first.text.toUtf8();
    TerminalLine second = incoming(QStringLiteral(R"( world","number":4})"));
    second.raw = second.text.toUtf8();
    fixture.host.appendTerminalLine(first);
    fixture.host.appendTerminalLine(second);
    settle();

    QTreeWidget *tree = fixture.tree();
    ASSERT_EQ(tree->topLevelItemCount(), 2);
    const auto items = tree->findItems(QStringLiteral("message"), Qt::MatchExactly);
    ASSERT_EQ(items.size(), 1);
    EXPECT_EQ(items.first()->text(1), QStringLiteral("hello  world"));
}

TEST(JsonTreePanel, InterleavedMultilineDocumentsRemainIndependentPerSource)
{
    Fixture fixture;
    const auto append = [&](const QString &text, quint8 source) {
        TerminalLine line = incoming(text);
        line.source = source;
        line.raw = text.toUtf8() + '\n';
        fixture.host.appendTerminalLine(line);
    };
    append(QStringLiteral("{"), 0);
    append(QStringLiteral("{"), 1);
    append(QStringLiteral(R"(  "first": 1)"), 0);
    append(QStringLiteral(R"(  "second": 2)"), 1);
    append(QStringLiteral("}"), 0);
    append(QStringLiteral("}"), 1);
    settle();

    QTreeWidget *tree = fixture.tree();
    EXPECT_EQ(tree->findItems(QStringLiteral("first"), Qt::MatchExactly).size(), 1);
    EXPECT_EQ(tree->findItems(QStringLiteral("second"), Qt::MatchExactly).size(), 1);
}

TEST(JsonTreePanel, ParsesACompletedExistingLineWithoutWaitingForAnotherLine)
{
    Fixture fixture;
    fixture.host.appendTerminalLine(incoming(QStringLiteral(R"({"answer":4)"), 0, false));
    fixture.host.terminalLines[0] = incoming(QStringLiteral(R"({"answer":42})"));
    Q_EMIT fixture.host.terminalLineFinalized(0);
    settle();

    const auto items = fixture.tree()->findItems(QStringLiteral("answer"), Qt::MatchExactly);
    ASSERT_EQ(items.size(), 1);
    EXPECT_EQ(items.first()->text(1), QStringLiteral("42"));
}

namespace {

/**
 * \brief Хост с настоящим буфером: порядок его сигналов важен для подписчика.
 */
class BufferPanelHost : public test::FakePanelHost
{
public:
    explicit BufferPanelHost(const QString &path)
        : FakePanelHost(path)
    {
        QObject::connect(&buffer, &TerminalBuffer::linesAppended, this,
                         &IPanelHost::terminalLinesAppended);
        QObject::connect(&buffer, &TerminalBuffer::lineFinalized, this,
                         &IPanelHost::terminalLineFinalized);
        QObject::connect(&buffer, &TerminalBuffer::lineUpdated, this,
                         &IPanelHost::terminalLineUpdated);
    }

    qint64 firstLineNumber() const override { return buffer.firstLineNumber(); }
    qint64 nextLineNumber() const override { return buffer.nextLineNumber(); }
    bool line(qint64 number, TerminalLine *out) const override
    {
        const auto *line = buffer.line(number);
        if (!line || !out)
            return false;
        out->text = line->text;
        out->raw = line->raw;
        out->monotonicNs = line->monotonicNs;
        out->direction = line->direction;
        out->source = line->source;
        out->complete = line->complete;
        return true;
    }

    TerminalBuffer buffer;
};

} // namespace

TEST(JsonTreePanel, RealTerminalBufferDeliversSplitAndFinalizedLinesFromBothSources)
{
    test::TempDir dir;
    BufferPanelHost host(dir.path());
    JsonTreePlugin plugin;
    QWidget *panel = plugin.createPanel(QStringLiteral("jsontree"), &host, nullptr);
    ASSERT_NE(panel, nullptr);
    host.buffer.append(QByteArrayLiteral(R"({"name":"green )"), DataDirection::Rx, 1, true, 1);
    host.buffer.append(QByteArrayLiteral("{\"a\":1}\n"), DataDirection::Rx, 2, false, 0);
    host.buffer.append(QByteArrayLiteral(R"( light"})"), DataDirection::Rx, 3, true, 1);
    settle();

    const auto *model = plugin.findChild<JsonTreeModel *>();
    ASSERT_NE(model, nullptr);
    EXPECT_EQ(model->documents(), 2);
    QTreeWidget *tree = panel->findChild<QTreeWidget *>();
    ASSERT_NE(tree, nullptr);
    const auto items = tree->findItems(QStringLiteral("name"), Qt::MatchExactly);
    ASSERT_EQ(items.size(), 1);
    EXPECT_EQ(items.first()->text(1), QStringLiteral("green  light"));
    delete panel;
}

TEST(JsonStreamFramer, FindsAdjacentDocumentsAcrossArbitraryBoundaries)
{
    JsonStreamFramer framer;
    EXPECT_TRUE(framer.feed(QStringLiteral(R"(noise {"message":"one )"), 0).isEmpty());
    const auto docs = framer.feed(QStringLiteral(R"( two"}{"next":2}[3,4]{"last":)"), 1);
    ASSERT_EQ(docs.size(), 3);
    EXPECT_EQ(docs[0].object().value(QStringLiteral("message")).toString(),
              QStringLiteral("one  two"));
    EXPECT_EQ(docs[1].object().value(QStringLiteral("next")).toInt(), 2);
    EXPECT_TRUE(docs[2].isArray());
    const auto final = framer.feed(QStringLiteral("5}"), 2);
    ASSERT_EQ(final.size(), 1);
    EXPECT_EQ(final[0].object().value(QStringLiteral("last")).toInt(), 5);
}

TEST(JsonStreamFramer, RecoversWhenBoardStartsANewDocumentAfterTruncatedNumber)
{
    JsonStreamFramer framer;
    EXPECT_TRUE(framer.feed(QStringLiteral(R"({"accel":[{"ax":10.025)"), 0).isEmpty());
    const auto docs = framer.feed(QStringLiteral(
        R"({"accel":[{"timeUs":10294001513,"ax":0.008973}],"vehicle":[{"speed":0}]} )"), 1);
    ASSERT_EQ(docs.size(), 1);
    EXPECT_TRUE(docs.first().object().contains(QStringLiteral("vehicle")));
    EXPECT_EQ(framer.counters().abandoned, 1u);
}

TEST(JsonTreePanel, ParsesContinuousStreamWithoutWaitingForTerminalLineEnd)
{
    test::TempDir dir;
    BufferPanelHost host(dir.path());
    JsonTreePlugin plugin;
    QWidget *panel = plugin.createPanel(QStringLiteral("jsontree"), &host, nullptr);
    ASSERT_NE(panel, nullptr);
    host.buffer.append(QByteArrayLiteral(R"({"accel":[{"ax":1}]})"), DataDirection::Rx, 1);
    host.buffer.append(QByteArrayLiteral(R"({"accel":[{"ax":2}]})"), DataDirection::Rx, 2);
    const auto *model = plugin.findChild<JsonTreeModel *>();
    ASSERT_NE(model, nullptr);
    EXPECT_EQ(model->documents(), 2);
    settle();
    auto *tree = panel->findChild<QTreeWidget *>();
    ASSERT_NE(tree, nullptr);
    const auto items = tree->findItems(QStringLiteral("ax"), Qt::MatchExactly | Qt::MatchRecursive);
    ASSERT_EQ(items.size(), 1);
    EXPECT_EQ(items.first()->text(1), QStringLiteral("2"));
    delete panel;
}

TEST(JsonTreePanel, InterleavedOpenLinesKeepSourceAndClockIndependent)
{
    test::TempDir dir;
    BufferPanelHost host(dir.path());
    JsonTreePlugin plugin;
    QWidget *panel = plugin.createPanel(QStringLiteral("jsontree"), &host, nullptr);
    ASSERT_NE(panel, nullptr);
    host.buffer.append(QByteArrayLiteral(R"({"accel":{"ax":)"), DataDirection::Rx,
                       9'000'000'000, false, 0);
    host.buffer.append(QByteArrayLiteral(R"({"vehicle":{"speed":2}})"), DataDirection::Rx,
                       1, false, 1);
    host.buffer.append(QByteArrayLiteral("1}}"), DataDirection::Rx, 0, false, 0);
    const auto *model = plugin.findChild<JsonTreeModel *>();
    ASSERT_NE(model, nullptr);
    EXPECT_EQ(model->documents(), 2);
    settle();
    auto *tree = panel->findChild<QTreeWidget *>();
    ASSERT_NE(tree, nullptr);
    const auto items = tree->findItems(QStringLiteral("ax"), Qt::MatchExactly | Qt::MatchRecursive);
    ASSERT_EQ(items.size(), 1);
    const int node = items.first()->data(0, JsonRateDelegate::kNodeRole).toInt();
    EXPECT_EQ(items.first()->text(1), QStringLiteral("1"));
    EXPECT_LT(model->nsSinceChange(node, jsonMonotonicNow()), 2'000'000'000);
    EXPECT_FALSE(model->isStale(node, jsonMonotonicNow()));
    delete panel;
}

TEST(JsonStreamFramer, HandlesEscapesAndDoesNotCountFragmentsAsLines)
{
    JsonStreamFramer framer;
    framer.setMaxPendingLines(2);
    EXPECT_TRUE(framer.feed(QStringLiteral(R"({"value":"a\)"), 0).isEmpty());
    EXPECT_TRUE(framer.feed(QStringLiteral(R"("{b})"), 1).isEmpty());
    for (int i = 0; i < 250; ++i)
        EXPECT_TRUE(framer.feed(QStringLiteral("x"), i + 2).isEmpty());
    const auto docs = framer.feed(QStringLiteral(R"("})"), 252);
    ASSERT_EQ(docs.size(), 1);
    EXPECT_EQ(docs[0].object().value(QStringLiteral("value")).toString(),
              QStringLiteral("a\"{b}") + QString(250, u'x'));
}

TEST(JsonStreamFramer, RecoversAfterTimeoutAndMalformedDocument)
{
    JsonStreamFramer framer;
    framer.setPendingTimeoutMs(10);
    EXPECT_TRUE(framer.feed(QStringLiteral("{"), 0).isEmpty());
    const auto docs = framer.feed(QStringLiteral(R"({"broken":}{"good":1})"), 20'000'000);
    ASSERT_EQ(docs.size(), 1);
    EXPECT_EQ(docs.first().object().value(QStringLiteral("good")).toInt(), 1);
    EXPECT_EQ(framer.counters().abandoned, 1u);
    EXPECT_EQ(framer.counters().malformed, 1u);
}

TEST(JsonTreePanel, ParsesConsecutiveDocumentsWithoutLineSeparators)
{
    Fixture fixture;
    TerminalLine first = incoming(QStringLiteral(R"({"a":1}{"b":2}{"c":)"));
    first.raw = first.text.toUtf8();
    TerminalLine second = incoming(QStringLiteral("3}"));
    second.raw = second.text.toUtf8();
    fixture.host.appendTerminalLine(first);
    fixture.host.appendTerminalLine(second);
    const auto *model = fixture.plugin.findChild<JsonTreeModel *>();
    ASSERT_NE(model, nullptr);
    EXPECT_EQ(model->documents(), 3);
}

TEST(JsonTreePanel, PauseDiscardsPartialDocumentsFromEverySource)
{
    Fixture fixture;
    TerminalLine first = incoming(QStringLiteral(R"({"unfinished":)"));
    first.raw = first.text.toUtf8();
    first.source = 1;
    fixture.host.appendTerminalLine(first);
    auto *pause = fixture.panel->findChildren<QToolButton *>().value(0);
    ASSERT_NE(pause, nullptr);
    pause->click();
    pause->click();
    TerminalLine next = incoming(QStringLiteral(R"({"complete":42})"));
    next.raw = next.text.toUtf8();
    next.source = 1;
    fixture.host.appendTerminalLine(next);
    settle();
    EXPECT_EQ(fixture.tree()->findItems(QStringLiteral("complete"), Qt::MatchExactly).size(), 1);
}

TEST(JsonStreamFramer, AbandonsOversizedOrOverlongDocumentsAndResumes)
{
    JsonStreamFramer framer;
    framer.setMaxPendingLines(2);
    EXPECT_TRUE(framer.feed(QStringLiteral("{\n\n\n"), 0).isEmpty());
    EXPECT_EQ(framer.counters().abandoned, 1u);
    const QString large = QStringLiteral("{\"x\":\"")
                          + QString(JsonFramer::kMaxPendingBytes, u'x');
    EXPECT_TRUE(framer.feed(large, 1).isEmpty());
    EXPECT_EQ(framer.counters().abandoned, 2u);
    const auto docs = framer.feed(QStringLiteral(R"({"ok":true})"), 2);
    ASSERT_EQ(docs.size(), 1);
    EXPECT_TRUE(docs.first().object().value(QStringLiteral("ok")).toBool());
}
