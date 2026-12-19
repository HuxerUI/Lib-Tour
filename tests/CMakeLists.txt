if (NOT TARGET HuxerUI::testing)
    find_package(HuxerUI CONFIG REQUIRED COMPONENTS static testing HINTS "${HUXERUI_HOME}")
endif ()

add_executable(tour_tests tour_tests.cpp)
target_link_libraries(tour_tests PRIVATE HuxerUI::Tour HuxerUI::testing)
add_test(NAME tour_tests COMMAND tour_tests)
