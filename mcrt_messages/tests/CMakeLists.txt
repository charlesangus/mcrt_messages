# Copyright 2023-2024 DreamWorks Animation LLC
# SPDX-License-Identifier: Apache-2.0

set(target mcrt_messages_tests)

add_executable(${target} TestDeepFrame.cc)

target_link_libraries(${target}
    PRIVATE
        ${PROJECT_NAME}::mcrt_messages
)

McrtMessages_cxx_compile_definitions(${target})
McrtMessages_cxx_compile_features(${target})
McrtMessages_cxx_compile_options(${target})
McrtMessages_link_options(${target})

add_test(NAME ${target} COMMAND ${target})
