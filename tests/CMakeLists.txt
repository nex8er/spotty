# Модульные тесты.
#
# Тестируется `spotty-core` — он намеренно не линкуется с Qt6::Widgets именно ради этого:
# всю логику терминала, пакетизации и настроек можно проверить без QApplication и без
# единого виджета на экране.
include(SpottyTesting)
include(GoogleTest)

spotty_provide_googletest()

# Общая точка входа: QCoreApplication нужен для tr(), таймеров и очереди событий, а
# создавать его в каждом наборе значило бы повторять один и тот же код двенадцать раз.
add_library(spotty-test-main STATIC
    main.cpp
    support/TestSupport.h
    support/FakeInterfacePlugin.h
)
target_link_libraries(spotty-test-main PUBLIC Spotty::Core GTest::gtest GTest::gmock)
target_include_directories(spotty-test-main PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

# Отдельный набор для панельного SDK.
#
# Отдельный, потому что он единственный линкуется с Qt6::Widgets: смысл разделения на
# spotty-core и src/ui в том и состоит, что основной набор обходится без них. Слить их
# значило бы потерять эту гарантию — она держится ровно на том, что spotty-tests не видит
# ни одного виджета.
#
# spotty-ui-tests намеренно не участвует в подсчёте покрытия: там мерялась бы доля
# покрытого кода интерфейса, а он проверяется запуском, а не модульными тестами.
add_library(spotty-ui-test-main STATIC
    ui_main.cpp
    support/TestSupport.h
    support/FakeInterfacePlugin.h
    support/FakePanelPlugin.h
    support/FakePanelHost.h
)
target_link_libraries(spotty-ui-test-main PUBLIC Spotty::Core Spotty::UiApi
                                                 GTest::gtest GTest::gmock)
target_include_directories(spotty-ui-test-main PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

spotty_add_test(spotty-tests
    SOURCES
        test_ansi_parser.cpp
        test_terminal_buffer.cpp
        test_packetizer.cpp
        test_csv_detector.cpp
        test_data_codec.cpp
        test_history_store.cpp
        test_settings_store.cpp
        test_settings_migration.cpp
        test_app_settings.cpp
        test_highlight_rules.cpp
        test_data_generator.cpp
        test_macro_store.cpp
        test_log_writer.cpp
        test_plot_format.cpp
        test_sample_buffer.cpp
        test_sample_parser.cpp
        test_plot_model.cpp
        test_plot_view.cpp
        test_decimator.cpp
        test_plot_math.cpp
        test_plot_profile.cpp
        test_json_framer.cpp
        test_json_tree_model.cpp
        test_plugin_manager.cpp
        test_interface_registry.cpp
        test_session.cpp
        test_data_filter.cpp
        test_nab_channel.cpp
        "${CMAKE_SOURCE_DIR}/plugins/nab/NabChannel.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/nab/NabChannel.h"
        test_single_instance.cpp
        test_update_checker.cpp
        test_paths.cpp
        # Протокол туннеля CLI-CAN: вся его арифметика вынесена в заголовок плагина
        # именно ради проверки без адаптера и без драйвера PEAK.
        test_clican_protocol.cpp
        # Установщик агента на удалённую машину: вся логика — свободные функции и классы над
        # абстрактным ssh-сеансом, поэтому проверяется без сети (см. test_remote_installer.cpp).
        test_remote_host.cpp
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/RemoteHost.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/KnownHosts.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/HostNames.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/RemoteInstaller.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/RemoteTasks.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/AgentPackage.cpp"
    LINK
        spotty-test-main
)
target_include_directories(spotty-tests PRIVATE "${CMAKE_SOURCE_DIR}/plugins/tcptunnel"
                                                "${CMAKE_SOURCE_DIR}/plugins/nab")
target_compile_definitions(spotty-tests PRIVATE
    "SPOTTY_AGENT_DIR=\"${CMAKE_SOURCE_DIR}/agent\""
    "SPOTTY_AGENT_BINARIES_DIR=\"${CMAKE_SOURCE_DIR}/resources/agent\"")
target_link_libraries(spotty-tests PRIVATE Qt6::Network)

# Перехватчик порта: проверяется на настоящих псевдотерминалах, поэтому только на POSIX и
# только там, где есть Qt6::SerialPort. Исходники плагина берутся напрямую, без самого
# класса плагина: Q_PLUGIN_METADATA в тестовом бинарнике ни к чему, а канал и порт проверяются
# и без него.
if(UNIX AND Qt6SerialPort_FOUND)
    target_sources(spotty-tests PRIVATE
        test_uartproxy.cpp
        # Заголовок без .cpp: AUTOMOC находит moc-класс только среди перечисленных исходников.
        "${CMAKE_SOURCE_DIR}/plugins/uartproxy/VirtualPort.h"
        "${CMAKE_SOURCE_DIR}/plugins/uartproxy/DevLink.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/uartproxy/PtyPort.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/uartproxy/SerialVirtualPort.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/uartproxy/UartProxyChannel.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/uartproxy/UartProxyPorts.cpp")
    target_include_directories(spotty-tests PRIVATE "${CMAKE_SOURCE_DIR}/plugins/uartproxy")
    target_link_libraries(spotty-tests PRIVATE Qt6::SerialPort)
endif()

# Настоящий ssh-транспорт проверяется на настоящем sshd; без libssh2 в сборке этих тестов нет.
if(UNIX AND SPOTTY_WITH_SSH)
    find_package(Libssh2 QUIET)
    if(TARGET Libssh2::libssh2)
        target_sources(spotty-tests PRIVATE
            test_libssh2_session.cpp
            "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/Libssh2Session.cpp")
        target_link_libraries(spotty-tests PRIVATE Libssh2::libssh2)
    endif()
endif()

# Агент удалённого хоста: запускается как настоящий процесс, а UART ему подменяет
# псевдотерминал. Только POSIX — агент использует termios и poll().
if(UNIX AND TARGET spotty-uartd)
    target_sources(spotty-tests PRIVATE test_uartd.cpp test_remote_installer.cpp)
    target_compile_definitions(spotty-tests PRIVATE
        "SPOTTY_UARTD_PATH=\"$<TARGET_FILE:spotty-uartd>\"")
    add_dependencies(spotty-tests spotty-uartd)
    target_link_libraries(spotty-tests PRIVATE Qt6::Network)
endif()

spotty_add_test(spotty-ui-tests
    SOURCES
        test_panel_registry.cpp
        test_nodes_panel.cpp
        "${CMAKE_SOURCE_DIR}/plugins/nodes/NodesPanel.cpp"
        test_series_swatch.cpp
        test_plotter_panel.cpp
        test_live_options.cpp
        test_interface_settings_panel.cpp
        test_update_helper.cpp
        test_stream_server.cpp
        # Транспорт tcptunnel: канал проверяется на настоящем QTcpServer, плагин — вместе с
        # реестром, потому что подпись подключения выводит из настроек именно он.
        test_tcptunnel.cpp
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/TcpTunnelChannel.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/NetworkScanner.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/RemoteHost.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/KnownHosts.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/HostNames.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/RemoteInstaller.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/RemoteTasks.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/AgentPackage.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/ResourceAgentPackage.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/tcptunnel/TcpTunnelPlugin.cpp"
        # Сервер потока и его панель: сокеты и проводка проверяются без экрана и без железа.
        "${CMAKE_SOURCE_DIR}/plugins/streamserver/StreamServer.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/streamserver/StreamServerPanel.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/streamserver/StreamServerPlugin.cpp"
        test_generator_panel.cpp
        test_logging_panel.cpp
        test_search_panel.cpp
        test_json_tree_panel.cpp
        # Панель разбора JSON: логика лежит в SDK и проверяется отдельно, а здесь — её
        # проводка, троттлинг и применение настроек.
        "${CMAKE_SOURCE_DIR}/plugins/jsontree/JsonTreePlugin.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/jsontree/JsonTreePanel.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/jsontree/JsonTreeView.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/jsontree/JsonRateDelegate.cpp"
        # Панель плоттера целиком: её проводка — то место, где ошибки не видит ни один
        # тест модели, а пользователь видит сразу.
        "${CMAKE_SOURCE_DIR}/plugins/plotter/PlotterPlugin.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/plotter/PlotterPanel.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/plotter/PlotWidget.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/plotter/PlotCanvas.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/plotter/ScaleLimitsDialog.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/generator/GeneratorPanel.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/logging/LoggingPanel.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/search/SearchPanel.cpp"
        # Реестр живёт в src/ui и входит в исполняемый файл приложения, а не в
        # библиотеку. Проще взять его исходник сюда напрямую, чем заводить библиотеку
        # ради одного класса.
        "${CMAKE_SOURCE_DIR}/src/ui/PanelPluginRegistry.cpp"
        # Делегат таблицы рядов — из плагина плоттера, по той же причине. Заголовок с
        # флажком «показать или скрыть все» — оттуда же: панель без него не собирается.
        "${CMAKE_SOURCE_DIR}/plugins/plotter/SeriesSwatchDelegate.cpp"
        "${CMAKE_SOURCE_DIR}/plugins/plotter/SeriesHeaderView.cpp"
        # Панель настроек интерфейса: живые списки (SettingsField::live) — её проводка, и
        # проверить их можно только вместе с ней.
        "${CMAKE_SOURCE_DIR}/src/ui/dialogs/InterfaceSettingsPanel.cpp"
        "${CMAKE_SOURCE_DIR}/src/ui/dialogs/ActionPromptDialog.cpp"
        "${CMAKE_SOURCE_DIR}/src/ui/CollapsibleSection.cpp"
        "${CMAKE_SOURCE_DIR}/src/ui/SchemaForm.cpp"
        "${CMAKE_SOURCE_DIR}/src/ui/InterfaceLabel.cpp"
    LINK
        spotty-ui-test-main
    # Панель-двойник умеет вернуть настоящий QLabel, и как только этим воспользуется хоть
    # один случай, набору понадобится экран. Внеэкранная платформа снимает вопрос заранее
    # и на машине сборки без графической подсистемы тоже.
    ENVIRONMENT
        QT_QPA_PLATFORM=offscreen
)
# Плагины собираются здесь в статическом режиме. Q_PLUGIN_METADATA в динамическом порождает
# у каждого плагина функции с одними и теми же именами (qt_plugin_instance и соседние) — они
# и должны быть одинаковыми, ведь в модуле плагин ровно один. В тестовом бинарнике их
# несколько, и второй же добавленный плагин даёт «redefinition». Статический режим заставляет
# moc назвать функции по классу, и конфликт исчезает.
target_compile_definitions(spotty-ui-tests PRIVATE QT_STATICPLUGIN)
target_compile_definitions(spotty-ui-tests PRIVATE
    "SPOTTY_NODE_TEST_FONT=\"${CMAKE_SOURCE_DIR}/resources/fonts/FiraCodeNerdFontMono-Regular.ttf\"")
target_link_libraries(spotty-ui-tests PRIVATE Qt6::Network)

# Установка агента через плагин: «удалённая машина» — песочница, а агент — собранный для этой.
# Ресурсы с настоящим комплектом нужны, чтобы проверить, что в плагин попало всё.
include(SpottyAgentResources)
spotty_embed_agent_resources(spotty-ui-tests)

# Установка через плагин идёт в песочнице с настоящими скриптами и агентом (sh, псевдотерминал,
# termios), поэтому только на Unix. Проверки, не зависящие от оболочки, — в test_tcptunnel.cpp и
# выполняются везде.
if(UNIX)
    target_sources(spotty-ui-tests PRIVATE test_tcptunnel_install.cpp)
endif()
target_compile_definitions(spotty-ui-tests PRIVATE
    "SPOTTY_AGENT_DIR=\"${CMAKE_SOURCE_DIR}/agent\""
    "SPOTTY_AGENT_BINARIES_DIR=\"${CMAKE_SOURCE_DIR}/resources/agent\"")
if(TARGET spotty-uartd)
    target_compile_definitions(spotty-ui-tests PRIVATE "SPOTTY_UARTD_PATH=\"$<TARGET_FILE:spotty-uartd>\"")
    add_dependencies(spotty-ui-tests spotty-uartd)
endif()

target_include_directories(spotty-ui-tests PRIVATE
    "${CMAKE_SOURCE_DIR}/src/ui"
    "${CMAKE_SOURCE_DIR}/plugins/plotter"
    "${CMAKE_SOURCE_DIR}/plugins/generator"
    "${CMAKE_SOURCE_DIR}/plugins/logging"
    "${CMAKE_SOURCE_DIR}/plugins/search"
    "${CMAKE_SOURCE_DIR}/plugins/jsontree"
    "${CMAKE_SOURCE_DIR}/plugins/streamserver"
    "${CMAKE_SOURCE_DIR}/plugins/tcptunnel")

# Цель `coverage` объявляется после исполняемого файла тестов: инструментам нужен его
# путь, чтобы прочитать карту покрытия. Меряется только spotty-tests.
spotty_add_coverage_target(spotty-tests)

# Замер прогоняет ctest целиком, а тот запускает оба набора. Цифру spotty-ui-tests не
# меняет — отчёт строится по одному бинарнику, — но собран он должен быть, иначе ctest
# сообщит о непостроенном тесте и цель упадёт, ничего не измерив.
if(TARGET coverage)
    add_dependencies(coverage spotty-ui-tests)
endif()

# Список имён создаётся gtest_discover_tests при сборке, поэтому свойства отдельных
# случаев задаются при чтении CTestTestfile, после включения списка обнаруженных тестов.
set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/IsolateNetworkScans.cmake")
