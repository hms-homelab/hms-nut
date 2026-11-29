cmake_minimum_required(VERSION 3.16)
project(hms_nut_tests CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find required packages
find_package(GTest REQUIRED)
find_package(jsoncpp REQUIRED)

# Include directories
include_directories(${CMAKE_SOURCE_DIR}/../include)
include_directories(${GTEST_INCLUDE_DIRS})

# Find additional libraries needed by the main project
find_library(PQXX_LIB pqxx)
find_library(PQ_LIB pq)

# Collect source files from main project (excluding main.cpp)
set(PROJECT_SOURCES
    ${CMAKE_SOURCE_DIR}/../src/utils/DeviceMapper.cpp
    ${CMAKE_SOURCE_DIR}/../src/nut/UpsData.cpp
)

# DeviceMapper tests
add_executable(test_device_mapper
    test_device_mapper.cpp
    ${CMAKE_SOURCE_DIR}/../src/utils/DeviceMapper.cpp
)
target_link_libraries(test_device_mapper
    GTest::GTest
    GTest::Main
    jsoncpp_lib
    pthread
)
target_include_directories(test_device_mapper PRIVATE ${CMAKE_SOURCE_DIR}/../include)

# UpsData tests
add_executable(test_ups_data
    test_ups_data.cpp
    ${CMAKE_SOURCE_DIR}/../src/nut/UpsData.cpp
)
target_link_libraries(test_ups_data
    GTest::GTest
    GTest::Main
    jsoncpp_lib
    pthread
)
target_include_directories(test_ups_data PRIVATE ${CMAKE_SOURCE_DIR}/../include)

# NutBridge Republish tests
find_library(PAHO_MQTTPP3_LIB paho-mqttpp3)
find_library(PAHO_MQTT3AS_LIB paho-mqtt3as)
find_library(UPSCLIENT_LIB upsclient)
find_package(Drogon REQUIRED)

add_executable(test_nut_bridge_republish
    test_nut_bridge_republish.cpp
    ${CMAKE_SOURCE_DIR}/../src/services/NutBridgeService.cpp
    ${CMAKE_SOURCE_DIR}/../src/mqtt/MqttClient.cpp
    ${CMAKE_SOURCE_DIR}/../src/mqtt/DiscoveryPublisher.cpp
    ${CMAKE_SOURCE_DIR}/../src/nut/NutClient.cpp
    ${CMAKE_SOURCE_DIR}/../src/nut/UpsData.cpp
)
target_link_libraries(test_nut_bridge_republish
    GTest::GTest
    GTest::Main
    gmock
    jsoncpp_lib
    ${PAHO_MQTTPP3_LIB}
    ${PAHO_MQTT3AS_LIB}
    ${UPSCLIENT_LIB}
    pthread
)
target_include_directories(test_nut_bridge_republish PRIVATE ${CMAKE_SOURCE_DIR}/../include)

# Home Assistant Status Subscription tests
add_executable(test_ha_status_subscription
    test_ha_status_subscription.cpp
    ${CMAKE_SOURCE_DIR}/../src/services/NutBridgeService.cpp
    ${CMAKE_SOURCE_DIR}/../src/mqtt/MqttClient.cpp
    ${CMAKE_SOURCE_DIR}/../src/mqtt/DiscoveryPublisher.cpp
    ${CMAKE_SOURCE_DIR}/../src/nut/NutClient.cpp
    ${CMAKE_SOURCE_DIR}/../src/nut/UpsData.cpp
)
target_link_libraries(test_ha_status_subscription
    GTest::GTest
    GTest::Main
    jsoncpp_lib
    ${PAHO_MQTTPP3_LIB}
    ${PAHO_MQTT3AS_LIB}
    ${UPSCLIENT_LIB}
    pthread
)
target_include_directories(test_ha_status_subscription PRIVATE ${CMAKE_SOURCE_DIR}/../include)

# Async Subscriptions tests (verifies HTTP server blocking fix)
add_executable(test_async_subscriptions
    test_async_subscriptions.cpp
    ${CMAKE_SOURCE_DIR}/../src/mqtt/MqttClient.cpp
)
target_link_libraries(test_async_subscriptions
    GTest::GTest
    GTest::Main
    gmock
    jsoncpp_lib
    ${PAHO_MQTTPP3_LIB}
    ${PAHO_MQTT3AS_LIB}
    pthread
)
target_include_directories(test_async_subscriptions PRIVATE ${CMAKE_SOURCE_DIR}/../include)

# HTTP Endpoint tests (requires running service)
find_package(CURL REQUIRED)

add_executable(test_http_endpoints
    test_http_endpoints.cpp
)
target_link_libraries(test_http_endpoints
    GTest::GTest
    GTest::Main
    jsoncpp_lib
    CURL::libcurl
    pthread
)
target_include_directories(test_http_endpoints PRIVATE ${CMAKE_SOURCE_DIR}/../include)

# Daily Summary tests (unit + integration + e2e)
find_package(nlohmann_json CONFIG REQUIRED)

# Fetch hms-shared for llm_client
include(FetchContent)
FetchContent_Declare(hms_shared
    GIT_REPOSITORY https://github.com/hms-homelab/hms-shared.git
    GIT_TAG        v1.6.18
)
FetchContent_Populate(hms_shared)

add_library(hms_llm_test STATIC
    ${hms_shared_SOURCE_DIR}/llm/src/llm_client.cpp
)
target_include_directories(hms_llm_test PUBLIC
    ${hms_shared_SOURCE_DIR}/llm/include
)
target_link_libraries(hms_llm_test PUBLIC
    nlohmann_json::nlohmann_json
    CURL::libcurl
)

add_executable(test_daily_summary
    test_daily_summary.cpp
    ${CMAKE_SOURCE_DIR}/../src/database/DatabaseService.cpp
    ${CMAKE_SOURCE_DIR}/../src/nut/UpsData.cpp
)
target_link_libraries(test_daily_summary
    GTest::GTest
    GTest::Main
    jsoncpp_lib
    hms_llm_test
    ${PQXX_LIB}
    ${PQ_LIB}
    CURL::libcurl
    pthread
)
target_include_directories(test_daily_summary PRIVATE
    ${CMAKE_SOURCE_DIR}/../include
    ${hms_shared_SOURCE_DIR}/llm/include
)

# Daily summary MQTT publish tests (needs a test broker; no LLM or database)
add_executable(test_daily_summary_mqtt
    test_daily_summary_mqtt.cpp
    ${CMAKE_SOURCE_DIR}/../src/services/DailySummaryService.cpp
    ${CMAKE_SOURCE_DIR}/../src/mqtt/MqttClient.cpp
    ${CMAKE_SOURCE_DIR}/../src/database/DatabaseService.cpp
    ${CMAKE_SOURCE_DIR}/../src/nut/UpsData.cpp
)
target_link_libraries(test_daily_summary_mqtt
    GTest::GTest
    GTest::Main
    jsoncpp_lib
    hms_llm_test
    ${PAHO_MQTTPP3_LIB}
    ${PAHO_MQTT3AS_LIB}
    ${PQXX_LIB}
    ${PQ_LIB}
    pthread
)
target_include_directories(test_daily_summary_mqtt PRIVATE
    ${CMAKE_SOURCE_DIR}/../include
    ${hms_shared_SOURCE_DIR}/llm/include
)

# Device config persistence tests (DB integration; skips without DB_PASSWORD)
add_executable(test_device_config_db
    test_device_config_db.cpp
    ${CMAKE_SOURCE_DIR}/../src/database/DatabaseService.cpp
    ${CMAKE_SOURCE_DIR}/../src/nut/UpsData.cpp
)
target_link_libraries(test_device_config_db
    GTest::GTest
    GTest::Main
    jsoncpp_lib
    ${PQXX_LIB}
    ${PQ_LIB}
    pthread
)
target_include_directories(test_device_config_db PRIVATE ${CMAKE_SOURCE_DIR}/../include)

# Enable testing
enable_testing()

# Add tests
add_test(NAME DeviceMapperTests COMMAND test_device_mapper)
add_test(NAME UpsDataTests COMMAND test_ups_data)
add_test(NAME NutBridgeRepublishTests COMMAND test_nut_bridge_republish)
add_test(NAME HAStatusSubscriptionTests COMMAND test_ha_status_subscription)
add_test(NAME AsyncSubscriptionTests COMMAND test_async_subscriptions)
add_test(NAME HTTPEndpointTests COMMAND test_http_endpoints)
add_test(NAME DailySummaryTests COMMAND test_daily_summary)
add_test(NAME DailySummaryMqttTests COMMAND test_daily_summary_mqtt)
add_test(NAME DeviceConfigDbTests COMMAND test_device_config_db)

# The broker tests exercise MqttClient's threading; a deadlock there must fail
# the run, not freeze it.
set_tests_properties(NutBridgeRepublishTests HAStatusSubscriptionTests AsyncSubscriptionTests
    DailySummaryMqttTests PROPERTIES TIMEOUT 120)

# Daily Summary E2E tests (requires running service + Ollama)
add_executable(test_daily_summary_e2e
    test_daily_summary_e2e.cpp
)
target_link_libraries(test_daily_summary_e2e
    GTest::GTest
    jsoncpp_lib
    CURL::libcurl
    pthread
)
target_include_directories(test_daily_summary_e2e PRIVATE ${CMAKE_SOURCE_DIR}/../include)
add_test(NAME DailySummaryE2ETests COMMAND test_daily_summary_e2e)

# Print configuration
message(STATUS "==================== HMS-NUT Tests Configuration ====================")
message(STATUS "GoogleTest: ${GTEST_BOTH_LIBRARIES}")
message(STATUS "=====================================================================")
