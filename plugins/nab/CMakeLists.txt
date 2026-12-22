# На macOS libusb включается статически, чтобы готовому бандлу не требовался Homebrew.
if(APPLE)
    find_path(NAB_LIBUSB_INCLUDE_DIR libusb.h
        HINTS /opt/homebrew/opt/libusb /usr/local/opt/libusb
        PATH_SUFFIXES include/libusb-1.0 libusb-1.0
        REQUIRED)
    find_file(NAB_LIBUSB_STATIC_LIBRARY libusb-1.0.a
        HINTS ${CMAKE_PREFIX_PATH} /opt/homebrew/opt/libusb /usr/local/opt/libusb
        PATH_SUFFIXES lib
        REQUIRED)
    set(nab_backend LibusbMacLibrary.cpp)
    set(nab_libraries "${NAB_LIBUSB_STATIC_LIBRARY}" "-framework IOKit"
        "-framework CoreFoundation" "-framework Security" objc)
else()
    set(nab_backend LibusbKLibrary.cpp)
endif()

spotty_add_plugin(spotty-plugin-nab
    CLASS_NAME NabPlugin
    SOURCES
        NabPlugin.cpp
        NabPlugin.h
        NabChannel.cpp
        NabChannel.h
        ${nab_backend}
        LibusbKLibrary.h
    LINK ${nab_libraries}
)
if(APPLE)
    target_include_directories(spotty-plugin-nab PRIVATE "${NAB_LIBUSB_INCLUDE_DIR}")
endif()
