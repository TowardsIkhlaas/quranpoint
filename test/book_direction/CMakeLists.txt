add_executable(BookDirectionTest BookDirectionTest.cpp)

target_include_directories(BookDirectionTest PRIVATE ../../src)

target_link_libraries(BookDirectionTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(BookDirectionTest)
