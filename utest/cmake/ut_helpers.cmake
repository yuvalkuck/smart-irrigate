# ut_add_mock_library(<target> [LINK_LIBRARIES <libs...>] [INCLUDE_DIRECTORIES <dirs...>])
# <target> is ut_<lib>_mocks, built from mocks/<lib>/<lib>_mocks.cpp. Links ut_mocks unless LINK_LIBRARIES is given.
function(ut_add_mock_library target)
    cmake_parse_arguments(ARG "" "" "LINK_LIBRARIES;INCLUDE_DIRECTORIES" ${ARGN})
    if(NOT ARG_LINK_LIBRARIES)
        set(ARG_LINK_LIBRARIES ut_mocks)
    endif()
    string(REGEX REPLACE "^ut_(.+)_mocks$" "\\1" lib "${target}")
    add_library(${target} STATIC ${UT_MOCKS}/${lib}/${lib}_mocks.cpp)
    target_include_directories(${target} PUBLIC ${UT_MOCKS}/${lib} ${ARG_INCLUDE_DIRECTORIES})
    target_link_libraries(${target} PUBLIC ${ARG_LINK_LIBRARIES})
endfunction()

# ut_add_module_test(<name>
#     BASE_DIRECTORY          <dir>        base of relative SOURCES / INCLUDE_DIRECTORIES
#     SOURCES                  <files...>   module sources, built into the static library <name>_src
#     INCLUDE_DIRECTORIES      <dirs...>    PUBLIC include dirs of <name>_src
#     LINK_LIBRARIES           <libs...>    other *_src or mock libraries
#     TEST_SOURCES             <files...>   gtest sources of the executable <name>
#     TEST_INCLUDE_DIRECTORIES <dirs...>)   private include dirs of the executable
# A test that #includes the module .cpp (static state, anonymous namespace) passes no SOURCES
# and gives the module include dirs as TEST_INCLUDE_DIRECTORIES.
function(ut_add_module_test name)
    cmake_parse_arguments(ARG "" "BASE_DIRECTORY"
        "SOURCES;INCLUDE_DIRECTORIES;LINK_LIBRARIES;TEST_SOURCES;TEST_INCLUDE_DIRECTORIES" ${ARGN})
    if(NOT ARG_BASE_DIRECTORY)
        set(ARG_BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    set(sources "")
    foreach(file IN LISTS ARG_SOURCES)
        cmake_path(ABSOLUTE_PATH file BASE_DIRECTORY "${ARG_BASE_DIRECTORY}" NORMALIZE)
        list(APPEND sources "${file}")
    endforeach()
    set(includes "")
    foreach(dir IN LISTS ARG_INCLUDE_DIRECTORIES)
        cmake_path(ABSOLUTE_PATH dir BASE_DIRECTORY "${ARG_BASE_DIRECTORY}" NORMALIZE)
        list(APPEND includes "${dir}")
    endforeach()
    set(test_includes "")
    foreach(dir IN LISTS ARG_TEST_INCLUDE_DIRECTORIES)
        cmake_path(ABSOLUTE_PATH dir BASE_DIRECTORY "${ARG_BASE_DIRECTORY}" NORMALIZE)
        list(APPEND test_includes "${dir}")
    endforeach()
    if(sources)
        add_library(${name}_src STATIC ${sources})
        if(includes)
            target_include_directories(${name}_src PUBLIC ${includes})
        endif()
        # ut_mocks last: the generated headers (ut_gen_*) must come before the stale copies that may sit in
        # components/common/include, so the include directories of LINK_LIBRARIES go first
        target_link_libraries(${name}_src PUBLIC ${ARG_LINK_LIBRARIES} ut_mocks)
    endif()
    add_executable(${name} ${ARG_TEST_SOURCES})
    if(test_includes)
        target_include_directories(${name} PRIVATE ${test_includes})
    endif()
    if(sources)
        target_link_libraries(${name} PRIVATE ${name}_src)
    else()
        target_link_libraries(${name} PRIVATE ${ARG_LINK_LIBRARIES})
    endif()
    target_link_libraries(${name} PRIVATE ut_mocks GTest::gtest_main)
    gtest_discover_tests(${name})
    set_property(GLOBAL APPEND PROPERTY UT_TEST_TARGETS ${name})
endfunction()
