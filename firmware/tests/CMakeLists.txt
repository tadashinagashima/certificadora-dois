find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)

foreach(suite IN ITEMS board audiovisual displays audio_driver record)
  add_executable(test_${suite} ${suite}.cpp)
  target_link_libraries(test_${suite} PRIVATE serial_game)
  target_include_directories(test_${suite} PRIVATE ..)
  add_test(NAME ${suite} COMMAND test_${suite})
endforeach()

set(app_src "${CMAKE_CURRENT_SOURCE_DIR}/../principal/src")
target_sources(test_audiovisual PRIVATE "${app_src}/GameAudio.cpp")
target_sources(test_displays PRIVATE "${app_src}/Display.cpp" "${app_src}/ArcadeDisplay.cpp")
target_include_directories(test_displays PRIVATE oled)
target_compile_features(test_displays PRIVATE cxx_std_17)
target_include_directories(test_audio_driver PRIVATE pwm)
target_compile_features(test_audio_driver PRIVATE cxx_std_17)

foreach(suite IN ITEMS moves captures promotion pgn keyboard)
  add_test(NAME ${suite} COMMAND ${Python3_EXECUTABLE} -X utf8
    "${CMAKE_CURRENT_SOURCE_DIR}/${suite}.py" $<TARGET_FILE:tabuleiro_sim>)
  set_tests_properties(${suite} PROPERTIES TIMEOUT 40)
endforeach()
