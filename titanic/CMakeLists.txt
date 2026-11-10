# titanic — modern OpenGL 4.6 vertical-slice renderer (T-48 teaser)
# Built as a separate target next to the legacy wrecklight prototype.

set(TITANIC_DIR ${CMAKE_CURRENT_SOURCE_DIR})

file(GLOB_RECURSE TITANIC_TARGET_SOURCES CONFIGURE_DEPENDS
    ${TITANIC_DIR}/engine/*.cpp
    ${TITANIC_DIR}/scene/*.cpp
    ${TITANIC_DIR}/app/*.cpp)

set(TITANIC_THIRD_PARTY
    ${TITANIC_DIR}/third_party/glad/src/gl.c
    ${TITANIC_DIR}/third_party/stb/stb_impl.c
    ${TITANIC_DIR}/third_party/imgui/imgui.cpp
    ${TITANIC_DIR}/third_party/imgui/imgui_draw.cpp
    ${TITANIC_DIR}/third_party/imgui/imgui_tables.cpp
    ${TITANIC_DIR}/third_party/imgui/imgui_widgets.cpp
    ${TITANIC_DIR}/third_party/imgui/backends/imgui_impl_glfw.cpp
    ${TITANIC_DIR}/third_party/imgui/backends/imgui_impl_opengl3.cpp)

add_executable(titanic ${TITANIC_TARGET_SOURCES} ${TITANIC_THIRD_PARTY})

target_include_directories(titanic PRIVATE
    ${TITANIC_DIR}
    ${TITANIC_DIR}/third_party/glad/include
    ${TITANIC_DIR}/third_party/stb
    ${TITANIC_DIR}/third_party/glm
    ${TITANIC_DIR}/third_party/imgui
    ${TITANIC_DIR}/third_party/imgui/backends)

target_compile_features(titanic PRIVATE cxx_std_17)
target_compile_definitions(titanic PRIVATE
    TITANIC_SHADER_DIR="${TITANIC_DIR}/shaders"
    GLM_ENABLE_EXPERIMENTAL
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    GLFW_INCLUDE_NONE
    IMGUI_DISABLE_OBSOLETE_FUNCTIONS)

target_link_libraries(titanic PRIVATE glfw OpenGL::GL)

if(MINGW)
    target_link_options(titanic PRIVATE -static-libstdc++ -static-libgcc)
endif()

set_target_properties(titanic PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
