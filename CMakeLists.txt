cmake_minimum_required(VERSION 3.20)
project(OblivionWalkers CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
	message(FATAL_ERROR "Oblivion is 32-bit: configure with a 32-bit toolchain (vcvars32.bat, -A Win32, or cmake/toolchain-linux-clang-cl.cmake).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static runtime: the plugin carries no dependency on an installed VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_options(/W4 /permissive- /utf-8)
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)

# The pure decisions, process-free, so the tests run them on any machine.
add_library(logic INTERFACE)
target_include_directories(logic INTERFACE src)

add_library(plugin_entry STATIC src/PluginEntry.cpp)
target_include_directories(plugin_entry PUBLIC src)

add_library(rise STATIC src/Rise.cpp src/Bands.cpp src/Placer.cpp src/Banish.cpp src/Replace.cpp src/Pose.cpp src/Horde.cpp src/News.cpp src/QuestVars.cpp src/Grab.cpp src/GripIk.cpp src/GrabLunge.cpp src/GrabSwing.cpp src/GrabHold.cpp src/Siege.cpp src/Camps.cpp src/Disguise.cpp src/Onboarding.cpp src/DaedricDisguise.cpp src/MarchWeather.cpp src/Crowd.cpp src/Cap.cpp src/View.cpp src/Dungeons.cpp src/Necro.cpp)
target_include_directories(rise PUBLIC src)

add_library(OblivionWalkers SHARED src/Plugin.cpp)
target_link_libraries(OblivionWalkers PRIVATE plugin_entry rise)

enable_testing()

add_executable(RiseLogicTest tests/RiseLogicTest.cpp)
target_link_libraries(RiseLogicTest PRIVATE logic)
add_test(NAME RiseLogicTest COMMAND RiseLogicTest)

add_executable(ReplaceLogicTest tests/ReplaceLogicTest.cpp)
target_link_libraries(ReplaceLogicTest PRIVATE logic)
add_test(NAME ReplaceLogicTest COMMAND ReplaceLogicTest)

add_executable(CategoryLogicTest tests/CategoryLogicTest.cpp)
target_link_libraries(CategoryLogicTest PRIVATE logic)
add_test(NAME CategoryLogicTest COMMAND CategoryLogicTest)

add_executable(PoseLogicTest tests/PoseLogicTest.cpp)
target_link_libraries(PoseLogicTest PRIVATE logic)
add_test(NAME PoseLogicTest COMMAND PoseLogicTest)

add_executable(ApartLogicTest tests/ApartLogicTest.cpp)
target_link_libraries(ApartLogicTest PRIVATE logic)
add_test(NAME ApartLogicTest COMMAND ApartLogicTest)

add_executable(MooLogicTest tests/MooLogicTest.cpp)
target_link_libraries(MooLogicTest PRIVATE logic)
add_test(NAME MooLogicTest COMMAND MooLogicTest)

add_executable(SoundLogicTest tests/SoundLogicTest.cpp)
target_link_libraries(SoundLogicTest PRIVATE logic)
add_test(NAME SoundLogicTest COMMAND SoundLogicTest)

add_executable(HordeLogicTest tests/HordeLogicTest.cpp)
target_link_libraries(HordeLogicTest PRIVATE logic)
add_test(NAME HordeLogicTest COMMAND HordeLogicTest)

add_executable(GuardLogicTest tests/GuardLogicTest.cpp)
target_link_libraries(GuardLogicTest PRIVATE logic)
add_test(NAME GuardLogicTest COMMAND GuardLogicTest)

add_executable(SafeguardLogicTest tests/SafeguardLogicTest.cpp)
target_link_libraries(SafeguardLogicTest PRIVATE logic)
add_test(NAME SafeguardLogicTest COMMAND SafeguardLogicTest)

add_executable(NewsLogicTest tests/NewsLogicTest.cpp)
target_link_libraries(NewsLogicTest PRIVATE logic)
add_test(NAME NewsLogicTest COMMAND NewsLogicTest)

add_executable(PluginEntryTest tests/PluginEntryTest.cpp)
target_link_libraries(PluginEntryTest PRIVATE plugin_entry)
add_test(NAME PluginEntryTest COMMAND PluginEntryTest)

add_executable(GrabLogicTest tests/GrabLogicTest.cpp)
target_link_libraries(GrabLogicTest PRIVATE logic)
add_test(NAME GrabLogicTest COMMAND GrabLogicTest)

add_executable(LevelingLogicTest tests/LevelingLogicTest.cpp)
target_link_libraries(LevelingLogicTest PRIVATE logic)
add_test(NAME LevelingLogicTest COMMAND LevelingLogicTest)
add_executable(AggressionLogicTest tests/AggressionLogicTest.cpp)
target_link_libraries(AggressionLogicTest PRIVATE logic)
add_test(NAME AggressionLogicTest COMMAND AggressionLogicTest)

add_executable(LinkLogicTest tests/LinkLogicTest.cpp)
target_link_libraries(LinkLogicTest PRIVATE logic)
add_test(NAME LinkLogicTest COMMAND LinkLogicTest)

add_executable(QuestVarLogicTest tests/QuestVarLogicTest.cpp)
target_link_libraries(QuestVarLogicTest PRIVATE logic)
add_test(NAME QuestVarLogicTest COMMAND QuestVarLogicTest)

add_executable(SkillLogicTest tests/SkillLogicTest.cpp)
target_link_libraries(SkillLogicTest PRIVATE logic)
add_test(NAME SkillLogicTest COMMAND SkillLogicTest)

add_executable(WalkerLooksTest tests/WalkerLooksTest.cpp)
target_link_libraries(WalkerLooksTest PRIVATE logic)
add_test(NAME WalkerLooksTest COMMAND WalkerLooksTest)

add_executable(EndLogicTest tests/EndLogicTest.cpp)
target_link_libraries(EndLogicTest PRIVATE logic)
add_test(NAME EndLogicTest COMMAND EndLogicTest)

add_executable(SiegeLogicTest tests/SiegeLogicTest.cpp)
target_link_libraries(SiegeLogicTest PRIVATE logic)
add_test(NAME SiegeLogicTest COMMAND SiegeLogicTest)
