# Tests the fight without Unreal:
#   cmake -S Tests -B /tmp/dueltests && cmake --build /tmp/dueltests && /tmp/dueltests/duel_tests
cmake_minimum_required(VERSION 3.16)
project(DuelTests CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_executable(duel_tests DuelTests.cpp ../Source/DuelSim/Private/DuelSim.cpp ../Source/DuelSim/Private/DuelDummy.cpp ../Source/DuelSim/Private/DuelCpu.cpp)
target_include_directories(duel_tests PRIVATE ../Source/DuelSim/Public)
target_compile_options(duel_tests PRIVATE -Wall -Wextra -Wshadow)

# The rollback session. To build and run only this:
#   cmake -S Tests -B /tmp/dueltests && cmake --build /tmp/dueltests --target rollback_tests && /tmp/dueltests/rollback_tests
add_executable(rollback_tests RollbackTests.cpp ../Source/DuelSim/Private/DuelRollback.cpp ../Source/DuelSim/Private/DuelSim.cpp ../Source/DuelSim/Private/DuelCpu.cpp)
target_include_directories(rollback_tests PRIVATE ../Source/DuelSim/Public)
target_compile_options(rollback_tests PRIVATE -Wall -Wextra -Wshadow)

# Online rooms, over a pretend connection:
#   cmake -S Tests -B /tmp/dueltests && cmake --build /tmp/dueltests --target room_tests && /tmp/dueltests/room_tests
set(ROOM_SOURCES ../Source/DuelSim/Private/DuelRoom.cpp ../Source/DuelSim/Private/DuelDirect.cpp ../Source/DuelSim/Private/DuelTimeSync.cpp ../Source/DuelSim/Private/DuelOnline.cpp ../Source/DuelSim/Private/DuelLockstep.cpp ../Source/DuelSim/Private/DuelRollback.cpp ../Source/DuelSim/Private/DuelSim.cpp ../Source/DuelSim/Private/DuelCpu.cpp)
add_executable(room_tests RoomTests.cpp ${ROOM_SOURCES})
target_include_directories(room_tests PRIVATE ../Source/DuelSim/Public)
target_compile_options(room_tests PRIVATE -Wall -Wextra -Wshadow)

# An opponent for trying online play alone. See Scripts/practice-online.sh.
if(UNIX)
	add_executable(room_bot RoomBot.cpp ${ROOM_SOURCES})
	target_include_directories(room_bot PRIVATE ../Source/DuelSim/Public)
	target_compile_options(room_bot PRIVATE -Wall -Wextra -Wshadow)
endif()
