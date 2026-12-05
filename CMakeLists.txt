cmake_minimum_required(VERSION 3.22)
project(HYPERREAL VERSION 0.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG d60b7a78030661574a615b586d9325ba7a7fa7dd
    GIT_SHALLOW FALSE
)
FetchContent_MakeAvailable(JUCE)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/packages/ui/dist/assets/app.js")
    message(FATAL_ERROR "Build the local UI first: npm ci && npm run build in packages/ui")
endif()

juce_add_binary_data(HYPERREAL_Assets SOURCES
    packages/ui/dist/index.html
    packages/ui/dist/assets/app.js
    packages/ui/dist/assets/style.css
    packages/ui/dist/assets/Honk.ttf
    packages/ui/dist/assets/PixelifySans.ttf
)
juce_add_plugin(HYPERREAL
    COMPANY_NAME "HYPERREAL"
    BUNDLE_ID "com.hyperreal.audio"
    PLUGIN_MANUFACTURER_CODE Hypr
    PLUGIN_CODE Hr01
    FORMATS VST3 Standalone
    PRODUCT_NAME "HYPERREAL"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_WEBVIEW2 TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument
)

target_sources(HYPERREAL PRIVATE
    apps/plugin/PluginProcessor.cpp
    apps/plugin/PluginProcessor.h
    apps/plugin/PluginEditor.cpp
    apps/plugin/PluginEditor.h
    packages/engine/SampleEngine.cpp
    packages/engine/SampleEngine.h
    packages/kits/PortableKit.cpp
    packages/kits/PortableKit.h
    packages/kits/KitLibrary.cpp
    packages/kits/KitLibrary.h
    packages/licensing/LicenceClient.cpp
    packages/licensing/LicenceClient.h
    third_party/ed25519/src/fe.c
    third_party/ed25519/src/ge.c
    third_party/ed25519/src/sc.c
    third_party/ed25519/src/sha512.c
    third_party/ed25519/src/keypair.c
    third_party/ed25519/src/sign.c
    third_party/ed25519/src/verify.c
)

set(HYPERREAL_ACTIVATION_URL "http://localhost:3000/api/licensing/v1/activate" CACHE STRING "Madison Machine activation endpoint")
set(HYPERREAL_PORTAL_URL "http://localhost:3000/account" CACHE STRING "Madison Machine customer portal")
option(HYPERREAL_ENFORCE_LICENCE "Mute unactivated release builds; leave OFF for instrument development" OFF)
option(HYPERREAL_LOCAL_LICENCE_TEST "Permit the localhost development key with enforcement for local tests only" OFF)
set(HYPERREAL_TRUSTED_KEY_ID_1 "dev-2026-12" CACHE STRING "Primary Ed25519 signing key ID")
set(HYPERREAL_TRUSTED_KEY_HEX_1 "566ceb25d067f3ae74cc9b0745ec7fced64c6db8f89d803aa577ec94a26d79ce" CACHE STRING "Primary Ed25519 public key, hex")
set(HYPERREAL_TRUSTED_KEY_ID_2 "" CACHE STRING "Previous Ed25519 signing key ID retained during rotation")
set(HYPERREAL_TRUSTED_KEY_HEX_2 "" CACHE STRING "Previous Ed25519 public key, hex")
if(HYPERREAL_ENFORCE_LICENCE AND NOT HYPERREAL_LOCAL_LICENCE_TEST)
    if(NOT HYPERREAL_ACTIVATION_URL MATCHES "^https://" OR HYPERREAL_TRUSTED_KEY_ID_1 STREQUAL "dev-2026-12")
        message(FATAL_ERROR "Enforced licensing requires an HTTPS endpoint and a non-development signing key")
    endif()
endif()
target_compile_definitions(HYPERREAL PRIVATE
    HYPERREAL_ACTIVATION_URL="${HYPERREAL_ACTIVATION_URL}"
    HYPERREAL_PORTAL_URL="${HYPERREAL_PORTAL_URL}"
    HYPERREAL_TRUSTED_KEY_ID_1="${HYPERREAL_TRUSTED_KEY_ID_1}"
    HYPERREAL_TRUSTED_KEY_HEX_1="${HYPERREAL_TRUSTED_KEY_HEX_1}"
    HYPERREAL_TRUSTED_KEY_ID_2="${HYPERREAL_TRUSTED_KEY_ID_2}"
    HYPERREAL_TRUSTED_KEY_HEX_2="${HYPERREAL_TRUSTED_KEY_HEX_2}"
    ED25519_NO_SEED=1
    HYPERREAL_ENFORCE_LICENCE=$<BOOL:${HYPERREAL_ENFORCE_LICENCE}>
)
if(WIN32)
    target_link_libraries(HYPERREAL PRIVATE bcrypt crypt32)
endif()

target_compile_definitions(HYPERREAL PUBLIC
    JUCE_WEB_BROWSER=1
    JUCE_USE_WIN_WEBVIEW2=1
    JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(HYPERREAL PRIVATE
    HYPERREAL_Assets
    juce::juce_audio_utils
    juce::juce_gui_extra
    juce::juce_cryptography
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

enable_testing()
add_executable(hyperreal_licence_crypto_smoke
    tests/licensing/Ed25519Smoke.cpp
    third_party/ed25519/src/fe.c
    third_party/ed25519/src/ge.c
    third_party/ed25519/src/sc.c
    third_party/ed25519/src/sha512.c
    third_party/ed25519/src/keypair.c
    third_party/ed25519/src/sign.c
    third_party/ed25519/src/verify.c
)
target_compile_definitions(hyperreal_licence_crypto_smoke PRIVATE ED25519_NO_SEED=1)
add_test(NAME hyperreal_licence_crypto_smoke COMMAND hyperreal_licence_crypto_smoke)
add_executable(hyperreal_licence_client_smoke
    tests/licensing/LicenceClientSmoke.cpp
    packages/licensing/LicenceClient.cpp
    third_party/ed25519/src/fe.c
    third_party/ed25519/src/ge.c
    third_party/ed25519/src/sc.c
    third_party/ed25519/src/sha512.c
    third_party/ed25519/src/keypair.c
    third_party/ed25519/src/sign.c
    third_party/ed25519/src/verify.c
)
target_compile_definitions(hyperreal_licence_client_smoke PRIVATE
    ED25519_NO_SEED=1 HYPERREAL_LICENCE_TEST_STORAGE=1 HYPERREAL_ENFORCE_LICENCE=1 JUCE_USE_CURL=0
    HYPERREAL_ACTIVATION_URL="http://localhost:3001/api/licensing/v1/activate"
    HYPERREAL_TRUSTED_KEY_ID_1="dev-2026-12"
    HYPERREAL_TRUSTED_KEY_HEX_1="566ceb25d067f3ae74cc9b0745ec7fced64c6db8f89d803aa577ec94a26d79ce"
    HYPERREAL_TRUSTED_KEY_ID_2="fixture-v1"
    HYPERREAL_TRUSTED_KEY_HEX_2="d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a")
target_link_libraries(hyperreal_licence_client_smoke PRIVATE juce::juce_core juce::juce_recommended_config_flags)
add_test(NAME hyperreal_unlicensed_lock_smoke COMMAND hyperreal_licence_client_smoke unlicensed)
set_tests_properties(hyperreal_unlicensed_lock_smoke PROPERTIES
    ENVIRONMENT "HYPERREAL_LICENCE_TEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/licence-lock-smoke-empty")
if(WIN32)
    target_link_libraries(hyperreal_licence_client_smoke PRIVATE bcrypt crypt32)
endif()
add_executable(hyperreal_engine_smoke
    tests/dsp/SampleEngineSmoke.cpp
    packages/engine/SampleEngine.cpp
)
target_compile_definitions(hyperreal_engine_smoke PRIVATE JUCE_USE_CURL=0 HYPERREAL_ENGINE_TEST_HOOKS=1)
target_link_libraries(hyperreal_engine_smoke PRIVATE
    juce::juce_audio_formats
    juce::juce_recommended_config_flags
)
add_test(NAME hyperreal_engine_smoke COMMAND hyperreal_engine_smoke)
add_executable(hyperreal_engine_benchmark
    tests/perf/EngineDenseTrigger.cpp
    packages/engine/SampleEngine.cpp
)
target_compile_definitions(hyperreal_engine_benchmark PRIVATE JUCE_USE_CURL=0)
target_link_libraries(hyperreal_engine_benchmark PRIVATE
    juce::juce_audio_formats
    juce::juce_recommended_config_flags
)
if(WIN32)
    target_link_libraries(hyperreal_engine_benchmark PRIVATE psapi)
endif()
add_executable(hyperreal_processor_state_smoke
    tests/state/ProcessorStateSmoke.cpp
)
target_link_libraries(hyperreal_processor_state_smoke PRIVATE HYPERREAL juce::juce_audio_utils juce::juce_gui_extra juce::juce_webview2)
if(MSVC)
    # This test keeps several full processor instances in one stack frame.
    target_link_options(hyperreal_processor_state_smoke PRIVATE "/STACK:16777216")
endif()
add_test(NAME hyperreal_processor_state_smoke COMMAND hyperreal_processor_state_smoke)
