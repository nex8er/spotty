# Сканер проверяет соседние порты, которые другие тесты могут занять параллельно.
# Постороннее подключение меняет счётчики их тестовых серверов, поэтому такие проверки
# выполняются без соседних тестов даже при параллельном запуске ctest.
foreach(test IN LISTS spotty-ui-tests_TESTS)
    if(test MATCHES "^NetworkScanner\\." OR
       test STREQUAL "TcpTunnelPlugin.FoundHostsAndPortsAreOfferedThroughTheLiveFields")
        set_tests_properties("${test}" PROPERTIES RUN_SERIAL TRUE)
    endif()
endforeach()
