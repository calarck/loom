cmake_minimum_required(VERSION 3.24)

project(Loom VERSION 0.1.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTORCC ON)

# conda-forge packages on Windows are built against the release CRT (/MD);
# keep Debug builds compatible instead of mixing them with /MDd.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Concurrent Core5Compat LinguistTools Network Sql Test Widgets)
find_package(Catch2 3 REQUIRED)
find_package(tomlplusplus CONFIG REQUIRED)
find_package(ZLIB QUIET)
if(NOT ZLIB_FOUND)
    find_path(LOOM_ZLIB_INCLUDE_DIR NAMES zlib.h
        HINTS "$ENV{CONDA_PREFIX}/include" "$ENV{CONDA_PREFIX}/Library/include"
              "${CMAKE_PREFIX_PATH}/include" "${CMAKE_PREFIX_PATH}/Library/include")
    if(NOT LOOM_ZLIB_INCLUDE_DIR)
        set(LOOM_ZLIB_INCLUDE_DIR "${ZLIB_INCLUDE_DIR}")
    endif()

    find_library(LOOM_ZLIB_LIBRARY NAMES z zlib zlibstatic
        HINTS "$ENV{CONDA_PREFIX}/lib" "$ENV{CONDA_PREFIX}/Library/lib"
              "${CMAKE_PREFIX_PATH}/lib" "${CMAKE_PREFIX_PATH}/Library/lib")
    if(NOT LOOM_ZLIB_LIBRARY)
        find_file(LOOM_ZLIB_LIBRARY NAMES libz.so.1 libz.1.dylib zlib1.dll
            HINTS "$ENV{CONDA_PREFIX}/lib" "${CMAKE_PREFIX_PATH}/lib")
    endif()

    if(LOOM_ZLIB_LIBRARY AND LOOM_ZLIB_INCLUDE_DIR)
        add_library(ZLIB::ZLIB UNKNOWN IMPORTED)
        set_target_properties(ZLIB::ZLIB PROPERTIES
            IMPORTED_LOCATION "${LOOM_ZLIB_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${LOOM_ZLIB_INCLUDE_DIR}")
        if(LOOM_ZLIB_INCLUDE_DIR STREQUAL "/usr/include")
            set(LOOM_ZLIB_EXTRA_INCLUDE -idirafter /usr/include)
        endif()
    endif()
endif()
if(NOT TARGET ZLIB::ZLIB)
    message(FATAL_ERROR "zlib was not found")
endif()
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(LIBVTERM QUIET IMPORTED_TARGET vterm)
endif()

if(LIBVTERM_FOUND)
    set(LOOM_VTERM_TARGET PkgConfig::LIBVTERM)
else()
    find_path(VTERM_INCLUDE_DIR NAMES vterm.h
        HINTS "$ENV{CONDA_PREFIX}/include" "$ENV{CONDA_PREFIX}/Library/include"
              "${CMAKE_PREFIX_PATH}/include" "${CMAKE_PREFIX_PATH}/Library/include")
    find_library(VTERM_LIBRARY NAMES vterm
        HINTS "$ENV{CONDA_PREFIX}/lib" "$ENV{CONDA_PREFIX}/Library/lib"
              "${CMAKE_PREFIX_PATH}/lib" "${CMAKE_PREFIX_PATH}/Library/lib")
    if(NOT VTERM_INCLUDE_DIR OR NOT VTERM_LIBRARY)
        message(FATAL_ERROR
            "libvterm not found. Install it with conda/vcpkg, or set VTERM_INCLUDE_DIR and VTERM_LIBRARY.")
    endif()
    add_library(loom-vterm UNKNOWN IMPORTED)
    set_target_properties(loom-vterm PROPERTIES
        IMPORTED_LOCATION "${VTERM_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${VTERM_INCLUDE_DIR}"
    )
    set(LOOM_VTERM_TARGET loom-vterm)
endif()

qt_standard_project_setup()

# ---------------------------------------------------------------------------
# Tree-sitter runtime and grammars (vendored from PyPI / npm sdists)
# ---------------------------------------------------------------------------

add_library(tree-sitter STATIC
    third_party/tree-sitter/src/alloc.c
    third_party/tree-sitter/src/get_changed_ranges.c
    third_party/tree-sitter/src/language.c
    third_party/tree-sitter/src/lexer.c
    third_party/tree-sitter/src/node.c
    third_party/tree-sitter/src/parser.c
    third_party/tree-sitter/src/query.c
    third_party/tree-sitter/src/stack.c
    third_party/tree-sitter/src/subtree.c
    third_party/tree-sitter/src/tree.c
    third_party/tree-sitter/src/tree_cursor.c
    third_party/tree-sitter/src/wasm_store.c
)
target_include_directories(tree-sitter PUBLIC third_party/tree-sitter/include)

function(loom_add_grammar target lang)
    add_library(${target} STATIC third_party/tree-sitter-${lang}/src/parser.c)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tree-sitter-${lang}/src/scanner.c")
        target_sources(${target} PRIVATE third_party/tree-sitter-${lang}/src/scanner.c)
    endif()
    target_include_directories(${target} PRIVATE third_party/tree-sitter-grammars/include)
    target_link_libraries(${target} PRIVATE tree-sitter)
endfunction()

loom_add_grammar(ts-grammar-cpp cpp)
# The C++ grammar was generated for ABI 14; its compatibility header restores
# the old field names while keeping the current struct layout.
target_include_directories(ts-grammar-cpp BEFORE PRIVATE third_party/tree-sitter-cpp/include)
loom_add_grammar(ts-grammar-python python)
loom_add_grammar(ts-grammar-javascript javascript)
loom_add_grammar(ts-grammar-java java)
# tree-sitter-java is generated for ABI 14 and uses the pre-ABI-15 field names;
# its compatibility header restores them.
target_include_directories(ts-grammar-java BEFORE PRIVATE third_party/tree-sitter-java/include)

foreach(target tree-sitter ts-grammar-cpp ts-grammar-python ts-grammar-javascript ts-grammar-java)
    if(MSVC)
        target_compile_options(${target} PRIVATE /w)
    else()
        target_compile_options(${target} PRIVATE -w)
    endif()
endforeach()

# ---------------------------------------------------------------------------
# Application library
# ---------------------------------------------------------------------------

add_library(loom_lib STATIC
    src/acp/AcpClient.cpp
    src/acp/AcpClient.h
    src/acp/AcpPanel.cpp
    src/acp/AcpPanel.h
    src/acp/AgentChatView.cpp
    src/acp/AgentChatView.h
    src/acp/AgentTask.cpp
    src/acp/AgentTask.h
    src/acp/AgentTaskStore.cpp
    src/acp/AgentTaskStore.h
    src/core/EditorTypes.h
    src/core/ConflictParser.cpp
    src/core/ConflictParser.h
    src/core/DiffParser.cpp
    src/core/DiffParser.h
    src/core/LanguageDetector.cpp
    src/core/LanguageDetector.h
    src/core/LinkParser.cpp
    src/core/LinkParser.h
    src/core/LineChanges.cpp
    src/core/LineChanges.h
    src/core/LargeFileBuffer.cpp
    src/core/LargeFileBuffer.h
    src/core/JavaRuntime.cpp
    src/core/JavaRuntime.h
    src/core/MavenRuntime.cpp
    src/core/MavenRuntime.h
    src/core/NodeRuntime.cpp
    src/core/NodeRuntime.h
    src/core/PathFilter.cpp
    src/core/PathFilter.h
    src/dap/DapClient.cpp
    src/dap/DapClient.h
    src/dap/DebugPanel.cpp
    src/dap/DebugPanel.h
    src/editor/CodeEditor.cpp
    src/editor/CodeEditor.h
    src/editor/EditorArea.cpp
    src/editor/EditorArea.h
    src/editor/EditorAreaContainer.cpp
    src/editor/EditorAreaContainer.h
    src/editor/EditorTabBar.cpp
    src/editor/EditorTabBar.h
    src/editor/FindReplaceBar.cpp
    src/editor/FindReplaceBar.h
    src/editor/SyntaxLanguage.cpp
    src/editor/SyntaxLanguage.h
    src/editor/TreeSitterHighlighter.cpp
    src/editor/TreeSitterHighlighter.h
    src/java/ClassFile.cpp
    src/java/ClassFile.h
    src/java/JavaIndex.cpp
    src/java/JavaIndex.h
    src/java/JavaNavigator.cpp
    src/java/JavaNavigator.h
    src/java/JavaProject.cpp
    src/java/JavaProject.h
    src/java/JavaService.cpp
    src/java/JavaService.h
    src/java/JavaSourceFile.cpp
    src/java/JavaSourceFile.h
    src/java/JavaTypes.h
    src/java/ZipArchive.cpp
    src/java/ZipArchive.h
    src/keymap/ActionRegistry.cpp
    src/keymap/ActionRegistry.h
    src/lsp/ArchiveExtractor.cpp
    src/lsp/ArchiveExtractor.h
    src/lsp/JsonRpcTransport.cpp
    src/lsp/JsonRpcTransport.h
    src/lsp/LanguageServerInstaller.cpp
    src/lsp/LanguageServerInstaller.h
    src/lsp/LspClient.cpp
    src/lsp/LspClient.h
    src/lsp/LspManager.cpp
    src/lsp/LspManager.h
    src/lsp/Uri.cpp
    src/lsp/Uri.h
    src/mcp/McpServer.cpp
    src/mcp/McpServer.h
    src/mcp/McpHttpServer.cpp
    src/mcp/McpHttpServer.h
    src/mcp/McpService.cpp
    src/mcp/McpService.h
    src/mcp/McpStdioBridge.cpp
    src/mcp/McpStdioBridge.h
    src/mcp/McpWorkspace.cpp
    src/mcp/McpWorkspace.h
    src/notifications/NotificationService.cpp
    src/notifications/NotificationService.h
    src/notifications/NotificationsPanel.cpp
    src/notifications/NotificationsPanel.h
    src/plugin/PluginHost.cpp
    src/plugin/PluginHost.h
    src/plugin/PluginManager.cpp
    src/plugin/PluginManager.h
    src/plugin/PluginToolWindowWidget.cpp
    src/plugin/PluginToolWindowWidget.h
    src/plugin/WasmPluginHost.cpp
    src/plugin/WasmPluginHost.h
    src/run/RunConfigurationDialog.cpp
    src/run/RunConfigurationDialog.h
    src/run/RunPanel.cpp
    src/run/RunPanel.h
    src/run/RunService.cpp
    src/run/RunService.h
    src/search/SearchEverywhereDialog.cpp
    src/search/SearchEverywhereDialog.h
    src/search/SearchPanel.cpp
    src/search/SearchPanel.h
    src/search/SearchService.cpp
    src/search/SearchService.h
    src/settings/Settings.cpp
    src/settings/Settings.h
    src/terminal/PtyProcess.cpp
    src/terminal/PtyProcess.h
    src/terminal/TerminalPanel.cpp
    src/terminal/TerminalPanel.h
    src/terminal/TerminalView.cpp
    src/terminal/TerminalView.h
    src/terminal/VtScreen.cpp
    src/terminal/VtScreen.h
    src/update/UpdateChecker.cpp
    src/update/UpdateChecker.h
    src/vcs/CommitGraph.cpp
    src/vcs/CommitGraph.h
    src/vcs/CommitGraphList.cpp
    src/vcs/CommitGraphList.h
    src/vcs/CommitMessageDialog.cpp
    src/vcs/CommitMessageDialog.h
    src/vcs/DiffHighlighter.cpp
    src/vcs/DiffHighlighter.h
    src/vcs/DiffViewer.cpp
    src/vcs/DiffViewer.h
    src/vcs/GitBranchModel.cpp
    src/vcs/GitBranchModel.h
    src/vcs/GitBranchWidget.cpp
    src/vcs/GitBranchWidget.h
    src/vcs/GitBranchesPopup.cpp
    src/vcs/GitBranchesPopup.h
    src/vcs/GitPanel.cpp
    src/vcs/GitPanel.h
    src/vcs/GitPushDialog.cpp
    src/vcs/GitPushDialog.h
    src/vcs/GitCloneDialog.cpp
    src/vcs/GitCloneDialog.h
    src/vcs/GitCredentialDialog.cpp
    src/vcs/GitCredentialDialog.h
    src/vcs/GitCredentials.cpp
    src/vcs/GitCredentials.h
    src/vcs/GitService.cpp
    src/vcs/GitService.h
    src/vcs/DiffReviewDialog.cpp
    src/vcs/DiffReviewDialog.h
    src/vcs/ConflictResolutionDialog.cpp
    src/vcs/ConflictResolutionDialog.h
    src/workbench/MainWindow.cpp
    src/workbench/MainWindow.h
    src/workbench/LayoutManagerDialog.cpp
    src/workbench/LayoutManagerDialog.h
    src/workbench/SettingsDialog.cpp
    src/workbench/SettingsDialog.h
    src/workbench/PythonInterpreterDialog.cpp
    src/workbench/PythonInterpreterDialog.h
    src/workbench/RecentProjectsMenu.cpp
    src/workbench/RecentProjectsMenu.h
    src/workbench/Theme.cpp
    src/workbench/Theme.h
    src/workbench/BreadcrumbBar.cpp
    src/workbench/BreadcrumbBar.h
    src/workbench/CompactItemDelegate.cpp
    src/workbench/CompactItemDelegate.h
    src/workbench/IconRegistry.cpp
    src/workbench/IconRegistry.h
    src/workbench/Motion.cpp
    src/workbench/Motion.h
    src/workbench/ProjectFileSystemModel.cpp
    src/workbench/ProjectFileSystemModel.h
    src/workbench/ThemeImporter.cpp
    src/workbench/ThemeImporter.h
    src/workbench/ToolWindowTabWidget.cpp
    src/workbench/ToolWindowTabWidget.h
    src/workbench/StripeButton.cpp
    src/workbench/StripeButton.h
    src/workbench/ToolWindowHeader.cpp
    src/workbench/ToolWindowHeader.h
    src/workbench/ToolWindowMime.h
    src/workbench/ToolWindowStripe.cpp
    src/workbench/ToolWindowStripe.h
    src/workbench/WelcomeWidget.cpp
    src/workbench/WelcomeWidget.h
    src/workbench/components/LinkTextEdit.cpp
    src/workbench/components/LinkTextEdit.h
    src/workbench/components/Ui.cpp
    src/workbench/components/Ui.h
)

if(LOOM_ZLIB_EXTRA_INCLUDE)
    target_compile_options(loom_lib PRIVATE ${LOOM_ZLIB_EXTRA_INCLUDE})
endif()

target_include_directories(loom_lib PUBLIC src)
target_link_libraries(loom_lib PUBLIC
    Qt6::Widgets
    Qt6::Concurrent
    Qt6::Network
    Qt6::Sql
    Qt6::Core5Compat
    ZLIB::ZLIB
    ${LOOM_VTERM_TARGET}
    tomlplusplus::tomlplusplus
    tree-sitter
    ts-grammar-cpp
    ts-grammar-python
    ts-grammar-javascript
    ts-grammar-java
)

if(UNIX AND NOT APPLE)
    target_link_libraries(loom_lib PRIVATE util)
endif()

if(WIN32)
    target_compile_definitions(loom_lib PRIVATE _WIN32_WINNT=0x0A00)
endif()

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------

qt_add_executable(loom
    src/app/CrashHandler.cpp
    src/app/CrashHandler.h
    src/app/main.cpp
    resources/resources.qrc
)
target_link_libraries(loom PRIVATE loom_lib)

qt_add_translations(loom
    TS_FILES resources/translations/loom_zh_CN.ts
    SOURCES src
    RESOURCE_PREFIX "/i18n"
)

set_target_properties(loom PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)

include(GNUInstallDirs)
install(TARGETS loom
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

option(LOOM_DEPLOY_QT "Bundle Qt libraries with the build using platform tools" OFF)
if(LOOM_DEPLOY_QT)
    if(WIN32)
        find_program(WINDEPLOYQT_EXECUTABLE windeployqt)
        if(WINDEPLOYQT_EXECUTABLE)
            add_custom_command(TARGET loom POST_BUILD
                COMMAND "${WINDEPLOYQT_EXECUTABLE}" --no-translations "$<TARGET_FILE:loom>"
            )
        endif()

        # The installer and the portable ZIP are built from the install tree,
        # so the runtime DLLs the executable links against (vterm, zlib, ...)
        # have to be installed there as well. windeployqt only fills the build
        # directory and only handles Qt itself. Resolve dependencies from an
        # isolated copy of the executable, because windeployqt already placed
        # Qt DLLs next to the build-tree binary, and conda's Qt runtime DLLs
        # (including vterm/zlib/ICU) live in ${QT6_INSTALL_PREFIX}/bin rather
        # than in QT6_INSTALL_BINS (lib/qt6/bin).
        set(loom_runtime_probe_dir "${CMAKE_BINARY_DIR}/loom-runtime-probe")
        install(CODE "
            if(POLICY CMP0207)
                cmake_policy(SET CMP0207 NEW)
            endif()
            file(REMOVE_RECURSE \"${loom_runtime_probe_dir}\")
            file(MAKE_DIRECTORY \"${loom_runtime_probe_dir}\")
            file(COPY \"\$<TARGET_FILE:loom>\" DESTINATION \"${loom_runtime_probe_dir}\")
            file(GET_RUNTIME_DEPENDENCIES
                EXECUTABLES \"${loom_runtime_probe_dir}/\$<TARGET_FILE_NAME:loom>\"
                RESOLVED_DEPENDENCIES_VAR loom_runtime_deps
                UNRESOLVED_DEPENDENCIES_VAR loom_unresolved_deps
                DIRECTORIES \"${QT6_INSTALL_PREFIX}/bin\"
                PRE_EXCLUDE_REGEXES \"api-ms-.*\" \"ext-ms-.*\" \"HvsiFileTrust.dll\"
                POST_EXCLUDE_REGEXES \".*[Ww][Ii][Nn][Dd][Oo][Ww][Ss]/[Ss][Yy][Ss][Tt][Ee][Mm]32/.*\"
            )
            file(REMOVE_RECURSE \"${loom_runtime_probe_dir}\")
            foreach(dep \${loom_runtime_deps})
                file(INSTALL DESTINATION \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}\"
                     TYPE SHARED_LIBRARY FILES \"\${dep}\")
            endforeach()
            foreach(dep \${loom_unresolved_deps})
                message(WARNING \"Unresolved runtime dependency: \${dep}\")
            endforeach()
        ")
    elseif(APPLE)
        find_program(MACDEPLOYQT_EXECUTABLE macdeployqt)
        if(MACDEPLOYQT_EXECUTABLE)
            add_custom_command(TARGET loom POST_BUILD
                COMMAND "${MACDEPLOYQT_EXECUTABLE}" "$<TARGET_BUNDLE_DIR:loom>" -always-overwrite
            )
        endif()
    endif()

    # Deploy Qt into the install tree too: CPack packages the install tree,
    # while the post-build steps above only populate the build directory.
    qt_generate_deploy_app_script(
        TARGET loom
        OUTPUT_SCRIPT LOOM_DEPLOY_SCRIPT
        NO_UNSUPPORTED_PLATFORM_ERROR
    )
    install(SCRIPT ${LOOM_DEPLOY_SCRIPT})
endif()

# ---------------------------------------------------------------------------
# Packaging
# ---------------------------------------------------------------------------

set(CPACK_PACKAGE_NAME "Loom")
set(CPACK_PACKAGE_VENDOR "Loom IDE contributors")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Native Qt/C++ IDE with an IDEA-style workbench")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_PACKAGE_FILE_NAME "loom-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}/packages")

option(LOOM_NATIVE_PACKAGING "Enable platform-native installers (NSIS, DragNDrop, DEB)" OFF)
if(LOOM_NATIVE_PACKAGING)
    if(WIN32)
        set(CPACK_GENERATOR "NSIS;ZIP")
    elseif(APPLE)
        set(CPACK_GENERATOR "DragNDrop;TGZ")
    else()
        set(CPACK_GENERATOR "DEB;TGZ")
        set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Loom IDE contributors")
        set(CPACK_DEBIAN_PACKAGE_SECTION "devel")
    endif()
else()
    set(CPACK_GENERATOR "TGZ")
endif()

# Ship the MSVC runtime with Windows packages so users do not have to install
# the Visual C++ redistributable.
if(WIN32)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
    include(InstallRequiredSystemLibraries)
endif()

include(CPack)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------

enable_testing()

# The mock language servers and agents used by the tests are Python scripts.
# On Windows the interpreter is python.exe; python3.exe is usually only the
# Microsoft Store alias, which never starts a real process.
if(WIN32)
    set(LOOM_TEST_PYTHON "python")
else()
    set(LOOM_TEST_PYTHON "python3")
endif()

# windeployqt only deploys qwindows.dll. Qt hangs on Windows when
# QT_QPA_PLATFORM names a plugin it cannot find, so point the GUI tests at
# the plugin directory of the Qt installation.
if(WIN32)
    set(LOOM_TEST_PLATFORM_ENV
        "QT_QPA_PLATFORM=offscreen"
        "QT_QPA_PLATFORM_PLUGIN_PATH=${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}/platforms")
else()
    set(LOOM_TEST_PLATFORM_ENV "QT_QPA_PLATFORM=offscreen")
endif()

add_executable(loom_unit_tests
    tests/unit/test_archive.cpp
    tests/unit/test_language_detector.cpp
    tests/unit/test_line_changes.cpp
    tests/unit/test_java_runtime.cpp
    tests/unit/test_link_parser.cpp
    tests/unit/test_maven_runtime.cpp
    tests/unit/test_node_runtime.cpp
    tests/unit/test_settings.cpp
    tests/unit/test_syntax.cpp
    tests/unit/test_uri.cpp
    resources/resources.qrc
)
target_link_libraries(loom_unit_tests PRIVATE loom_lib Catch2::Catch2WithMain)
add_test(NAME loom_unit_tests COMMAND loom_unit_tests)

add_executable(loom_java_tests
    tests/unit/test_java_model.cpp
    tests/unit/test_java_navigator.cpp
)
target_link_libraries(loom_java_tests PRIVATE loom_lib Catch2::Catch2WithMain)
target_compile_definitions(loom_java_tests PRIVATE
    TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
)
add_test(NAME loom_java_tests COMMAND loom_java_tests)

add_executable(loom_lsp_tests
    tests/ui/test_lsp_client.cpp
)
target_link_libraries(loom_lsp_tests PRIVATE loom_lib Qt6::Test)
target_compile_definitions(loom_lsp_tests PRIVATE
    TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
    TEST_PYTHON_EXECUTABLE="${LOOM_TEST_PYTHON}"
)
add_test(NAME loom_lsp_tests COMMAND loom_lsp_tests)

add_executable(loom_acp_tests
    tests/ui/test_acp_client.cpp
)
target_link_libraries(loom_acp_tests PRIVATE loom_lib Qt6::Test)
target_compile_definitions(loom_acp_tests PRIVATE
    TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
    TEST_PYTHON_EXECUTABLE="${LOOM_TEST_PYTHON}"
)
add_test(NAME loom_acp_tests COMMAND loom_acp_tests)

add_executable(loom_acp_chat_tests
    tests/ui/test_agent_chat_view.cpp
)
target_link_libraries(loom_acp_chat_tests PRIVATE loom_lib Qt6::Test)
add_test(NAME loom_acp_chat_tests COMMAND loom_acp_chat_tests)
set_tests_properties(loom_acp_chat_tests PROPERTIES ENVIRONMENT "${LOOM_TEST_PLATFORM_ENV}")

add_executable(loom_dap_tests
    tests/ui/test_dap_client.cpp
)
target_link_libraries(loom_dap_tests PRIVATE loom_lib Qt6::Test)
target_compile_definitions(loom_dap_tests PRIVATE
    TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
    TEST_PYTHON_EXECUTABLE="${LOOM_TEST_PYTHON}"
)
add_test(NAME loom_dap_tests COMMAND loom_dap_tests)

add_executable(loom_git_tests
    tests/ui/test_git_service.cpp
)
target_link_libraries(loom_git_tests PRIVATE loom_lib Qt6::Test)
add_test(NAME loom_git_tests COMMAND loom_git_tests)

add_executable(loom_git_branch_widget_tests
    tests/ui/test_git_branch_widget.cpp
)
target_link_libraries(loom_git_branch_widget_tests PRIVATE loom_lib Qt6::Test)
add_test(NAME loom_git_branch_widget_tests COMMAND loom_git_branch_widget_tests)
set_tests_properties(loom_git_branch_widget_tests PROPERTIES ENVIRONMENT "${LOOM_TEST_PLATFORM_ENV}")

add_executable(loom_git_gutter_tests
    tests/ui/test_git_gutter.cpp
)
target_link_libraries(loom_git_gutter_tests PRIVATE loom_lib Qt6::Test)
add_test(NAME loom_git_gutter_tests COMMAND loom_git_gutter_tests)
set_tests_properties(loom_git_gutter_tests PROPERTIES ENVIRONMENT "${LOOM_TEST_PLATFORM_ENV}")

add_executable(loom_node_debug_tests
    tests/ui/test_node_debug.cpp
)
target_link_libraries(loom_node_debug_tests PRIVATE loom_lib Qt6::Test)
target_compile_definitions(loom_node_debug_tests PRIVATE
    TEST_RESOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources"
)
add_test(NAME loom_node_debug_tests COMMAND loom_node_debug_tests)

add_executable(loom_terminal_tests
    tests/ui/test_vt_screen.cpp
)
target_link_libraries(loom_terminal_tests PRIVATE loom_lib Qt6::Test)
add_test(NAME loom_terminal_tests COMMAND loom_terminal_tests)
set_tests_properties(loom_terminal_tests PROPERTIES ENVIRONMENT "${LOOM_TEST_PLATFORM_ENV}")

add_executable(loom_run_tests
    tests/ui/test_run_service.cpp
)
target_link_libraries(loom_run_tests PRIVATE loom_lib Qt6::Test)
add_test(NAME loom_run_tests COMMAND loom_run_tests)
set_tests_properties(loom_run_tests PROPERTIES ENVIRONMENT "${LOOM_TEST_PLATFORM_ENV}")

add_executable(loom_mcp_tests
    tests/ui/test_mcp_server.cpp
)
target_link_libraries(loom_mcp_tests PRIVATE loom_lib Qt6::Test)
add_test(NAME loom_mcp_tests COMMAND loom_mcp_tests)

add_executable(loom_mcp_http_tests
    tests/ui/test_mcp_http.cpp
)
target_link_libraries(loom_mcp_http_tests PRIVATE loom_lib Qt6::Test)
add_test(NAME loom_mcp_http_tests COMMAND loom_mcp_http_tests)

add_executable(loom_search_tests
    tests/ui/test_search_service.cpp
)
target_link_libraries(loom_search_tests PRIVATE loom_lib Qt6::Test)
add_test(NAME loom_search_tests COMMAND loom_search_tests)

add_executable(loom_plugin_tests
    tests/ui/test_plugin_host.cpp
)
target_link_libraries(loom_plugin_tests PRIVATE loom_lib Qt6::Test)
target_compile_definitions(loom_plugin_tests PRIVATE
    TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
    TEST_PYTHON_EXECUTABLE="${LOOM_TEST_PYTHON}"
)
add_test(NAME loom_plugin_tests COMMAND loom_plugin_tests)

add_executable(loom_editor_bench
    tests/bench/editor_bench.cpp
)
target_link_libraries(loom_editor_bench PRIVATE loom_lib)
add_test(NAME loom_editor_bench COMMAND loom_editor_bench --check)
set_tests_properties(loom_editor_bench PROPERTIES ENVIRONMENT "${LOOM_TEST_PLATFORM_ENV}")

add_executable(loom_ui_tests
    tests/ui/test_editor_area.cpp
    resources/resources.qrc
)
target_link_libraries(loom_ui_tests PRIVATE loom_lib Qt6::Test)
add_test(NAME loom_ui_tests COMMAND loom_ui_tests)
set_tests_properties(loom_ui_tests PROPERTIES ENVIRONMENT "${LOOM_TEST_PLATFORM_ENV}")
