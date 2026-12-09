# reSIDfp (libresidfp) – cycle exact SID emulation, GPL v2+
# Vendored from https://github.com/libsidplayfp/libresidfp (see UPSTREAM_COMMIT)

add_library(residfp STATIC
    Dac.cpp
    EnvelopeGenerator.cpp
    ExternalFilter.cpp
    Filter.cpp
    Filter6581.cpp
    Filter8580.cpp
    FilterModelConfig.cpp
    FilterModelConfig6581.cpp
    FilterModelConfig8580.cpp
    Integrator6581.cpp
    Integrator8580.cpp
    OpAmp.cpp
    SID.cpp
    Spline.cpp
    State.cpp
    WaveformCalculator.cpp
    WaveformGenerator.cpp
    version.cc
    resample/SincResampler.cpp
    residfp/residfp.cpp
)

target_include_directories(residfp
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/residfp ${CMAKE_CURRENT_SOURCE_DIR}/resample)

target_compile_features(residfp PUBLIC cxx_std_17)
set_target_properties(residfp PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(NOT MSVC)
    target_compile_options(residfp PRIVATE -O3 -w)
endif()
