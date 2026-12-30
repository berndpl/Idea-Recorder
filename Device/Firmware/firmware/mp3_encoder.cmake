# The optional MP3 encoder module (spec 6.8, REQ-ENC-1 to 7). Nothing of an encoder is in this repository.
#
# The builder puts one folder into external/mp3_encoder (ignored by Git):
#   encoder.txt      one line: name and version, exactly as in firmware/mp3_encoder.pin
#   *.c *.cpp *.h    the encoder and a small file that implements platform/mp3_encoder.h
set(MP3_TEXT "not included")
set(MP3_SOURCES "")
set(MP3_INCLUDES "")
if(CONFIG_RECORDER_MP3 AND NOT CMAKE_BUILD_EARLY_EXPANSION)
  set(MP3_FOLDER "${ROOT}/external/mp3_encoder")
  set(MP3_CHAPTER "See the chapter \"Optional: smaller audio files with MP3\" of the setup guide.")
  file(STRINGS "${ROOT}/firmware/mp3_encoder.pin" MP3_PIN REGEX "^[^#]" LIMIT_COUNT 1)
  if(NOT EXISTS "${MP3_FOLDER}/encoder.txt")
    message(FATAL_ERROR "The MP3 module is on, but there is no encoder in external/mp3_encoder. ${MP3_CHAPTER}")
  endif()
  file(STRINGS "${MP3_FOLDER}/encoder.txt" MP3_FOUND LIMIT_COUNT 1)
  if(NOT MP3_FOUND STREQUAL MP3_PIN)
    message(FATAL_ERROR "The MP3 module needs \"${MP3_PIN}\", but external/mp3_encoder holds \"${MP3_FOUND}\". ${MP3_CHAPTER}")
  endif()
  file(GLOB_RECURSE MP3_SOURCES ${MP3_FOLDER}/*.c ${MP3_FOLDER}/*.cpp)
  set(MP3_INCLUDES "${MP3_FOLDER}")
  set(MP3_TEXT "${MP3_FOUND}")
endif()
