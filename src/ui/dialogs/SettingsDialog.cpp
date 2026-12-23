/**
 * \file SettingsDialog.cpp
 * \brief Реализация spotty::SettingsDialog.
 */
#include "SettingsDialog.h"

#include "../PanelPluginRegistry.h"

#include <spotty/api/IInterfacePlugin.h>
#include "../SchemaForm.h"

#include "InterfaceSettingsPanel.h"
#include "theme/ThemeManager.h"

#include <spotty/data/DataCodec.h>
#include <UpdateChecker.h>
#include <terminal/Packetizer.h>

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QTreeWidget>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace spotty {

namespace {

/// \brief Размер квадратика цвета в палитре, px.
constexpr int kSwatchSize = 24;

/**
 * \brief Учитывает вертикальные поля навигации и при расчёте строк, и при выделении.
 *
 * Размер, вычисленный списком до применения QSS, может остаться закэшированным без
 * отступов. Выделение тогда рисуется выше строки и перекрывает соседние разделы.
 */
class SettingsCategoryDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        const ThemeMetrics &metrics = ThemeManager::metrics();
        const int contentHeight = qMax(option.fontMetrics.height(), metrics.controlHeight);
        size.setHeight(qMax(size.height(), contentHeight + 2 * metrics.padV));
        return size;
    }
};

constexpr DataCodec::Format kFormats[] = {
    DataCodec::Format::Text,
    DataCodec::Format::Hex,
    DataCodec::Format::Base64,
};

constexpr DataCodec::Termination kTerminations[] = {
    DataCodec::Termination::None,
    DataCodec::Termination::Lf,
    DataCodec::Termination::Cr,
    DataCodec::Termination::CrLf,
    DataCodec::Termination::Nul,
};

/// \brief Подписи базовых цветов ANSI в порядке номеров 0..15.
const char *const kAnsiColorNames[16] = {
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Black"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Red"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Green"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Yellow"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Blue"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Magenta"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Cyan"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "White"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Bright black"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Bright red"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Bright green"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Bright yellow"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Bright blue"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Bright magenta"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Bright cyan"),
    QT_TRANSLATE_NOOP("spotty::SettingsDialog", "Bright white"),
};

/**
 * \struct PluginRow
 * \brief Строка раздела «Plugins»: плагин и состояние его флажка.
 */
struct PluginRow
{
    QString id;
    QString name;
    bool enabled = true;
};

/**
 * \brief Упорядочить строки по идентификатору.
 *
 * Порядок загрузки для показа не годится: он зависит от обхода каталогов, а выключенные
 * идут отдельным списком и оказались бы все в конце. Тогда включение плагина переставляло
 * бы строку через полсписка, и найти её глазами после перезапуска было бы негде.
 */
void sortPluginRows(QList<PluginRow> &rows)
{
    std::sort(rows.begin(), rows.end(),
              [](const PluginRow &lhs, const PluginRow &rhs) { return lhs.id < rhs.id; });
}

/// \brief Закрасить кнопку выбранным цветом.
void paintSwatch(QToolButton *button, const QColor &color)
{
    button->setStyleSheet(QStringLiteral("QToolButton { background: %1; border: 1px solid "
                                         "palette(mid); border-radius: 3px; }")
                              .arg(color.name(QColor::HexRgb)));
    button->setProperty("spottyColor", color.name(QColor::HexRgb));
}

} // namespace

QList<ShortcutAction> SettingsDialog::builtinShortcutActions()
{
    // Идентификаторы попадают в файл настроек, поэтому не переводятся и не меняются.
    //
    // Поиска и записи журнала здесь больше нет: они принадлежат панелям, а те объявляют
    // свои сочетания сами. Держать их и тут значило бы иметь два места, где задаётся одно
    // и то же, — и первое же расхождение осталось бы незамеченным.
    return {
        {QStringLiteral("interface.toggle"), tr("Open / close interface"),
         QStringLiteral("Ctrl+O")},
        {QStringLiteral("terminal.clear"), tr("Clear terminal"), QStringLiteral("Ctrl+L")},
        {QStringLiteral("terminal.hex"), tr("Toggle hexadecimal dump"),
         QStringLiteral("Ctrl+H")},
        {QStringLiteral("terminal.timestamps"), tr("Toggle timestamps"),
         QStringLiteral("Ctrl+T")},
        {QStringLiteral("send.focus"), tr("Focus send bar"), QStringLiteral("Ctrl+E")},
        {QStringLiteral("view.sidePanel"), tr("Show / hide the side panel"),
         QStringLiteral("Ctrl+B")},
    };
}

SettingsDialog::SettingsDialog(const AppSettings &settings, const QStringList &ansiPalette,
                               InterfaceRegistry *registry, PluginManager *plugins,
                               PanelPluginRegistry *panels,
                               const QHash<QString, QVariantMap> &pluginValues,
                               const QList<ShortcutAction> &shortcutActions, QWidget *parent)
    : QDialog(parent)
    , m_initial(settings)
    , m_pluginValues(pluginValues)
    , m_shortcutActions(shortcutActions.isEmpty() ? builtinShortcutActions() : shortcutActions)
{
    setWindowTitle(tr("Settings"));
    setModal(true);
    resize(780, 560);

    m_categories = new QListWidget(this);
    // Список разделов оформляется отдельно от прочих списков (правило #settingsCategories
    // в QSS): это навигация, а не редактируемые данные, и выглядеть она должна как
    // боковое меню, а не как таблица.
    m_categories->setObjectName(QStringLiteral("settingsCategories"));
    m_categories->setItemDelegate(new SettingsCategoryDelegate(m_categories));
    m_categories->setUniformItemSizes(true);
    m_categories->setSpacing(1);
    m_categories->setMinimumWidth(220);
    m_categories->setMaximumWidth(240);
    // Названия разделов не переносятся, и самое длинное из них при переводе легко
    // перерастает ширину списка. Полоса прокрутки под ним ничего не даёт — прокручивать
    // приходится, чтобы дочитать название, — а место в списке занимает.
    m_categories->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_categories->setTextElideMode(Qt::ElideRight);
    // Список разделов больше не литерал: часть их приносят плагины, и число разделов
    // становится известно только здесь.
    QStringList titles{tr("General"), tr("Terminal"), tr("Send"), tr("Data")};

    m_pages = new QStackedWidget(this);
    m_pages->addWidget(buildGeneralPage());
    m_pages->addWidget(buildTerminalPage());
    m_pages->addWidget(buildSendPage());
    m_pages->addWidget(buildDataPage());

    // Разделы плагинов идут между настройками программы и «Интерфейсами»: это тоже
    // настройки того, что показывает окно, а не устройств.
    buildPluginPages(panels, titles);

    titles << tr("Interfaces") << tr("Plugins") << tr("Shortcuts");
    m_pages->addWidget(buildInterfacesPage(registry, plugins));
    m_pages->addWidget(buildPluginsPage(plugins, panels));
    m_pages->addWidget(buildShortcutsPage());

    if (m_interfacePanel) {
        m_interfacePanel->setDisabledPlugins(m_initial.disabledPlugins);
        connect(m_interfacePanel, &InterfaceSettingsPanel::pluginDisableRequested,
                this, [this](const QString &pluginId) {
                    for (const auto &[id, item] : std::as_const(m_pluginItems)) {
                        if (id == pluginId)
                            item->setCheckState(0, Qt::Unchecked);
                    }
                });
    }

    m_categories->addItems(titles);

    connect(m_categories, &QListWidget::currentRowChanged,
            m_pages, &QStackedWidget::setCurrentIndex);
    m_categories->setCurrentRow(0);

    // Палитру заполняем действующими цветами: пользователь должен видеть, от чего
    // отталкивается, даже если своих цветов ещё не задавал.
    const QStringList palette = m_initial.ansiPalette.size() == 16 ? m_initial.ansiPalette
                                                                  : ansiPalette;
    for (int i = 0; i < m_paletteButtons.size() && i < palette.size(); ++i)
        paintSwatch(m_paletteButtons.at(i), QColor(palette.at(i)));
    m_paletteCustomized = m_initial.ansiPalette.size() == 16;

    auto *content = new QHBoxLayout;
    content->addWidget(m_categories);
    content->addWidget(m_pages, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(content, 1);
    layout->addWidget(buttons);

    updateEnabledState();
}

QWidget *SettingsDialog::buildGeneralPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    auto *form = new QFormLayout;

    m_language = new QComboBox(page);
    m_language->addItem(tr("System"), QStringLiteral("system"));
    m_language->addItem(QStringLiteral("English"), QStringLiteral("en"));
    m_language->addItem(QStringLiteral("Русский"), QStringLiteral("ru"));
    m_language->setCurrentIndex(qMax(0, m_language->findData(m_initial.language)));
    form->addRow(tr("Language"), m_language);

    auto *languageHint = new QLabel(tr("Takes effect after restarting Spotty."), page);
    languageHint->setObjectName(QStringLiteral("hintLabel"));
    form->addRow(QString(), languageHint);

    m_theme = new QComboBox(page);
    m_theme->addItem(tr("Dark"), QStringLiteral("dark"));
    m_theme->addItem(tr("Light"), QStringLiteral("light"));
    m_theme->setCurrentIndex(qMax(0, m_theme->findData(m_initial.theme)));
    form->addRow(tr("Theme"), m_theme);

    layout->addLayout(form);

    m_autoOpen = new QCheckBox(tr("Open the remembered interface on startup"), page);
    m_autoOpen->setChecked(m_initial.autoOpenLastInterface);
    m_autoOpen->setToolTip(tr("Opening a port asserts DTR, which resets many boards, and "
                              "takes the port away from any other program using it."));
    layout->addWidget(m_autoOpen);

    m_singleInstance = new QCheckBox(tr("Only one running copy of Spotty"), page);
    m_singleInstance->setChecked(m_initial.singleInstance);
    m_singleInstance->setToolTip(tr("Starting Spotty again raises the existing window "
                                    "instead of opening a second one."));
    layout->addWidget(m_singleInstance);

    // Флажок правит копию настроек, как и все остальные, а «Check now» от него не зависит:
    // отключённая автоматическая проверка не мешает проверить вручную, когда захотелось.
    auto *updatesBox = new QGroupBox(tr("Updates"), page);
    auto *updatesLayout = new QVBoxLayout(updatesBox);

    m_checkForUpdates = new QCheckBox(tr("Check for updates on startup"), updatesBox);
    m_checkForUpdates->setChecked(m_initial.checkForUpdates);
    m_checkForUpdates->setToolTip(tr("Checks GitHub for updates when Spotty starts."));
    updatesLayout->addWidget(m_checkForUpdates);

    auto *checkRow = new QHBoxLayout;
    m_checkNow = new QPushButton(tr("Check now"), updatesBox);
    m_updateStatus = new QLabel(updatesBox);
    m_updateStatus->setObjectName(QStringLiteral("hintLabel"));
    m_updateStatus->setWordWrap(true);
    m_updateStatus->setTextFormat(Qt::RichText);
    m_updateStatus->setOpenExternalLinks(false);
    checkRow->addWidget(m_checkNow);
    checkRow->addWidget(m_updateStatus, 1);
    updatesLayout->addLayout(checkRow);

    connect(m_checkNow, &QPushButton::clicked, this, &SettingsDialog::checkForUpdatesNow);
    layout->addWidget(updatesBox);

    layout->addStretch(1);

    // Внизу страницы и в собственной рамке: действие необратимо и не должно попасться под
    // руку рядом с обычными переключателями.
    auto *resetBox = new QGroupBox(tr("Reset"), page);
    auto *resetLayout = new QVBoxLayout(resetBox);

    auto *resetHint = new QLabel(
        tr("Erases all settings, remembered interfaces and the send history. Cannot be undone."),
        resetBox);
    resetHint->setObjectName(QStringLiteral("hintLabel"));
    resetHint->setWordWrap(true);
    resetLayout->addWidget(resetHint);

    auto *resetButton = new QPushButton(tr("Reset everything to defaults…"), resetBox);
    connect(resetButton, &QPushButton::clicked, this, [this] {
        const auto answer = QMessageBox::warning(
            this, tr("Reset to defaults"),
            tr("This erases all settings, remembered interfaces and the send history, and "
               "cannot be undone.\n\nContinue?"),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
        if (answer != QMessageBox::Yes)
            return;

        // Сброс применяется немедленно, в обход обычной модели «правим копию, отдаём по
        // Ok»: интерфейсы и история не принадлежат диалогу, откатить их из Cancel всё равно
        // нечем, а после подтверждения в этом окне уже нечего редактировать.
        Q_EMIT resetToDefaultsRequested();
        reject();
    });
    resetLayout->addWidget(resetButton);

    layout->addWidget(resetBox);
    return page;
}

void SettingsDialog::checkForUpdatesNow()
{
    if (!m_updateChecker) {
        m_updateChecker = new UpdateChecker(this);
        connect(m_updateChecker, &UpdateChecker::updateAvailable, this,
                [this](const ReleaseInfo &release) {
                    m_checkNow->setEnabled(true);
                    disconnect(m_updateStatus, &QLabel::linkActivated, this, nullptr);
                    connect(m_updateStatus, &QLabel::linkActivated, this,
                            [this, release](const QString &link) {
                                if (link == QLatin1String("update"))
                                    Q_EMIT updateInstallRequested(release);
                                else {
                                    QMessageBox notes(QMessageBox::Information, tr("What's new"),
                                        release.notes.isEmpty() ? tr("No release notes available.")
                                                                : release.notes,
                                        QMessageBox::Close, this);
                                    notes.setTextFormat(Qt::PlainText);
                                    notes.exec();
                                }
                            });
                    m_updateStatus->setText(
                        tr("Version %1 is available. <a href=\"update\">Update and restart</a> · "
                           "<a href=\"notes\">What's new</a>")
                            .arg(release.version.toHtmlEscaped()));
                });
        connect(m_updateChecker, &UpdateChecker::upToDate, this, [this](const QString &) {
            m_checkNow->setEnabled(true);
            m_updateStatus->setText(tr("You have the latest version (%1).")
                                        .arg(QLatin1String(SPOTTY_VERSION)));
        });
        connect(m_updateChecker, &UpdateChecker::failed, this, [this](const QString &message) {
            m_checkNow->setEnabled(true);
            m_updateStatus->setText(tr("Could not check for updates: %1").arg(message.toHtmlEscaped()));
        });
    }

    m_checkNow->setEnabled(false);
    m_updateStatus->setText(tr("Checking…"));
    m_updateChecker->check(QLatin1String(SPOTTY_VERSION));
}

QWidget *SettingsDialog::buildTerminalPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    auto *form = new QFormLayout;

    m_fontFamily = new QFontComboBox(page);
    // Только моноширинные: пропорциональный шрифт ломает и колонки HEX-дампа, и
    // выравнивание вывода устройства.
    m_fontFamily->setFontFilters(QFontComboBox::MonospacedFonts);
    if (!m_initial.fontFamily.isEmpty())
        m_fontFamily->setCurrentFont(QFont(m_initial.fontFamily));
    form->addRow(tr("Font"), m_fontFamily);

    m_fontSize = new QSpinBox(page);
    m_fontSize->setRange(6, 32);
    m_fontSize->setValue(m_initial.fontSize > 0 ? m_initial.fontSize : 12);
    form->addRow(tr("Font size"), m_fontSize);

    m_maxLines = new QSpinBox(page);
    m_maxLines->setRange(100, 1'000'000);
    m_maxLines->setSingleStep(1000);
    m_maxLines->setValue(m_initial.maxLines);
    m_maxLines->setSuffix(tr(" lines"));
    form->addRow(tr("Buffer size"), m_maxLines);

    m_encoding = new QComboBox(page);
    m_encoding->addItem(QStringLiteral("UTF-8"), QStringLiteral("utf-8"));
    m_encoding->addItem(QStringLiteral("Latin-1"), QStringLiteral("latin1"));
    m_encoding->setCurrentIndex(qMax(0, m_encoding->findData(m_initial.encoding)));
    form->addRow(tr("Received text encoding"), m_encoding);

    m_hexBytesPerRow = new QSpinBox(page);
    m_hexBytesPerRow->setRange(1, 64);
    m_hexBytesPerRow->setValue(m_initial.hexBytesPerRow);
    form->addRow(tr("Bytes per hex row"), m_hexBytesPerRow);

    m_timestampFormat = new QLineEdit(m_initial.timestampFormat, page);
    m_timestampFormat->setToolTip(tr("Qt date/time format, for example HH:mm:ss.zzz"));
    form->addRow(tr("Timestamp format"), m_timestampFormat);

    layout->addLayout(form);

    m_showTimestamps = new QCheckBox(tr("Show timestamps"), page);
    m_showTimestamps->setChecked(m_initial.showTimestamps);

    m_relativeTimestamps = new QCheckBox(tr("Show time relative to the previous line"), page);
    m_relativeTimestamps->setChecked(m_initial.relativeTimestamps);

    m_showDirection = new QCheckBox(tr("Show transmit and receive marks"), page);
    m_showDirection->setChecked(m_initial.showDirection);

    m_localEcho = new QCheckBox(tr("Echo sent data into the terminal"), page);
    m_localEcho->setChecked(m_initial.localEcho);

    layout->addWidget(m_showTimestamps);
    layout->addWidget(m_relativeTimestamps);
    layout->addWidget(m_showDirection);
    layout->addWidget(m_localEcho);

    // Разделитель телеметрии. Сам фильтр включается кнопкой в панели терминала — её же
    // контекстное меню теперь даёт пресеты разделителя без похода сюда, — а здесь его
    // подбирают один раз под прошивку или вводят символ, которого нет среди пресетов.
    // Пояснение — всплывающей подсказкой на самом поле, как у соседнего формата метки
    // времени (m_timestampFormat) чуть выше: оба поля принимают компактную запись, которую
    // не разжуёшь без примера, а отдельная строка подписи под однобуквенным полем занимала
    // непропорционально много места ради текста, нужного один раз.
    auto *csvForm = new QFormLayout;
    m_csvSeparator = new QLineEdit(m_initial.csvSeparator, page);
    m_csvSeparator->setMaxLength(1);
    m_csvSeparator->setFixedWidth(48);
    m_csvSeparator->setToolTip(
        tr("Lines made only of numbers separated by this character can be hidden from the "
           "terminal — right-click the toolbar button for quick presets. Hidden lines still "
           "reach the chart, the search and the log."));
    csvForm->addRow(tr("Telemetry delimiter"), m_csvSeparator);
    layout->addLayout(csvForm);

    connect(m_showTimestamps, &QCheckBox::toggled, this, &SettingsDialog::updateEnabledState);
    connect(m_relativeTimestamps, &QCheckBox::toggled, this,
            &SettingsDialog::updateEnabledState);

    // --- Палитра ANSI ----------------------------------------------------------------

    auto *paletteBox = new QGroupBox(tr("ANSI colours"), page);
    auto *paletteLayout = new QVBoxLayout(paletteBox);

    auto *swatchRow = new QHBoxLayout;
    // Тот же шаг, что и у остальных рядов с кнопками-значками в приложении — единый
    // ThemeMetrics::gap, а не свой отдельный номер (см. InterfaceBar.cpp), и без
    // разделителя между восьмёрками: тот же зазор, что и везде в ряду.
    swatchRow->setSpacing(ThemeManager::metrics().gap);
    for (int i = 0; i < 16; ++i) {
        auto *button = new QToolButton(paletteBox);
        button->setFixedSize(kSwatchSize, kSwatchSize);
        button->setToolTip(tr(kAnsiColorNames[i]));
        connect(button, &QToolButton::clicked, this, [this, button] {
            const QColor current(button->property("spottyColor").toString());
            const QColor chosen = QColorDialog::getColor(current, this, tr("ANSI colour"));
            if (!chosen.isValid())
                return;
            paintSwatch(button, chosen);
            m_paletteCustomized = true;
        });
        m_paletteButtons.append(button);
        swatchRow->addWidget(button);
    }
    swatchRow->addStretch(1);
    paletteLayout->addLayout(swatchRow);

    m_resetPalette = new QToolButton(paletteBox);
    m_resetPalette->setText(tr("Reset to theme colours"));
    m_resetPalette->setToolTip(tr("Colours will follow the theme again."));
    connect(m_resetPalette, &QToolButton::clicked, this, [this] {
        m_paletteCustomized = false;
        // Кнопки не перекрашиваем: они показывают, что было, а сброс проявится после
        // подтверждения. Иначе пришлось бы держать здесь копию цветов темы.
        m_resetPalette->setEnabled(false);
    });
    paletteLayout->addWidget(m_resetPalette, 0, Qt::AlignLeft);

    layout->addWidget(paletteBox);
    layout->addStretch(1);
    return page;
}

QWidget *SettingsDialog::buildSendPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    auto *form = new QFormLayout;

    m_sendFormat = new QComboBox(page);
    for (const DataCodec::Format format : kFormats)
        m_sendFormat->addItem(DataCodec::formatName(format), int(format));
    m_sendFormat->setCurrentIndex(qMax(0, m_sendFormat->findData(m_initial.sendFormat)));
    form->addRow(tr("Default format"), m_sendFormat);

    m_sendTermination = new QComboBox(page);
    for (const DataCodec::Termination termination : kTerminations)
        m_sendTermination->addItem(DataCodec::terminationName(termination), int(termination));
    m_sendTermination->setCurrentIndex(
        qMax(0, m_sendTermination->findData(m_initial.sendTermination)));
    form->addRow(tr("Default termination"), m_sendTermination);

    m_historySize = new QSpinBox(page);
    m_historySize->setRange(10, 10000);
    m_historySize->setValue(m_initial.historySize);
    m_historySize->setSuffix(tr(" entries"));
    form->addRow(tr("History size"), m_historySize);

    layout->addLayout(form);

    auto *hint = new QLabel(tr("History is kept in a plain text file next to the "
                               "configuration and survives restarts."),
                            page);
    hint->setObjectName(QStringLiteral("hintLabel"));
    hint->setWordWrap(true);
    layout->addWidget(hint);

    layout->addStretch(1);
    return page;
}

void SettingsDialog::buildPluginPages(PanelPluginRegistry *panels, QStringList &titles)
{
    if (!panels)
        return;

    for (IPanelPlugin *plugin : panels->plugins()) {
        const SettingsSchema schema = plugin->settingsSchema();
        if (schema.isEmpty())
            continue;

        auto *scroll = new QScrollArea(this);
        scroll->setObjectName(QStringLiteral("schemaScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->viewport()->setAutoFillBackground(false);

        auto *page = new QWidget(scroll);
        page->setAutoFillBackground(false);
        auto *layout = new QVBoxLayout(page);

        auto *form = new SchemaForm(schema, m_pluginValues.value(plugin->pluginId()), page);
        layout->addWidget(form);
        layout->addStretch(1);

        m_pluginForms.insert(plugin->pluginId(), form);
        scroll->setWidget(page);
        m_pages->addWidget(scroll);
        titles << plugin->displayName();
    }
}

QHash<QString, QVariantMap> SettingsDialog::pluginSettings() const
{
    QHash<QString, QVariantMap> result;
    for (auto it = m_pluginForms.cbegin(); it != m_pluginForms.cend(); ++it)
        result.insert(it.key(), it.value()->values());
    return result;
}

QWidget *SettingsDialog::buildDataPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    auto *form = new QFormLayout;

    m_packetizerMode = new QComboBox(page);
    m_packetizerMode->addItem(tr("Stream (split on line breaks)"),
                              int(Packetizer::Mode::Stream));
    m_packetizerMode->addItem(tr("Inter-byte timeout"),
                              int(Packetizer::Mode::InterByteTimeout));
    m_packetizerMode->addItem(tr("Delimiter"), int(Packetizer::Mode::Delimiter));
    m_packetizerMode->addItem(tr("Fixed length"), int(Packetizer::Mode::FixedLength));
    m_packetizerMode->setCurrentIndex(
        qMax(0, m_packetizerMode->findData(m_initial.packetizerMode)));
    form->addRow(tr("Split incoming data by"), m_packetizerMode);

    m_packetizerTimeout = new QSpinBox(page);
    m_packetizerTimeout->setRange(1, 10000);
    m_packetizerTimeout->setValue(m_initial.packetizerTimeoutMs);
    m_packetizerTimeout->setSuffix(tr(" ms"));
    form->addRow(tr("Gap"), m_packetizerTimeout);

    m_packetizerDelimiter = new QLineEdit(m_initial.packetizerDelimiterHex, page);
    m_packetizerDelimiter->setToolTip(tr("Hexadecimal, for example 0A or 0D0A"));
    form->addRow(tr("Delimiter"), m_packetizerDelimiter);

    m_packetizerLength = new QSpinBox(page);
    m_packetizerLength->setRange(1, 65536);
    m_packetizerLength->setValue(m_initial.packetizerFixedLength);
    m_packetizerLength->setSuffix(tr(" bytes"));
    form->addRow(tr("Maximum line length"), m_packetizerLength);

    layout->addLayout(form);

    auto *hint = new QLabel(
        tr("Line breaks always end a line. The selected rule adds an earlier boundary: "
           "a delimiter, an inter-byte gap, or a maximum number of bytes."),
        page);
    hint->setObjectName(QStringLiteral("hintLabel"));
    hint->setWordWrap(true);
    layout->addWidget(hint);

    connect(m_packetizerMode, &QComboBox::currentIndexChanged, this,
            &SettingsDialog::updateEnabledState);

    layout->addStretch(1);
    return page;
}

QWidget *SettingsDialog::buildInterfacesPage(InterfaceRegistry *registry, PluginManager *plugins)
{
    // Тот же widget, что открывает кнопка настроек рядом с выбором интерфейса — раздел
    // здесь не переизобретает его, а лишь даёт второй вход в то же самое.
    m_interfacePanel = new InterfaceSettingsPanel(registry, plugins, this);
    return m_interfacePanel;
}

QWidget *SettingsDialog::buildPluginsPage(PluginManager *plugins, PanelPluginRegistry *panels)
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);

    auto *tree = new QTreeWidget(page);
    tree->setColumnCount(2);
    tree->setHeaderLabels({tr("Plugin"), tr("Details")});
    tree->setRootIsDecorated(true);
    tree->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);

    const auto addGroup = [tree](const QString &title) {
        auto *group = new QTreeWidgetItem(tree, {title, QString()});
        group->setExpanded(true);
        group->setFirstColumnSpanned(true);
        return group;
    };

    // Флажок стоит только на строке плагина. Панель отдельно от него не включается: её код
    // лежит в том же модуле, и «выключить одну панель из трёх» значило бы попросить плагин
    // не объявлять её — такого в API нет и заводить его незачем.
    const auto addPluginItem = [this](QTreeWidgetItem *group, const PluginRow &row) {
        auto *item = new QTreeWidgetItem(group, {row.id, row.name});
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(0, m_initial.disabledPlugins.contains(row.id)
                                  ? Qt::Unchecked : Qt::Checked);
        m_pluginItems.append({row.id, item});
        return item;
    };

    QTreeWidgetItem *interfaces = addGroup(tr("Interfaces"));
    if (plugins) {
        QList<PluginRow> rows;
        for (IInterfacePlugin *plugin : plugins->plugins())
            rows.append({plugin->pluginId(), plugin->displayName(), true});
        for (IInterfacePlugin *plugin : plugins->disabledInterfacePlugins())
            rows.append({plugin->pluginId(), plugin->displayName(), false});
        sortPluginRows(rows);

        for (const PluginRow &row : std::as_const(rows))
            addPluginItem(interfaces, row);
    }

    QTreeWidgetItem *panelGroup = addGroup(tr("Panels and data"));
    if (panels) {
        QList<PluginRow> rows;
        for (IPanelPlugin *plugin : panels->plugins())
            rows.append({plugin->pluginId(), plugin->displayName(), true});
        for (IPanelPlugin *plugin : panels->disabledPanelPlugins())
            rows.append({plugin->pluginId(), plugin->displayName(), false});
        sortPluginRows(rows);

        for (const PluginRow &row : std::as_const(rows)) {
            QTreeWidgetItem *item = addPluginItem(panelGroup, row);
            // У выключенного панелей нет и быть не может: реестр не разбирал его описания,
            // и показывать пришлось бы то, чего в программе не существует.
            if (!row.enabled)
                continue;

            for (const PanelPluginRegistry::PanelEntry &entry : panels->panels()) {
                if (entry.plugin && entry.plugin->pluginId() == row.id)
                    new QTreeWidgetItem(item, {entry.descriptor.id, entry.descriptor.title});
            }
            item->setExpanded(true);
        }
    }

    // Отвергнутые собираются из обоих реестров: у каждого свои причины отказа, и
    // пользователю всё равно, кто именно не принял файл.
    QList<PluginManager::LoadFailure> failures;
    if (plugins)
        failures += plugins->failures();
    if (panels)
        failures += panels->failures();

    if (!failures.isEmpty()) {
        QTreeWidgetItem *rejected = addGroup(tr("Rejected"));
        for (const PluginManager::LoadFailure &failure : failures) {
            auto *item = new QTreeWidgetItem(rejected, {failure.path, failure.reason});
            item->setToolTip(0, failure.path);
            item->setToolTip(1, failure.reason);
        }
    }

    // Подписка ставится после наполнения: setCheckState() у каждой строки поднял бы тот же
    // сигнал, и обработчик отработал бы столько раз, сколько в дереве плагинов.
    connect(tree, &QTreeWidget::itemChanged, this,
            [this, tree](QTreeWidgetItem *changed, int column) {
                if (column != 0)
                    return;
                syncPluginRows(tree, changed);
            });

    layout->addWidget(tree, 1);

    auto *hint = new QLabel(tr("Clearing a checkbox keeps the plugin out of the next start: a "
                               "disabled interface plugin offers no devices, a disabled panel "
                               "plugin builds no panels. Takes effect after restarting Spotty."),
                            page);
    hint->setObjectName(QStringLiteral("hintLabel"));
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto *dirsTitle = new QLabel(tr("Searched directories"), page);
    dirsTitle->setObjectName(QStringLiteral("hintLabel"));
    layout->addWidget(dirsTitle);

    auto *dirs = new QLabel(page);
    dirs->setObjectName(QStringLiteral("hintLabel"));
    dirs->setWordWrap(true);
    dirs->setTextInteractionFlags(Qt::TextSelectableByMouse);
    const QStringList searched = plugins ? plugins->searchedDirectories() : QStringList{};
    dirs->setText(searched.isEmpty() ? tr("None — plugins are built into the executable.")
                                     : searched.join(u'\n'));
    layout->addWidget(dirs);

    return page;
}

void SettingsDialog::syncPluginRows(QTreeWidget *tree, QTreeWidgetItem *changed)
{
    // Один объект вправе играть обе роли, и тогда он стоит и в «Interfaces», и в «Panels
    // and data». Флажок у него при этом один: список выключенных хранит идентификаторы, а
    // не роли, — значит строки-двойники обязаны показывать одно и то же состояние.
    QString id;
    for (const auto &[rowId, item] : std::as_const(m_pluginItems)) {
        if (item == changed) {
            id = rowId;
            break;
        }
    }
    if (id.isEmpty())
        return;

    // Правка из обработчика собственного сигнала: без глушителя setCheckState() позвал бы
    // этот же обработчик заново, уже для строки-двойника.
    const QSignalBlocker blocker(tree);
    for (const auto &[rowId, item] : std::as_const(m_pluginItems)) {
        if (rowId == id && item != changed)
            item->setCheckState(0, changed->checkState(0));
    }
    if (m_interfacePanel)
        m_interfacePanel->setDisabledPlugins(disabledPluginIds());
}

QStringList SettingsDialog::disabledPluginIds() const
{
    QStringList ids = m_initial.disabledPlugins;

    for (const auto &[id, item] : m_pluginItems) {
        if (item->checkState(0) == Qt::Checked)
            ids.removeAll(id);
        else if (!ids.contains(id))
            ids.append(id);
    }
    return ids;
}

QWidget *SettingsDialog::buildShortcutsPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    auto *form = new QFormLayout;

    for (const ShortcutAction &action : m_shortcutActions) {
        auto *editor = new QKeySequenceEdit(page);
        const QString stored = m_initial.shortcuts.value(action.id, action.defaultSequence);
        editor->setKeySequence(QKeySequence(stored));
        form->addRow(action.title, editor);
        m_shortcutEditors.insert(action.id, editor);
    }

    layout->addLayout(form);

    auto *hint = new QLabel(tr("Macro shortcuts are assigned in the Macros panel, on each "
                               "macro."),
                            page);
    hint->setObjectName(QStringLiteral("hintLabel"));
    hint->setWordWrap(true);
    layout->addWidget(hint);

    layout->addStretch(1);
    return page;
}

void SettingsDialog::updateEnabledState()
{
    // Формат метки времени не нужен ни при выключенных метках, ни в относительном режиме:
    // там формат фиксирован.
    m_timestampFormat->setEnabled(m_showTimestamps->isChecked()
                                  && !m_relativeTimestamps->isChecked());
    m_relativeTimestamps->setEnabled(m_showTimestamps->isChecked());

    const auto mode = Packetizer::Mode(m_packetizerMode->currentData().toInt());
    m_packetizerTimeout->setEnabled(mode == Packetizer::Mode::InterByteTimeout);
    m_packetizerDelimiter->setEnabled(mode == Packetizer::Mode::Delimiter);
    m_packetizerLength->setEnabled(mode == Packetizer::Mode::FixedLength);
}

void SettingsDialog::done(int result)
{
    // Та же уборка, что у отдельного диалога настроек интерфейса: панель одна и та же.
    if (m_interfacePanel)
        m_interfacePanel->discardUnconfigured();
    QDialog::done(result);
}

AppSettings SettingsDialog::settings() const
{
    AppSettings result = m_initial;

    result.language = m_language->currentData().toString();
    result.theme = m_theme->currentData().toString();
    result.autoOpenLastInterface = m_autoOpen->isChecked();
    result.singleInstance = m_singleInstance->isChecked();
    result.checkForUpdates = m_checkForUpdates->isChecked();

    result.fontFamily = m_fontFamily->currentFont().family();
    result.fontSize = m_fontSize->value();
    result.maxLines = m_maxLines->value();
    result.showTimestamps = m_showTimestamps->isChecked();
    result.relativeTimestamps = m_relativeTimestamps->isChecked();
    result.timestampFormat = m_timestampFormat->text();
    result.showDirection = m_showDirection->isChecked();
    result.localEcho = m_localEcho->isChecked();
    // Пустое поле означает «оставить как было»: разделителя «ничего» не существует, а
    // сохранить пустую строку значило бы сломать распознавание до следующей правки.
    result.csvSeparator =
        m_csvSeparator->text().isEmpty() ? m_initial.csvSeparator : m_csvSeparator->text();
    result.hexBytesPerRow = m_hexBytesPerRow->value();
    result.encoding = m_encoding->currentData().toString();

    if (m_paletteCustomized) {
        QStringList palette;
        palette.reserve(m_paletteButtons.size());
        for (QToolButton *button : m_paletteButtons)
            palette.append(button->property("spottyColor").toString());
        result.ansiPalette = palette;
    } else {
        // Пустой список означает «следовать теме», а не «чёрная палитра».
        result.ansiPalette.clear();
    }

    result.sendFormat = m_sendFormat->currentData().toInt();
    result.sendTermination = m_sendTermination->currentData().toInt();
    result.historySize = m_historySize->value();


    result.packetizerMode = m_packetizerMode->currentData().toInt();
    result.packetizerTimeoutMs = m_packetizerTimeout->value();
    result.packetizerDelimiterHex = m_packetizerDelimiter->text();
    result.packetizerFixedLength = m_packetizerLength->value();

    result.disabledPlugins = disabledPluginIds();

    result.shortcuts.clear();
    for (const ShortcutAction &action : m_shortcutActions) {
        QKeySequenceEdit *editor = m_shortcutEditors.value(action.id);
        if (!editor)
            continue;
        const QString sequence = editor->keySequence().toString(QKeySequence::PortableText);
        // Совпадающее с умолчанием не сохраняем: иначе смена умолчания в новой версии
        // не дошла бы до тех, кто ничего не менял.
        if (sequence != action.defaultSequence)
            result.shortcuts.insert(action.id, sequence);
    }

    return result;
}

bool SettingsDialog::requiresRestart() const
{
    const AppSettings updated = settings();
    // Сравнение по составу, а не по порядку: список собирается обходом дерева, а прочитан
    // был из файла, и одни и те же плагины пришли бы в разном порядке. Иначе диалог просил
    // бы перезапуск после каждого «ОК».
    const QSet<QString> before(m_initial.disabledPlugins.cbegin(),
                               m_initial.disabledPlugins.cend());
    const QSet<QString> after(updated.disabledPlugins.cbegin(), updated.disabledPlugins.cend());

    return updated.language != m_initial.language
        || updated.singleInstance != m_initial.singleInstance
        || before != after;
}

} // namespace spotty
