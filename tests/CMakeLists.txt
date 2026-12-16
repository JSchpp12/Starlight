find_package(GTest CONFIG REQUIRED)
find_package(VulkanMemoryAllocator CONFIG REQUIRED)

add_executable(starlight_tests
    test_MaterialProvider.cpp
    test_OneTimeCommandBufferSynchronizer.cpp
    test_ReadinessCondition.cpp
    test_SboCallable.cpp
    VmaImplementation.cpp
)

target_link_libraries(starlight_tests PRIVATE
    starlight
    GPUOpen::VulkanMemoryAllocator
    GTest::gtest
    GTest::gtest_main
)

# boost::lockfree (used by starlight) stores its indices in class types, which
# clang always lowers to the generic libatomic entry point (gcc inlines them).
# The library itself never links on its own, so its test binary is the first
# consumer that needs libatomic.
#
# Link it by name rather than through find_library(): the linker script
# (libatomic.so) lives in GCC's versioned directory, which CMake's
# find_library() does not search, while the compiler driver adds that directory
# to the link line itself.
if (UNIX AND NOT APPLE)
    target_link_libraries(starlight_tests PRIVATE atomic)
endif()

target_compile_features(starlight_tests PRIVATE cxx_std_23)

include(GoogleTest)
gtest_discover_tests(starlight_tests)
