# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
cmake_minimum_required(VERSION 3.28)
project(kirima_lint VERSION 0.1.0 LANGUAGES CXX)

include(CTest)
include(FetchContent)

option(KL_SANITIZE "Instrument the CLI and source-built dependencies with ASan and UBSan" OFF)
if(KL_SANITIZE)
    if(MSVC OR NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "KL_SANITIZE requires GCC or Clang with sanitizer runtimes")
    endif()
    add_compile_options(-O1 -fno-omit-frame-pointer -fsanitize=address,undefined
                        -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()

set(SLANG_INCLUDE_TESTS OFF CACHE BOOL "")
set(SLANG_INCLUDE_INSTALL OFF CACHE BOOL "")
option(KL_WITH_TIDY "Link the pinned slang-tidy checks" ON)
set(SLANG_INCLUDE_TOOLS ${KL_WITH_TIDY} CACHE BOOL "" FORCE)
set(SLANG_USE_MIMALLOC OFF CACHE BOOL "")
set(SLANG_REVISION 9ab65473c609d8795d266ed3d085b7756dca42c5)
FetchContent_Declare(slang
    URL https://codeload.github.com/kurochan001/slang/tar.gz/${SLANG_REVISION}
    URL_HASH SHA256=cb0d1591619b6d867fd0625336e08d2f4173b93a91a04c859dc4ff09eea03757
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_Declare(nlohmann_json
    URL https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.12.0
    URL_HASH SHA256=4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187
    SYSTEM EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(slang nlohmann_json)

# slang already fetches toml++. A system import can be scoped to its subdirectory.
if(NOT TARGET tomlplusplus::tomlplusplus)
    find_package(tomlplusplus 3.4 CONFIG REQUIRED)
endif()

add_executable(kirima-lint
    src/main.cpp src/config.cpp src/options.cpp
    src/report.cpp src/sarif.cpp src/policy.cpp src/identity.cpp src/locations.cpp
    src/analysis.cpp src/casts.cpp src/flow.cpp src/format.cpp src/rules.cpp
    src/optional.cpp src/sequential.cpp src/cdc.cpp src/structure.cpp src/rtl_behavior.cpp src/tb_optional.cpp
    src/constant_checks.cpp
    src/array_pitfalls.cpp src/expression_pitfalls.cpp src/assertion_pitfalls.cpp src/cov_pitfalls.cpp
    src/uvm_contracts.cpp src/uvm_values.cpp src/uvm_sequences.cpp src/boolean_guard.cpp
    src/sva_constraints.cpp src/sva_timing.cpp src/sva_endpoints.cpp src/sva_formal.cpp
    src/unr_case.cpp src/unr_toggle.cpp src/unr_cover.cpp src/unr_states.cpp src/unr_labels.cpp
    src/ddr_slices.cpp src/ddr_reset.cpp src/ddr_bus.cpp src/ddr_time.cpp src/ddr_decision.cpp
    src/template_mask.cpp src/template_address.cpp src/template_readback.cpp
    src/template_coverage.cpp src/template_dpi.cpp
    src/kirima_pattern.cpp src/kirima_reporting.cpp src/kirima_adapter.cpp src/kirima_state.cpp
    src/series_rtl.cpp src/series_sva.cpp src/series_cov.cpp
    src/series_contract.cpp src/series_tb.cpp src/series_ams.cpp
    src/verify_arith.cpp src/verify_edges.cpp src/verify_setup.cpp
    src/verify_files.cpp src/verify_stream.cpp src/verify_uvm.cpp
    src/runtime_loops.cpp src/runtime_fork.cpp src/runtime_random.cpp
    src/runtime_reset.cpp src/runtime_sampling.cpp
    src/soc_timer.cpp src/soc_vector.cpp src/soc_cvxif.cpp src/soc_monitor.cpp
    src/handbook_order.cpp src/handbook_process.cpp src/handbook_tb.cpp src/handbook_tools.cpp
    src/semantics_rtl.cpp src/semantics_static.cpp src/semantics_time.cpp
    src/semantics_class.cpp src/semantics_sva.cpp
    src/suite_rtl.cpp src/suite_run.cpp src/suite_tools.cpp src/uvm_suite.cpp
    src/issues_rtl.cpp src/issues_task.cpp src/issues_process.cpp
    src/issues_rand.cpp src/issues_cov.cpp src/issues_sva.cpp
    src/timing.cpp src/sva.cpp src/coverage.cpp src/uvm.cpp)
# Match the pinned slang target. Inconsistent visibility can break type-erased
# option lookup on arm64 macOS, silently ignoring the top or parameter overrides.
set_target_properties(kirima-lint PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES)
if(NOT APPLE)
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
    target_link_libraries(kirima-lint PRIVATE OpenSSL::Crypto)
endif()
if(KL_WITH_TIDY)
    target_link_libraries(kirima-lint PRIVATE slang_tidy_obj_lib)
    target_include_directories(kirima-lint SYSTEM PRIVATE ${slang_SOURCE_DIR}/tools/tidy/include)
    target_compile_definitions(kirima-lint PRIVATE KL_WITH_TIDY=1)
endif()
target_link_libraries(kirima-lint PRIVATE slang::slang nlohmann_json::nlohmann_json tomlplusplus::tomlplusplus)
target_compile_features(kirima-lint PRIVATE cxx_std_20)
target_compile_definitions(kirima-lint PRIVATE
    KL_VERSION="${PROJECT_VERSION}-dev" KL_SLANG_REVISION="${SLANG_REVISION}")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(kirima-lint PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(BUILD_TESTING)
    find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
    foreach(suite IN ITEMS cli rtl tb policy optional uvm objection sva editor saved project remedies
                           coverage mixed sarif config gate review sequential paths quality cdc rtl_behavior
                           rtl_review array_pitfalls expression_pitfalls assertion_pitfalls cov_pitfalls
                           pitfall_guides uvm_contracts uvm_values uvm_sequences boolean_guard uvm_guides
                           sva_constraints sva_timing sva_endpoints sva_formal sva_guides
                           unr_case unr_toggle unr_cover unr_states unr_labels unr_guides
                           ddr_slices ddr_reset ddr_bus ddr_time ddr_decision ddr_guides
                           template_mask template_address template_readback template_clear
                           template_coverage template_dpi template_guides
                           kirima_pattern kirima_reporting kirima_adapter kirima_state kirima_guides
                           kirima_evaluation
                           series_rtl series_sva series_cov series_contract series_tb series_ams
                           series_guides verify_arith verify_edges verify_tb verify_uvm
                           verification_guides
                           runtime_loops runtime_fork runtime_random runtime_reset runtime_sampling
                           runtime_guides soc_timer soc_vector soc_cvxif soc_monitor soc_guides
                           handbook_rtl handbook_tb handbook_guides
                           semantics_rtl semantics_static semantics_time semantics_class
                           semantics_sva semantics_guides
                           suite_rtl suite_run suite_tools suite_guides
                           uvm_suite uvm_suite_guides
                            issues_rtl issues_task issues_process issues_rand issues_cov issues_sva
                            issues_guides constant_checks constant_guides)
        add_test(NAME ${suite} COMMAND ${CMAKE_COMMAND} -E env
            KL_BIN=$<TARGET_FILE:kirima-lint> KL_TIDY=$<BOOL:${KL_WITH_TIDY}>
            "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${suite}.py" -v)
    endforeach()
endif()
