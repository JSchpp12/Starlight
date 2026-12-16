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

target_compile_features(starlight_tests PRIVATE cxx_std_23)

include(GoogleTest)
gtest_discover_tests(starlight_tests)
