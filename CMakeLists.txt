# Custom code for this keyboard. The board itself lives under boards/.
if(CONFIG_ZMK_INPUT_PROCESSOR_BALL_STEPS)
  zephyr_library()
  zephyr_library_include_directories(${APPLICATION_SOURCE_DIR}/include)
  zephyr_library_sources(src/input_processor_ball_steps.c)
endif()
