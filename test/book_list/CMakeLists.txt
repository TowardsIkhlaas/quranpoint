FetchContent_Declare(arduinojson GIT_REPOSITORY https://github.com/bblanchon/ArduinoJson.git GIT_TAG v7.4.2
                     SOURCE_SUBDIR no-build)
FetchContent_MakeAvailable(arduinojson)

add_executable(BookListTest
  BookListTest.cpp
  ${REPO_ROOT}/src/network/BookList.cpp
)
target_include_directories(BookListTest SYSTEM PRIVATE ${arduinojson_SOURCE_DIR}/src)
target_include_directories(BookListTest PRIVATE ${REPO_ROOT}/src/network)
target_link_libraries(BookListTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookListTest)
