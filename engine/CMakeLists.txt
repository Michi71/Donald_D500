# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
# The LA engine: plain C++20, no JUCE dependency, testable on its own.
add_library(la_engine INTERFACE)
add_library(dd500::engine ALIAS la_engine)
target_include_directories(la_engine INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(la_engine INTERFACE cxx_std_20)
