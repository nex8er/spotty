# Панель разбора JSON: дерево живёт в SDK, а потоковый фреймер — в плагине.
# Ничего сверх Spotty::UiApi ему не нужно.
spotty_add_plugin(spotty-plugin-jsontree
    CLASS_NAME JsonTreePlugin
    KIND PANEL
    SOURCES
        JsonTreePlugin.cpp
        JsonTreePlugin.h
        JsonClock.h
        JsonStreamFramer.h
        JsonTreePanel.cpp
        JsonTreePanel.h
        JsonTreeView.cpp
        JsonTreeView.h
        JsonRateDelegate.cpp
        JsonRateDelegate.h
)
