# CMake generated Testfile for 
# Source directory: /Users/chrisgillespie/Developer/overflow-gil11553/plugin/tests
# Build directory: /Users/chrisgillespie/Developer/overflow-gil11553/plugin/build-ui
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test("core-tests" "/Users/chrisgillespie/Developer/overflow-gil11553/plugin/build-ui/core-tests")
set_tests_properties("core-tests" PROPERTIES  TIMEOUT "300" _BACKTRACE_TRIPLES "/Users/chrisgillespie/Developer/overflow-gil11553/plugin/tests/CMakeLists.txt;21;add_test;/Users/chrisgillespie/Developer/overflow-gil11553/plugin/tests/CMakeLists.txt;0;")
add_test("ui-tests" "/Users/chrisgillespie/Developer/overflow-gil11553/plugin/build-ui/ui-tests")
set_tests_properties("ui-tests" PROPERTIES  ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT "120" _BACKTRACE_TRIPLES "/Users/chrisgillespie/Developer/overflow-gil11553/plugin/tests/CMakeLists.txt;70;add_test;/Users/chrisgillespie/Developer/overflow-gil11553/plugin/tests/CMakeLists.txt;0;")
subdirs("core")
