cmake_minimum_required(VERSION 3.20)
project(gality CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============================================================================
# 建置模式：Develop 或 Product
# ============================================================================
option(GALITY_DEV_BUILD "Build with debug tools enabled" ON)

if (GALITY_DEV_BUILD)
    message(STATUS "=== Building DEVELOP version (debug tools enabled) ===")
    add_compile_definitions(GALITY_DEV_BUILD)
else()
    message(STATUS "=== Building PRODUCT version (debug tools disabled) ===")
endif()

# ============================================================================
# 平台特定設定
# ============================================================================
if (MSVC)
    add_compile_options(/utf-8)

    if (GALITY_DEV_BUILD)
        add_compile_options(/W4)
    else()
        add_compile_options(/W3 /O2)
    endif()
elseif (APPLE)
    add_compile_options(-Wall -Wextra)
    if (GALITY_DEV_BUILD)
        add_compile_options(-O1 -g)
    else()
        add_compile_options(-O3)
    endif()
elseif (EMSCRIPTEN)
    add_compile_options(-Wall -Wextra -O3)
endif()

# ============================================================================
# 尋找依賴
# ============================================================================
find_package(SFML 3 COMPONENTS Graphics Audio Window System REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

# ============================================================================
# 收集原始碼
# ============================================================================
file(GLOB_RECURSE SOURCES "src/*.cpp")
if (APPLE AND NOT EMSCRIPTEN)
    list(APPEND SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/core/MacDisplay.mm")
endif()

# ============================================================================
# FX Registry：收集 src/fx/*.hpp 模組並產生 fx_modules.hpp
# 新增模組只需放入 src/fx/，不需修改任何引擎檔案。
# CONFIGURE_DEPENDS 會在新增/移除 .hpp 時自動重新設定建置。
# ============================================================================
file(GLOB FX_MODULE_HEADERS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/fx/*.hpp")
set(GALITY_FX_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
execute_process(
    COMMAND "${CMAKE_COMMAND}"
        "-DFX_DIR=${CMAKE_CURRENT_SOURCE_DIR}/src/fx"
        "-DOUTPUT=${GALITY_FX_GENERATED_DIR}/fx_modules.hpp"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/generate_fx_modules.cmake"
    RESULT_VARIABLE GALITY_FX_GEN_RESULT
)
if(NOT GALITY_FX_GEN_RESULT EQUAL 0)
    message(FATAL_ERROR "Failed to generate fx_modules.hpp")
endif()
message(STATUS "FX Registry headers: ${FX_MODULE_HEADERS}")

# ============================================================================
# Windows Resources（icon + version info）
# ============================================================================
if (WIN32 AND NOT EMSCRIPTEN)
    set(APP_RESOURCES "${CMAKE_CURRENT_SOURCE_DIR}/resources.rc")
endif()

add_executable(${PROJECT_NAME} ${SOURCES} ${APP_RESOURCES})

target_include_directories(${PROJECT_NAME} PRIVATE src "${GALITY_FX_GENERATED_DIR}")

target_link_libraries(${PROJECT_NAME} PRIVATE
    SFML::Graphics
    SFML::Audio
    SFML::Window
    SFML::System
    nlohmann_json::nlohmann_json
)

if (APPLE AND NOT EMSCRIPTEN)
    find_library(APPKIT_FRAMEWORK AppKit REQUIRED)
    target_link_libraries(${PROJECT_NAME} PRIVATE ${APPKIT_FRAMEWORK})
endif()

# ============================================================================
# Emscripten 設定
# ============================================================================
if (EMSCRIPTEN)
    set_target_properties(${PROJECT_NAME} PROPERTIES
        SUFFIX ".html"
        LINK_FLAGS "-s USE_SDL=2 \
                    -s USE_SDL_IMAGE=2 \
                    -s USE_SDL_MIXER=2 \
                    -s USE_FREETYPE=1 \
                    -s USE_LIBPNG=1 \
                    -s USE_OGG=1 \
                    -s USE_VORBIS=1 \
                    -s USE_FLAC=1 \
                    -s ALLOW_MEMORY_GROWTH=1 \
                    -s INITIAL_MEMORY=256MB \
                    -s MAXIMUM_MEMORY=2GB \
                    -s ASYNCIFY=1 \
                    -s ASSERTIONS=0 \
                    -s EXPORTED_RUNTIME_METHODS=['ccall','cwrap','FS'] \
                    -s EXPORTED_FUNCTIONS=['_main'] \
                    --preload-file assets@/assets \
                    --preload-file data.pak@/data.pak \
                    -O3"
    )
endif()

# ============================================================================
# macOS：App Bundle / 資源 / rpath
# ============================================================================
if (APPLE AND NOT EMSCRIPTEN)
    # 最低系統版本（預設 11.0）
    if (NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version" FORCE)
    endif()

    # 讓 bundle 內 dylib 可透過 @executable_path/../Frameworks 解析
    set_target_properties(${PROJECT_NAME} PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE
        INSTALL_RPATH "@executable_path/../Frameworks"
    )

    set(GALITY_BUNDLE_IDENTIFIER "com.gality.engine")
    set(GALITY_APP_VERSION "0.3.0")

    if (GALITY_DEV_BUILD)
        # 開發版：維持原本的扁平二進位 + 鬆散 assets 目錄
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets"
        )
    else()
        # 發行版：產生 Gality.app
        set_target_properties(${PROJECT_NAME} PROPERTIES
            MACOSX_BUNDLE TRUE
            OUTPUT_NAME "Gality"
            MACOSX_BUNDLE_BUNDLE_NAME "Gality"
            MACOSX_BUNDLE_GUI_IDENTIFIER "${GALITY_BUNDLE_IDENTIFIER}"
            MACOSX_BUNDLE_BUNDLE_VERSION "${GALITY_APP_VERSION}"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${GALITY_APP_VERSION}"
        )

        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/Info.plist.in"
            "${CMAKE_CURRENT_BINARY_DIR}/Gality-Info.plist"
            @ONLY
        )
        set_target_properties(${PROJECT_NAME} PROPERTIES
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/Gality-Info.plist"
        )

        # 資源：data.pak 與圖示（若於 configure 時已存在，由 build 時放入 Resources）
        if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/data.pak")
            set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/data.pak"
                PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
            target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/data.pak")
        endif()
        if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/Gality.icns")
            set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/Gality.icns"
                PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
            target_sources(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/packaging/macos/Gality.icns")
        endif()
    endif()
endif()