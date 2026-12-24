# tests of libbwct, one program each, see check.h
# cmake -DBWCT_TESTS=ON . && make && ctest --output-on-failure

function(bwct_test name)
	add_executable(test_${name} test_${name}.cc)
	target_include_directories(test_${name} PRIVATE
		${PROJECT_SOURCE_DIR}/src
		# config.h
		${PROJECT_BINARY_DIR}/src
	)
	target_link_libraries(test_${name} PRIVATE bwct)
	target_compile_options(test_${name} PRIVATE -Wall -Wextra)
	add_test(NAME ${name} COMMAND test_${name})
	set_tests_properties(${name} PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
endfunction()

bwct_test(aarray)
bwct_test(array)
bwct_test(file)
bwct_test(fork)
bwct_test(json)
bwct_test(sarray)
bwct_test(ssl)
bwct_test(string)
bwct_test(threadpool)

# a child can not free the memory of threads, which do not exist there
set_tests_properties(fork PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")

if("cxx_std_20" IN_LIST CMAKE_CXX_COMPILE_FEATURES)
	bwct_test(cxx20)
	set_target_properties(test_cxx20 PROPERTIES CXX_STANDARD 20)
endif()
