# The game a second time, as the Japanese release (VERSION_JP; Pokemon Stadium 2 in Japan, CP2J).
#
# The western ROMs all run the US Rev 2 code with their own data (src/port/rom_version.cpp). The Japanese release's
# code and data layouts differ too much for that, so its own C is compiled into the program next to the US game and
# main.cpp starts the one the loaded ROM needs (src/port/game_select.h). Both use the same port services.
#
# The names of the two games are kept apart by src/port/generated/jp_symbols.h, which adds _cp2j to every global name of
# the Japanese one (tools/gen_jp_symbols.py). The sources are copies with EUC-JP string literals
# (tools/gen_jp_sources.py); edit the ones in game/, as for the US game.
#
# Included by CMakeLists.txt once stadium_game is set up.

set(JP_OUT ${CMAKE_BINARY_DIR}/generated/jp)
set(JP_SRC ${JP_OUT}/game/src)
set(JP_GAME_SRC ${CMAKE_CURRENT_SOURCE_DIR}/game/src)
foreach(_step
    "gen_jp_sources.py|${JP_GAME_SRC}|${JP_SRC}"
    "gen_word_arrays.py|${JP_SRC}|${JP_OUT}|VERSION_JP"
    "gen_frag_sections.py|${JP_SRC}|${JP_OUT}|jp")
  string(REPLACE "|" ";" _step "${_step}")
  list(POP_FRONT _step _tool)
  execute_process(COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tools/${_tool} ${_step}
                  RESULT_VARIABLE _result)
  if(NOT _result EQUAL 0)
    message(FATAL_ERROR "tools/${_tool} failed for the Japanese game")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/${_tool})
endforeach()
# the literals of headers are converted too, so a changed header needs a new copy
file(GLOB_RECURSE JP_HEADERS CONFIGURE_DEPENDS ${JP_GAME_SRC}/*.h ${JP_GAME_SRC}/*.inc.c)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${JP_HEADERS}
             ${CMAKE_CURRENT_SOURCE_DIR}/src/port/generated/port_fragment_entries_jp.c)

file(GLOB_RECURSE JP_SOURCES CONFIGURE_DEPENDS ${JP_GAME_SRC}/*.c)
list(FILTER JP_SOURCES EXCLUDE REGEX "\\.inc\\.c$")
# what the Japanese release does not have (the decomp's yamls/jp/rom.yaml): the Gallery, Snap printing and the Surfing
# Pikachu reward
list(FILTER JP_SOURCES EXCLUDE REGEX "/fragments/(gallery_[a-z_]+|snap_print_club_[a-z_]+|pikachu_reward)/")
# the Game Boy Tower's own emulator and sound driver, as the decomp has them: the port runs its emulator core with the
# western releases' Tower code for both games
list(FILTER JP_SOURCES EXCLUDE REGEX "/fragments/gb_tower_emulator/jp/")
list(TRANSFORM JP_SOURCES REPLACE "^${JP_GAME_SRC}/" "${JP_SRC}/")

include(${JP_OUT}/word_wrappers.cmake)   # PORT_WORD_WRAPPERS: original;wrapper pairs
include(${JP_OUT}/frag_sections.cmake)   # per-fragment COMPILE_OPTIONS, on the originals
while(PORT_WORD_WRAPPERS)
  list(POP_FRONT PORT_WORD_WRAPPERS _orig _wrap)
  if(_orig IN_LIST JP_SOURCES)
    list(REMOVE_ITEM JP_SOURCES ${_orig})
    list(APPEND JP_SOURCES ${_wrap})
    get_source_file_property(_opts ${_orig} COMPILE_OPTIONS)
    if(_opts)
      set_source_files_properties(${_wrap} PROPERTIES COMPILE_OPTIONS "${_opts}")
    endif()
  endif()
endwhile()

add_library(stadium_game_jp STATIC ${JP_SOURCES} ${PORT_ULTRALIB_SOURCES} ${PORT_ENHANCEMENT_GAME_SOURCES}
  ${JP_OUT}/frag_sections.c
  src/port/generated/port_func_table_jp.c
  src/port/generated/port_fragment_entries_jp.c)
set_target_properties(stadium_game_jp PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
target_link_libraries(stadium_game_jp PRIVATE hippodrome::utils)
get_target_property(_includes stadium_game INCLUDE_DIRECTORIES)
target_include_directories(stadium_game_jp PRIVATE ${JP_OUT}/game ${JP_SRC} ${_includes})
get_target_property(_definitions stadium_game COMPILE_DEFINITIONS)
list(REMOVE_ITEM _definitions ${STADION_GAME_VERSION_DEFINITIONS})
target_compile_definitions(stadium_game_jp PRIVATE ${_definitions} VERSION_JP=1)
get_target_property(_options stadium_game COMPILE_OPTIONS)
target_compile_options(stadium_game_jp PRIVATE
  ${PORT_FORCE_INCLUDE}${CMAKE_CURRENT_SOURCE_DIR}/src/port/generated/jp_symbols.h ${_options})

if(CMAKE_NM)
  add_custom_command(TARGET stadium_game_jp POST_BUILD
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_jp_symbols.py --check
            ${CMAKE_NM} $<TARGET_FILE:stadium_game> $<TARGET_FILE:stadium_game_jp>
    VERBATIM)
  add_dependencies(stadium_game_jp stadium_game)
endif()
target_sources(stadion PRIVATE src/port/generated/abs_syms_jp.S)
