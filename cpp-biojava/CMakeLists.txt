# Shared C++17 flags for both A1 and A3.
# (T1/T3 tracker + bench_driver are provided by cpp-common/.)
set(CPP_BIOJAVA_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

add_subdirectory(a1)
add_subdirectory(a3)
