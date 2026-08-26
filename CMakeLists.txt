cmake_minimum_required(VERSION 3.24)

project(StrataDump VERSION 0.1.0 LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "StrataDump supports Windows only.")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "StrataDump requires a 64-bit toolchain.")
endif()

if(NOT MSVC)
    message(FATAL_ERROR
        "StrataDump currently requires the MSVC-compatible Windows toolchain.")
endif()

include(FetchContent)

set(STRATA_DMA_BUILD_EXAMPLE OFF CACHE BOOL
    "Build StrataDMA's example executable" FORCE)
set(STRATA_DMA_BUILD_TESTS OFF CACHE BOOL
    "Build StrataDMA's mock test suites" FORCE)

FetchContent_Declare(
    stratadma
    GIT_REPOSITORY https://github.com/chase-irql/StrataDMA.git
    GIT_TAG 4216929c9c1bbb47880146ad676957c19c15d85e
    GIT_PROGRESS TRUE
)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    # Dear ImGui v1.92.9b.
    GIT_TAG f1cc2ae15e53a861a874c3034aae6798fde194ab
    GIT_PROGRESS TRUE
)

FetchContent_MakeAvailable(stratadma imgui)

# MemProcFS's Windows header uses NTSTATUS without including winternl.h.
# Keep this compatibility fix private to the pinned StrataDMA sources.
if(MSVC)
    target_compile_options(strata_dma PRIVATE /EHsc /FIwinternl.h)
endif()

add_library(imgui_win32_dx11 STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp"
)
add_library(StrataDump::ImGui ALIAS imgui_win32_dx11)

target_compile_features(imgui_win32_dx11 PUBLIC cxx_std_17)
target_compile_definitions(imgui_win32_dx11 PRIVATE
    NOMINMAX
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
)
target_include_directories(imgui_win32_dx11 PUBLIC "${imgui_SOURCE_DIR}")
target_link_libraries(imgui_win32_dx11 PUBLIC d3d11 dxgi)
set_target_properties(imgui_win32_dx11 PROPERTIES FOLDER Dependencies)

add_executable(StrataDump WIN32
    src/main.cpp
    src/AppTypes.cpp
    src/AppTypes.h
    src/DmaWorker.cpp
    src/DmaWorker.h
    src/Platform.cpp
    src/Platform.h
    src/Ui.cpp
    src/Ui.h
)

target_compile_features(StrataDump PRIVATE cxx_std_17)
target_compile_definitions(StrataDump PRIVATE
    NOMINMAX
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
)
target_link_libraries(StrataDump PRIVATE
    StrataDMA::StrataDMA
    StrataDump::ImGui
    comdlg32
    d3d11
    delayimp
    dwmapi
    dxgi
)

if(MSVC)
    target_compile_options(StrataDump PRIVATE /EHsc /W4 /permissive- /utf-8)
    target_link_options(StrataDump PRIVATE
        /DELAYLOAD:vmm.dll
        /DELAYLOAD:leechcore.dll
    )
endif()

set(STRATADUMP_INFO_DB
    "${stratadma_SOURCE_DIR}/StrataDMA/StrataDMA/StrataDMA/deps/info.db")
add_custom_command(TARGET StrataDump POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${STRATADUMP_INFO_DB}"
        "$<TARGET_FILE_DIR:StrataDump>/info.db"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/LICENSE"
        "$<TARGET_FILE_DIR:StrataDump>/LICENSE"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
        "$<TARGET_FILE_DIR:StrataDump>/THIRD_PARTY_NOTICES.md"
    COMMAND "${CMAKE_COMMAND}" -E make_directory
        "$<TARGET_FILE_DIR:StrataDump>/licenses"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/LICENSES/GPL-3.0.txt"
        "$<TARGET_FILE_DIR:StrataDump>/licenses/GPL-3.0.txt"
    COMMENT "Copying runtime data and license notices"
)

include(CTest)

if(BUILD_TESTING)
    add_executable(StrataDumpTests
        tests/AppTypesTests.cpp
        src/AppTypes.cpp
        src/AppTypes.h
    )
    target_compile_features(StrataDumpTests PRIVATE cxx_std_17)
    target_include_directories(StrataDumpTests PRIVATE src)
    target_compile_definitions(StrataDumpTests PRIVATE
        NOMINMAX
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
    )
    if(MSVC)
        target_compile_options(StrataDumpTests PRIVATE
            /EHsc /W4 /permissive- /utf-8)
    endif()
    add_test(NAME StrataDump.AppTypes COMMAND StrataDumpTests)
endif()
