find_package(TBB REQUIRED)
find_package(Boost 1.74 REQUIRED COMPONENTS headers)

add_executable(lab3_stage1
    stage1/main.cpp
    stage1/index.cpp
    stage1/search.cpp
    stage1/search_seq.cpp
    stage1/search_tbb.cpp
    stage1/search_th.cpp
    student-cpp/src/schedule.cpp
)
target_include_directories(lab3_stage1 PRIVATE
    stage1
    student-cpp/src          # schedule.hpp
)
target_link_libraries(lab3_stage1 PRIVATE
    Threads::Threads
    TBB::tbb
)
target_compile_options(lab3_stage1 PRIVATE -Wall -Wextra -Wpedantic)
set_target_properties(lab3_stage1 PROPERTIES
    CXX_STANDARD 20
    CXX_EXTENSIONS OFF
)

add_executable(lab3_stage2
    student-cpp/src/harness.cpp
    student-cpp/src/kit.cpp
    student-cpp/src/schedule.cpp
    student-cpp/src/airline_client.cpp
    student-cpp/src/student_aggregator.cpp
    student-cpp/src/blocking_aggregator.cpp
    student-cpp/src/async_aggregator.cpp
)
target_include_directories(lab3_stage2 PRIVATE student-cpp/src)
target_link_libraries(lab3_stage2 PRIVATE
    Threads::Threads
    Boost::headers
)
target_compile_options(lab3_stage2 PRIVATE -Wall -Wpedantic)
set_target_properties(lab3_stage2 PROPERTIES
    CXX_STANDARD 20
    CXX_EXTENSIONS OFF
)
