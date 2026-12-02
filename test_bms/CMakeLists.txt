include(GoogleTest)

add_executable(
        test_bms
        test_moving_average_filter.cpp
        test_safety_monitor.cpp
        test_ring_buffer_event_sink.cpp
        test_profile_estimate_model.cpp
        test_core_controller.cpp
        test_anomaly_injector.cpp
        test_filtered_data_source.cpp
        test_csv_data_source.cpp
        test_file_event_writer.cpp
)
target_link_libraries(test_bms PRIVATE GTest::gtest GTest::gtest_main)
target_link_libraries(test_bms PRIVATE bms_core bms_platform_desktop)
gtest_discover_tests(test_bms)
