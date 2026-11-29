add_library(eq_dsp STATIC
    src/convolution.cpp
    src/dynamics.cpp
    src/engine.cpp
    src/filters.cpp
    src/resampler.cpp
    src/response.cpp
    src/wav.cpp)
target_compile_features(eq_dsp PUBLIC cxx_std_20)
target_include_directories(eq_dsp PUBLIC include)
