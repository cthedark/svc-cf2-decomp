# Duel/story bot (docs/notes-duel.md): a library used by ngpc-run --bot.
add_library(cf2bot STATIC
  src/bot/bot.cpp
  src/bot/deck.cpp
  src/bot/duel.cpp
  src/bot/game_view.cpp
  src/bot/menu_nav.cpp
  src/bot/policy.cpp
  src/bot/rom_data.cpp
  src/bot/town.cpp)
target_include_directories(cf2bot PUBLIC src)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(cf2bot PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_executable(cf2bot-tests tests/test_main.cpp src/bot/bot_tests.cpp)
target_include_directories(cf2bot-tests PRIVATE tests)
target_link_libraries(cf2bot-tests PRIVATE cf2bot)
add_test(NAME bot_text_index COMMAND cf2bot-tests text_index)
add_test(NAME bot_view COMMAND cf2bot-tests view)
add_test(NAME bot_duel_plan COMMAND cf2bot-tests duel_plan)
add_test(NAME bot_counter COMMAND cf2bot-tests counter)
add_test(NAME bot_menu_nav COMMAND cf2bot-tests menu_nav)
add_test(NAME bot_town_walker COMMAND cf2bot-tests town_walker)
add_test(NAME bot_deck_plan COMMAND cf2bot-tests deck_plan)
add_test(NAME bot_reaction COMMAND cf2bot-tests reaction)
add_test(NAME bot_ability COMMAND cf2bot-tests ability)
add_test(NAME bot_stall COMMAND cf2bot-tests stall)
add_test(NAME bot_ability_self COMMAND cf2bot-tests ability_self)
