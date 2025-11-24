
add_library(MonitorPing STATIC
    src/MonitorPing.cpp
)

if(NOT TARGET Wifi)
    message(FATAL_ERROR "A biblioteca MonitorPing depende da Wifi. Certifique-se de chamar add_subdirectory(Wifi) antes da MonitorPing.")
endif()

target_include_directories(MonitorPing PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/src
)

target_link_libraries(MonitorPing PUBLIC
        Wifi
)
