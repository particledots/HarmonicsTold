# The Harmonics Told audio engine. Plain C++17, no JUCE, no plugin code.
# Later plugins can reuse this folder (harmonic voices, phase modulation, chords, Movement, patterns, limiter).

add_library(harmonicstold_engine STATIC
    src/Engine.cpp
    src/Decimator.cpp
)

target_include_directories(harmonicstold_engine PUBLIC include)
target_compile_features(harmonicstold_engine PUBLIC cxx_std_17)

if(HARMONICSTOLD_BUILD_TESTS)
    add_executable(harmonicstold_engine_test tests/engine_test.cpp)
    target_link_libraries(harmonicstold_engine_test PRIVATE harmonicstold_engine)
    add_test(NAME engine COMMAND harmonicstold_engine_test)
endif()
