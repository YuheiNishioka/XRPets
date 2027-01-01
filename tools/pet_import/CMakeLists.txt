cmake_minimum_required(VERSION 3.21)
project(pet_import LANGUAGES CXX)

get_filename_component(XRPETS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(THIRD_PARTIES "${XRPETS_ROOT}/external/CharonCore/third_parties")
set(PETS_SDK "${XRPETS_ROOT}/build/pets-sdk/C++/SDK" CACHE PATH "scripts/unpack-sdk.ps1 の出力")
if(NOT EXISTS "${PETS_SDK}/MotionPlayer.h")
    message(FATAL_ERROR "Run scripts/unpack-sdk.ps1 first (${PETS_SDK}/MotionPlayer.h is missing)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(petmodel STATIC TpmModel.cpp GlbWriter.cpp PetPrefab.cpp TouchClip.cpp SamplePet.cpp StbImageWrite.cpp)
target_include_directories(petmodel PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(petmodel SYSTEM PUBLIC
    "${PETS_SDK}" "${THIRD_PARTIES}/json/single_include" "${THIRD_PARTIES}/stb")
target_compile_definitions(petmodel PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(petmodel PUBLIC /utf-8 /W4)

add_executable(pet_import main.cpp)
target_link_libraries(pet_import PRIVATE petmodel bcrypt shell32 ole32)

enable_testing()
add_executable(pet_import_test PetImportTest.cpp)
target_link_libraries(pet_import_test PRIVATE petmodel)
add_test(NAME pet_import COMMAND pet_import_test)
