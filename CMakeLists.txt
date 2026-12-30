# Builds the physics core, its tests and the command-line tool without Unreal.
cmake_minimum_required(VERSION 3.20)
project(Impactor C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(Zstd STATIC
  Source/Zstd/zstd/zstd.c
  Source/Zstd/Private/ZstdCodec.cpp)
target_include_directories(Zstd PUBLIC Source/Zstd/Public PRIVATE Source/Zstd/zstd)
if(MSVC)
  set_source_files_properties(Source/Zstd/zstd/zstd.c PROPERTIES COMPILE_OPTIONS "/W0")
else()
  set_source_files_properties(Source/Zstd/zstd/zstd.c PROPERTIES COMPILE_OPTIONS "-w")
endif()

add_library(ImpactCore STATIC
  Source/ImpactCore/Private/Bake.cpp
  Source/ImpactCore/Private/Simulation.cpp
  Source/ImpactCore/Private/Splash.cpp
  Source/ImpactCore/Private/Report.cpp
  Source/ImpactCore/Private/Parallel.cpp
  Source/ImpactCore/Private/Reentry.cpp
  Source/ImpactCore/Private/Layers.cpp
  Source/ImpactCore/Private/Shock.cpp
  Source/ImpactCore/Private/Blast.cpp
  Source/ImpactCore/Private/Relief.cpp
  Source/ImpactCore/Private/Cloud.cpp
  Source/ImpactCore/Private/Inside.cpp
  Source/ImpactCore/Private/Terrain.cpp
  Source/ImpactCore/Private/Damp.cpp
  Source/ImpactCore/Private/ShallowWater.cpp
  Source/ImpactCore/Private/Sea.cpp
  Source/ImpactCore/Private/People.cpp
  Source/ImpactCore/Private/Air.cpp
  Source/ImpactCore/Private/Course.cpp
  Source/ImpactCore/Private/Fluid.cpp
  Source/ImpactCore/Private/FluidRun.cpp
  Source/ImpactCore/Private/Zones.cpp
  Source/ImpactCore/Private/Nuclear.cpp
  Source/ImpactCore/Private/Strike.cpp
  Source/ImpactCore/Private/Comet.cpp
  Source/ImpactCore/Private/Quake.cpp
  Source/ImpactCore/Private/QuakeList.cpp
  Source/ImpactCore/Private/SolarStorm.cpp
  Source/ImpactCore/Private/Star.cpp
  Source/ImpactCore/Private/Aftermath.cpp
  Source/ImpactCore/Private/Ash.cpp
  Source/ImpactCore/Private/AshColumn.cpp
  Source/ImpactCore/Private/Climate.cpp
  Source/ImpactCore/Private/Volcano.cpp
  Source/ImpactCore/Private/Winter.cpp
  Source/ImpactCore/Private/Orbits.cpp
  Source/ImpactCore/Private/Frost.cpp
  Source/ImpactCore/Private/StarPass.cpp
  Source/ImpactCore/Private/WarmYears.cpp
  Source/ImpactCore/Private/SunYears.cpp
  Source/ImpactCore/Private/Veil.cpp
  Source/ImpactCore/Private/Shell.cpp
  Source/ImpactCore/Private/SuddenStop.cpp
  Source/ImpactCore/Private/Tides.cpp
  Source/ImpactCore/Private/OwnPull.cpp
  Source/ImpactCore/Private/StillEarth.cpp
  Source/ImpactCore/Private/Deaths.cpp
  Source/ImpactCore/Private/Danger.cpp
  Source/ImpactCore/Private/Houses.cpp
  Source/ImpactCore/Private/StreetMap.cpp
  Source/ImpactCore/Private/Sound.cpp)
find_package(Threads REQUIRED)
target_link_libraries(ImpactCore PUBLIC Threads::Threads PRIVATE Zstd)
target_include_directories(ImpactCore PUBLIC Source/ImpactCore/Public)
if(NOT MSVC)
  target_compile_options(ImpactCore PRIVATE -Wall -Wextra -Wshadow -Werror)
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # GCC 15 takes the destructor of an ordinary vector there for the freeing of memory in the middle of a block.
    set_source_files_properties(Source/ImpactCore/Private/FluidRun.cpp PROPERTIES COMPILE_OPTIONS -Wno-error=free-nonheap-object)
  endif()
  # GCC, which runs in CI, counts these as shadowing too.
  target_compile_options(ImpactCore PRIVATE $<$<CXX_COMPILER_ID:Clang,AppleClang>:-Wshadow-all>)
endif()

add_executable(impactor Tools/impactor.cpp)
target_link_libraries(impactor PRIVATE ImpactCore)

add_executable(bake Tools/bake.cpp)
target_link_libraries(bake PRIVATE ImpactCore)
if(NOT MSVC)
  target_compile_options(bake PRIVATE -Wall -Wextra -Wshadow -Werror)
  target_compile_options(bake PRIVATE $<$<CXX_COMPILER_ID:Clang,AppleClang>:-Wshadow-all>)
endif()

enable_testing()
add_executable(core_tests Tests/CoreTests.cpp)
target_link_libraries(core_tests PRIVATE ImpactCore)
add_test(NAME core COMMAND core_tests)

foreach(name Air Blast Layer FluidRun Sound)
  string(TOLOWER ${name} test)
  add_executable(${test}_tests Tests/${name}Tests.cpp)
  target_link_libraries(${test}_tests PRIVATE ImpactCore)
  add_test(NAME ${test} COMMAND ${test}_tests)
endforeach()

add_executable(comet_tests Tests/CometTests.cpp)
target_link_libraries(comet_tests PRIVATE ImpactCore)
add_test(NAME comet COMMAND comet_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(fluid_tests Tests/FluidTests.cpp)
target_link_libraries(fluid_tests PRIVATE ImpactCore)
foreach(group shocks ground impacts ripples heaps)
  add_test(NAME fluid_${group} COMMAND fluid_tests ${group})
endforeach()

add_executable(cloud_tests Tests/CloudTests.cpp)
target_link_libraries(cloud_tests PRIVATE ImpactCore)
foreach(group still shock film brown fogs small large huge asteroid plume glow high)
  add_test(NAME cloud_${group} COMMAND cloud_tests ${group})
endforeach()

add_executable(inside_tests Tests/InsideTests.cpp)
target_link_libraries(inside_tests PRIVATE ImpactCore)
add_test(NAME inside COMMAND inside_tests)

add_executable(terrain_tests Tests/TerrainTests.cpp)
target_link_libraries(terrain_tests PRIVATE ImpactCore)
add_test(NAME terrain COMMAND terrain_tests)

# Reads Content/Data/People.bin, so it runs in the project folder.
add_executable(people_tests Tests/PeopleTests.cpp)
target_link_libraries(people_tests PRIVATE ImpactCore)
add_test(NAME people COMMAND people_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# Reads Content/Data/Relief.bin as well, and Tests/tides.tsv.
add_executable(tide_tests Tests/TideTests.cpp)
target_link_libraries(tide_tests PRIVATE ImpactCore)
foreach(group today near turning)
  add_test(NAME tides_${group} COMMAND tide_tests ${group} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endforeach()

add_executable(fluid_probe Tools/fluid_probe.cpp)
target_link_libraries(fluid_probe PRIVATE ImpactCore)

add_executable(blast_probe Tools/blast_probe.cpp)
target_link_libraries(blast_probe PRIVATE ImpactCore)

add_executable(nuclear_tests Tests/NuclearTests.cpp)
target_link_libraries(nuclear_tests PRIVATE ImpactCore)
add_test(NAME nuclear COMMAND nuclear_tests)
add_executable(nuclear_probe Tools/nuclear_probe.cpp)
target_link_libraries(nuclear_probe PRIVATE ImpactCore)

# Reads Content/Data/People.bin and Wars.tsv.
add_executable(strike_tests Tests/StrikeTests.cpp)
target_link_libraries(strike_tests PRIVATE ImpactCore)
add_test(NAME strike COMMAND strike_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# Reads Content/Data/People.bin, Countries.bin and Wars.tsv.
add_executable(course_tests Tests/CourseTests.cpp)
target_link_libraries(course_tests PRIVATE ImpactCore)
add_test(NAME course COMMAND course_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(death_tests Tests/DeathTests.cpp)
target_link_libraries(death_tests PRIVATE ImpactCore)
add_test(NAME deaths COMMAND death_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(street_tests Tests/StreetTests.cpp)
target_link_libraries(street_tests PRIVATE ImpactCore)
add_test(NAME streets COMMAND street_tests)

# Reads Content/Data/Relief.bin and Weather.bin.
add_executable(orbit_tests Tests/OrbitTests.cpp)
target_link_libraries(orbit_tests PRIVATE ImpactCore)
foreach(group planets passages frost stories)
  add_test(NAME orbit_${group} COMMAND orbit_tests ${group} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endforeach()

add_executable(sun_tests Tests/SunTests.cpp)
target_link_libraries(sun_tests PRIVATE ImpactCore)
add_test(NAME sun COMMAND sun_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(dark_tests Tests/DarkTests.cpp)
target_link_libraries(dark_tests PRIVATE ImpactCore)
add_test(NAME dark COMMAND dark_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# Reads Content/Data/Relief.bin and People.bin.
add_executable(still_tests Tests/StillTests.cpp)
target_link_libraries(still_tests PRIVATE ImpactCore)
add_test(NAME still COMMAND still_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_executable(shell_tests Tests/ShellTests.cpp)
target_link_libraries(shell_tests PRIVATE ImpactCore)
add_test(NAME shell COMMAND shell_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# Reads Content/Data/Faults.bin, Countries.bin and People.bin.
add_executable(quake_tests Tests/QuakeTests.cpp)
target_link_libraries(quake_tests PRIVATE ImpactCore)
add_executable(star_tests Tests/StarTests.cpp)
target_link_libraries(star_tests PRIVATE ImpactCore)
add_test(NAME star COMMAND star_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_executable(solar_tests Tests/SolarStormTests.cpp)
target_link_libraries(solar_tests PRIVATE ImpactCore)
add_test(NAME solar COMMAND solar_tests)
foreach(group ground sizes waves plates deaths)
  add_test(NAME quake_${group} COMMAND quake_tests ${group} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endforeach()

# The model against real events and other studies. Docs/EVIDENCE.md explains every case.
add_executable(evidence_tests Tests/EvidenceTests.cpp)
target_link_libraries(evidence_tests PRIVATE ImpactCore)
foreach(group airbursts impacts nuclear clouds sea) # apart, so that they can run side by side
  add_test(NAME evidence_${group} COMMAND evidence_tests ${group} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endforeach()
# These simulate whole blasts and clouds: minutes on a fast computer, far longer on a slow or busy one. `ctest -LE slow` leaves them out.
set_tests_properties(evidence_airbursts evidence_clouds PROPERTIES TIMEOUT 5400 LABELS slow)

add_executable(sea_tests Tests/SeaTests.cpp)
target_link_libraries(sea_tests PRIVATE ImpactCore)
foreach(group places still dam budgets spin pressure measured tonga blast chicxulub handover answers)
  add_test(NAME sea_${group} COMMAND sea_tests ${group} WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endforeach()
add_executable(sea_probe Tools/sea_probe.cpp)
target_link_libraries(sea_probe PRIVATE ImpactCore)
add_executable(speed_probe Tools/speed_probe.cpp)
target_link_libraries(speed_probe PRIVATE ImpactCore)
if(NOT MSVC)
  # Without these GCC works through the water and the air one cell at a time, which takes twice as long.
  set_source_files_properties(Source/ImpactCore/Private/ShallowWater.cpp Source/ImpactCore/Private/Shock.cpp Source/ImpactCore/Private/Cloud.cpp Source/ImpactCore/Private/Fluid.cpp Source/ImpactCore/Private/Shell.cpp PROPERTIES
    COMPILE_OPTIONS "-fno-math-errno;-fno-trapping-math")
endif()

# Reads Content/Data/Relief.bin.
add_executable(climate_tests Tests/ClimateTests.cpp)
target_link_libraries(climate_tests PRIVATE ImpactCore)
add_test(NAME climate COMMAND climate_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(ash_tests Tests/AshTests.cpp)
target_link_libraries(ash_tests PRIVATE ImpactCore)
add_test(NAME ash COMMAND ash_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(winter_tests Tests/WinterTests.cpp)
target_link_libraries(winter_tests PRIVATE ImpactCore)
add_test(NAME winter COMMAND winter_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(column_tests Tests/ColumnTests.cpp)
target_link_libraries(column_tests PRIVATE ImpactCore)
add_test(NAME column COMMAND column_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(bake_tests Tests/BakeTests.cpp)
target_link_libraries(bake_tests PRIVATE ImpactCore)
add_test(NAME bake COMMAND bake_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
