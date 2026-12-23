if (NOT TARGET Catch2::Catch2WithMain)
    find_package(Catch2 3 REQUIRED)
endif ()

add_executable(mxl-monitoring-tests)
target_sources(mxl-monitoring-tests
        PRIVATE
            c_headers.c
            test_bcp008.cpp
            test_classify.cpp
            test_concurrency.cpp
            test_essence.cpp
            test_events.cpp
            test_health.cpp
            test_http.cpp
            test_prometheus.cpp
            test_reader.cpp
            test_recording.cpp
            test_writer.cpp
    )
target_compile_features(mxl-monitoring-tests PRIVATE cxx_std_20 c_std_11)
set_source_files_properties(c_headers.c PROPERTIES COMPILE_OPTIONS "-Wpedantic;-Werror")
target_compile_options(mxl-monitoring-tests PRIVATE -Wall -Wextra)
target_link_libraries(mxl-monitoring-tests
        PRIVATE
            mxl-monitoring
            mxl-monitoring-prometheus
            mxl-monitoring-http
            Catch2::Catch2WithMain
    )
target_include_directories(mxl-monitoring-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

if (MXL_MONITORING_OTLP)
    target_sources(mxl-monitoring-tests PRIVATE test_otlp.cpp)
    target_link_libraries(mxl-monitoring-tests PRIVATE mxl-monitoring-otlp picojson::picojson)
endif ()
