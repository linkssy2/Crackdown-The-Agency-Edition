cmake_minimum_required(VERSION 3.22)
project(CrackdownGuest LANGUAGES CXX)
include(../guest.cmake)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_target(verify_guests
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/verify.py"
        "$<TARGET_FILE:crackdown_disc>" "${CRACKDOWN_DISC_SOURCE}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/verify.py"
        "$<TARGET_FILE:crackdown_tu6>" "${CRACKDOWN_TU6_SOURCE}"
    DEPENDS crackdown_disc crackdown_tu6 VERBATIM)
