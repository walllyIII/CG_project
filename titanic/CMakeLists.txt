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
    GLM_ENABLE_EXPERIMENTAL
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    GLFW_INCLUDE_NONE
    IMGUI_DISABLE_OBSOLETE_FUNCTIONS)

target_link_libraries(titanic PRIVATE glfw OpenGL::GL)
if(WIN32)
    # ImmAssociateContext: the window detaches the IME so letter keys reach the pilot controls.
    target_link_libraries(titanic PRIVATE imm32)
endif()

if(MINGW)
    # Fully static C/C++ runtime: the shipped exe must not need libstdc++-6.dll,
    # libgcc_s_seh-1.dll or libwinpthread-1.dll on the machine it is copied to.
    target_link_options(titanic PRIVATE -municode -static -static-libstdc++ -static-libgcc)
endif()

set_target_properties(titanic PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# GLSL is read at run time, so the shaders have to travel with the executable.
# In a local build tree, R can reload edited sources. In a distribution
# the copy next to the exe is what makes "titanic.exe + shaders\" runnable anywhere.
add_custom_command(TARGET titanic POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${TITANIC_DIR}/shaders $<TARGET_FILE_DIR:titanic>/shaders
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${TITANIC_DIR}/assets/salvage $<TARGET_FILE_DIR:titanic>/assets/salvage
    COMMENT "Staging shaders and CC0 maps for offline exploration")

if(BUILD_TESTING)
    add_executable(bow_survey tests/bow_survey.cpp app/rov.cpp app/views.cpp app/ads.cpp app/manifest.cpp
        engine/log.cpp engine/noise.cpp
        scene/hull.cpp scene/hulltrim.cpp scene/bow_openings.cpp scene/anchors.cpp scene/bow_gear.cpp
        scene/bow_weather.cpp scene/railings.cpp scene/rusticles.cpp scene/wreckbreak.cpp scene/break_plant.cpp scene/plates.cpp scene/slide.cpp scene/talus.cpp
        scene/collision.cpp scene/case_collision.cpp scene/case_props.cpp scene/interior_b64.cpp scene/washstand.cpp
        scene/ads_gear.cpp scene/argonaut.cpp scene/artifacts.cpp
        scene/bridge.cpp scene/deckgear.cpp scene/superstructure.cpp scene/promenade.cpp scene/rift.cpp scene/oxide.cpp scene/deck_remains.cpp scene/boatdeck.cpp scene/stern.cpp scene/interior_boiler.cpp scene/interior_cargo.cpp scene/coachwork.cpp
        scene/interior_marconi.cpp scene/wireless.cpp scene/interior_stairs.cpp scene/landing.cpp)
    target_include_directories(bow_survey PRIVATE ${TITANIC_DIR}
        ${TITANIC_DIR}/third_party/glad/include ${TITANIC_DIR}/third_party/glm)
    target_compile_features(bow_survey PRIVATE cxx_std_17)
    target_compile_definitions(bow_survey PRIVATE GLM_ENABLE_EXPERIMENTAL NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MINGW)
        target_link_options(bow_survey PRIVATE -static -static-libstdc++ -static-libgcc)
    endif()
    add_test(NAME bow_survey COMMAND bow_survey)
endif()
