cmake_minimum_required(VERSION 3.20)

# Fetch Google Test
include(FetchContent)
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.15.2
)

# For Windows: Prevent overriding the parent project's compiler/linker settings
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Enable testing
enable_testing()

# Test executable
add_executable(wpasupplicant_test
    wpasupplicant_test.cpp
)

target_link_libraries(wpasupplicant_test
    wpasupplicant
    GTest::gtest_main
    GTest::gmock
)

# Add test to CTest
include(GoogleTest)
gtest_discover_tests(wpasupplicant_test)
