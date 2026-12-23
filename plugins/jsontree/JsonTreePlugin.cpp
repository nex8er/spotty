/**
 * \file JsonTreePlugin.cpp
 * \brief Реализация spotty::JsonTreePlugin.
 */
#include "JsonTreePlugin.h"

#include "JsonTreePanel.h"
#include "JsonClock.h"

#include <spotty/data/JsonTreeModel.h>
#include <spotty/ui/MdiCodepoints.h>

namespace spotty {

namespace {

// Ключи настроек; должны совпадать со схемой в settingsSchema().
constexpr auto kKeyArrayKey = "arrayKey";
constexpr auto kKeyShowArrayElements = "showArrayElements";
constexpr auto kKeyMaxNodes = "maxNodes";
constexpr auto kKeyMaxDepth = "maxDepth";
constexpr auto kKeyMaxChildren = "maxChildren";
constexpr auto kKeyPendingLines = "maxPendingLines";
constexpr auto kKeyPendingTimeout = "pendingTimeoutMs";
constexpr auto kKeyStaleTimeout = "staleTimeoutMs";

} // namespace

JsonTreePlugin::JsonTreePlugin()
    : m_model(new JsonTreeModel(this))
{
}

JsonTreePlugin::~JsonTreePlugin() = default;

QList<PanelDescriptor> JsonTreePlugin::panels() const
{
    return {
        PanelDescriptor{
            .id = QStringLiteral("jsontree"),
            .title = tr("JSON"),
            .glyph = mdi::CodeJson,
            .placement = PanelPlacement::Rail,
            .order = 550,
        },
    };
}

QWidget *JsonTreePlugin::createPanel(const QString &panelId, IPanelHost *host, QWidget *parent)
{
    // Подписка ставится один раз, а не при каждом создании панели: хост один на плагин, и
    // повторный connect() удваивал бы разбор каждой строки.
    if (!m_host) {
        m_host = host;
        m_nextLine = host->nextLineNumber();
        applySettings();

        // Настройки читает плагин: модель живёт дольше панели и разбирает поток, даже пока
        // панель ни разу не открывали.
        connect(host, &IPanelHost::settingsReset, this, &JsonTreePlugin::applySettings);

        connect(host, &IPanelHost::terminalLinesAppended, this,
                [this](qint64, qint64) { processTerminalLines(); });
        connect(host, &IPanelHost::terminalLineFinalized, this,
                [this](qint64) { processTerminalLines(); });
        connect(host, &IPanelHost::terminalLineUpdated, this,
                [this](qint64) { processTerminalLines(); });
    }

    if (panelId != QLatin1String("jsontree"))
        return nullptr;

    auto *panel = new JsonTreePanel(host, m_model, &m_framers, parent);
    connect(panel, &JsonTreePanel::pauseChanged, this, [this](bool paused) {
        m_paused = paused;
        for (auto &framer : m_framers)
            framer.reset();
    });
    return panel;
}

void JsonTreePlugin::processTerminalLines()
{
    if (m_nextLine < m_host->firstLineNumber()) {
        m_nextLine = m_host->firstLineNumber();
        m_lineOffset = 0;
        for (auto &framer : m_framers)
            framer.reset();
    }
    const qint64 end = m_host->nextLineNumber();
    while (m_nextLine < end) {
        TerminalLine line;
        if (!m_host->line(m_nextLine, &line)) {
            ++m_nextLine;
            m_lineOffset = 0;
            continue;
        }
        if (line.direction == DataDirection::Rx && !m_paused) {
            auto it = m_framers.find(line.source);
            if (it == m_framers.end()) {
                it = m_framers.insert(line.source, JsonStreamFramer());
                it->setMaxPendingLines(m_maxPendingLines);
                it->setPendingTimeoutMs(m_pendingTimeoutMs);
            }
            // Визуальная граница может возникнуть внутри JSON, например при ограничении
            // длины строки или смене источника. Перенос добавляем только если он был в
            // самом потоке; пустой raw оставлен для хостов, отдающих готовые строки.
            QString fragment = line.text.mid(m_lineOffset);
            if (line.complete && (line.raw.isEmpty() || line.raw.endsWith('\n')))
                fragment += u'\n';
            const qint64 now = jsonMonotonicNow();
            for (const QJsonDocument &document : it->feed(fragment, now))
                m_model->feed(document, now);
        }
        m_lineOffset = line.text.size();
        if (!line.complete)
            break;
        ++m_nextLine;
        m_lineOffset = 0;
    }
}

void JsonTreePlugin::applySettings()
{
    if (!m_host)
        return;

    m_model->setIdentityKey(m_host->value(QLatin1String(kKeyArrayKey)).toString());
    m_model->setShowArrayElements(m_host->value(QLatin1String(kKeyShowArrayElements), true).toBool());
    m_model->setMaxNodes(m_host->value(QLatin1String(kKeyMaxNodes),
                                       JsonTreeModel::kDefaultMaxNodes).toInt());
    m_model->setMaxDepth(m_host->value(QLatin1String(kKeyMaxDepth),
                                       JsonTreeModel::kDefaultMaxDepth).toInt());
    m_model->setMaxChildren(m_host->value(QLatin1String(kKeyMaxChildren),
                                          JsonTreeModel::kDefaultMaxChildren).toInt());
    m_model->setStaleTimeoutMs(m_host->value(QLatin1String(kKeyStaleTimeout),
                                            JsonTreeModel::kDefaultStaleTimeoutMs).toInt());

    m_maxPendingLines = m_host->value(QLatin1String(kKeyPendingLines), 200).toInt();
    m_pendingTimeoutMs = m_host->value(QLatin1String(kKeyPendingTimeout), 2000).toInt();
    for (auto &framer : m_framers) {
        framer.setMaxPendingLines(m_maxPendingLines);
        framer.setPendingTimeoutMs(m_pendingTimeoutMs);
    }
}

SettingsSchema JsonTreePlugin::settingsSchema() const
{
    SettingsSchema schema;

    schema.add(SettingsField{
        .key = QStringLiteral("showArrayElements"),
        .label = tr("Show array elements"),
        .group = tr("Data"),
        .type = SettingsField::Toggle,
        .defaultValue = true,
        .hint = tr("When disabled, object arrays are combined into one branch showing the "
                   "last values. Changing this setting clears the tree."),
    });

    schema.add(SettingsField{
        .key = QStringLiteral("arrayKey"),
        .label = tr("Array identity field"),
        .group = tr("Data"),
        .type = SettingsField::Text,
        .defaultValue = QString(),
        .hint = tr("Objects inside an array are told apart by this field, for example id. "
                   "If the key is empty or missing from an element, its position is used; "
                   "reordering the array changes which object belongs to each position. "
                   "This applies when array elements are shown."),
    });

    schema.add(SettingsField{
        .key = QStringLiteral("maxNodes"),
        .label = tr("Field limit"),
        .group = tr("Data"),
        .type = SettingsField::Integer,
        .defaultValue = JsonTreeModel::kDefaultMaxNodes,
        .minimum = 500,
        .maximum = 50000,
        .hint = tr("Once reached, new fields are ignored and the ones already there keep "
                   "updating. A stream that uses random ids will hit this quickly."),
    });

    schema.add(SettingsField{
        .key = QStringLiteral("maxDepth"),
        .label = tr("Maximum depth"),
        .group = tr("Data"),
        .type = SettingsField::Integer,
        .defaultValue = JsonTreeModel::kDefaultMaxDepth,
        .minimum = 1,
        .maximum = 32,
        .hint = tr("Deeper subtrees are shown collapsed into a single value."),
    });

    schema.add(SettingsField{
        .key = QStringLiteral("maxChildren"),
        .label = tr("Children per branch"),
        .group = tr("Data"),
        .type = SettingsField::Integer,
        .defaultValue = JsonTreeModel::kDefaultMaxChildren,
        .minimum = 16,
        .maximum = 8192,
    });

    schema.add(SettingsField{
        .key = QStringLiteral("staleTimeoutMs"),
        .label = tr("Mark field absent after"),
        .group = tr("Data"),
        .type = SettingsField::Integer,
        .defaultValue = JsonTreeModel::kDefaultStaleTimeoutMs,
        .minimum = 100,
        .maximum = 86400000,
        .suffix = tr("ms"),
        .hint = tr("Fields are dimmed after this time without updates. The hide and remove "
                   "buttons use the same limit."),
    });

    schema.add(SettingsField{
        .key = QStringLiteral("maxPendingLines"),
        .label = tr("Multi-line JSON limit"),
        .group = tr("Framing"),
        .type = SettingsField::Integer,
        .defaultValue = 200,
        .minimum = 2,
        .maximum = 5000,
        .suffix = tr("lines"),
        .hint = tr("How many lines one pretty-printed document may span."),
    });

    schema.add(SettingsField{
        .key = QStringLiteral("pendingTimeoutMs"),
        .label = tr("Give up on unclosed JSON after"),
        .group = tr("Framing"),
        .type = SettingsField::Integer,
        .defaultValue = 2000,
        .minimum = 100,
        .maximum = 60000,
        .suffix = tr("ms"),
        .hint = tr("A lost closing brace would otherwise swallow everything that follows."),
    });

    schema.add(SettingsField{
        .key = QStringLiteral("rateUnit"),
        .label = tr("Field update unit"),
        .group = tr("View"),
        .type = SettingsField::Choice,
        .defaultValue = QStringLiteral("hz"),
        .options = {
            {tr("Hertz (Hz)"), QStringLiteral("hz")},
            {tr("Milliseconds (ms)"), QStringLiteral("ms")},
        },
    });

    schema.add(SettingsField{
        .key = QStringLiteral("flashOnChange"),
        .label = tr("Flash a field when its value changes"),
        .group = tr("View"),
        .type = SettingsField::Toggle,
        .defaultValue = true,
        .hint = tr("The panel has a button for this too, and the same button sets the "
                   "duration by right-click."),
    });

    schema.add(SettingsField{
        .key = QStringLiteral("flashMs"),
        .label = tr("Flash duration"),
        .group = tr("View"),
        .type = SettingsField::Integer,
        .defaultValue = 400,
        .minimum = 60,
        .maximum = 2000,
        .suffix = tr("ms"),
    });

    return schema;
}

} // namespace spotty
