find_package(OpenGL REQUIRED)
find_package(Threads REQUIRED)

function(uroko_debugger_use_cxx17 target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /std:c++17)
    else()
        target_compile_options(${target_name} PRIVATE -std=c++17)
    endif()
endfunction()

add_library(uroko_debugger_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)

target_include_directories(uroko_debugger_imgui
    PUBLIC
        ${imgui_SOURCE_DIR}
        ${imgui_SOURCE_DIR}/backends
)

target_link_libraries(uroko_debugger_imgui
    PUBLIC
        glfw
        OpenGL::GL
)

uroko_debugger_use_cxx17(uroko_debugger_imgui)

add_library(uroko_debugger_core STATIC
    debugger_core.cpp
    debugger_core.hpp
)

target_include_directories(uroko_debugger_core
    PRIVATE
        ${nlohmann_json_SOURCE_DIR}/include
)

target_link_libraries(uroko_debugger_core
    PUBLIC
        Threads::Threads
)

if(WIN32)
    target_link_libraries(uroko_debugger_core
        PUBLIC
            ws2_32
    )
endif()

uroko_debugger_use_cxx17(uroko_debugger_core)

add_executable(uroko_debugger
    debugger_app.cpp
    debugger_app.hpp
    debugger_app_internal.hpp
    debugger_panels.cpp
    debugger_refresh.cpp
    debugger_widgets.cpp
    main.cpp
)

target_link_libraries(uroko_debugger
    PRIVATE
        uroko_debugger_core
        uroko_debugger_imgui
)

uroko_debugger_use_cxx17(uroko_debugger)

if(TARGET Catch2::Catch2WithMain)
    add_executable(uroko_debugger_core_tests
        debugger_core.test.cpp
    )

    target_link_libraries(uroko_debugger_core_tests
        PRIVATE
            uroko_debugger_core
            Catch2::Catch2WithMain
    )

    uroko_debugger_use_cxx17(uroko_debugger_core_tests)

    add_test(NAME uroko_debugger_core_tests COMMAND uroko_debugger_core_tests)
    if(TARGET tests)
        add_dependencies(tests uroko_debugger_core_tests)
    endif()
endif()
