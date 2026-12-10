cmake_minimum_required(VERSION 3.16)
project(pnet VERSION 2.0.0 LANGUAGES C)

include(GenerateExportHeader)
find_package(Threads REQUIRED)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(_pnet_is_top_level ON)
else()
  set(_pnet_is_top_level OFF)
endif()

# Stack feature options matching pnet_options.h.in
option(PNET_OPTION_PARAMETER_SERVER "" OFF)
option(PNET_OPTION_IR "" OFF)
option(PNET_OPTION_SR "" OFF)
option(PNET_OPTION_DATA_INVALID_ON_BACKUP_AR "" OFF)
option(PNET_OPTION_REDUNDANCY "" OFF)
option(PNET_OPTION_AR_VENDOR_BLOCKS "" OFF)
option(PNET_OPTION_MC_CR "" OFF)
option(PNET_OPTION_SNMP "" OFF)
option(PNET_OPTION_DRIVER_ENABLE "" OFF)
option(PNET_OPTION_SECURITY_LEVEL_1 "" OFF)
option(PNET_OPTION_MC_PRUNING "" OFF)
option(PNET_OPTION_MRP "" OFF)
option(PNET_OPTION_SHARED_DEVICE "" OFF)
option(PNET_OPTION_DR "" OFF)
option(PNET_USE_ATOMICS "Enable use of atomic operations (stdatomic.h)" ON)

# Embedded Linux OSAL & verification options
option(PNET_OSAL_USE_SCHED_FIFO "Use SCHED_FIFO policy in p-net embedded OSAL" OFF)
option(PNET_BUILD_OSAL_TEST "Build p-net embedded OSAL unit test" ${_pnet_is_top_level})

# Capacity and buffer limits matching pnet_options.h.in
set(PNET_MAX_IO_AR 2 CACHE STRING "Number of IO connections (> 0)")
set(PNET_MAX_DA_AR 1 CACHE STRING "Number of Device Access connections")
set(PNET_MAX_AR_SET 1 CACHE STRING "Number of AR sets")
set(PNET_MAX_AR_SET_SIZE 2 CACHE STRING "Max AR set size")
set(PNET_MAX_API 1 CACHE STRING "Number of Application Processes (> 0)")
set(PNET_MAX_CR 2 CACHE STRING "Communication relations per AR")
set(PNET_MAX_SLOTS 5 CACHE STRING "Max slots per API")
set(PNET_MAX_SUBSLOTS 3 CACHE STRING "Max subslots per slot")
set(PNET_MAX_DFP_IOCR 0 CACHE STRING "Allowed values: 0 or 2")
set(PNET_MAX_PHYSICAL_PORTS 1 CACHE STRING "Max number of physical ports")
set(PNET_MAX_LOG_BOOK_ENTRIES 16 CACHE STRING "Max logbook entries")
set(PNET_MAX_ALARMS 6 CACHE STRING "Alarms per AR and queue")
set(PNET_MAX_ALARM_PAYLOAD_DATA_SIZE 28 CACHE STRING "Max alarm payload size")
set(PNET_MAX_DIAG_ITEMS 200 CACHE STRING "Total diagnostic items per device")
set(PNET_MAX_DIAG_MANUF_DATA_SIZE 16 CACHE STRING "Max manufacturer diagnosis size")
set(PNET_MAX_MC_CR 1 CACHE STRING "Multicast CR per AR")
set(PNET_MAX_AR_VENDOR_BLOCKS 1 CACHE STRING "Max AR vendor blocks (> 0)")
set(PNET_MAX_AR_VENDOR_BLOCK_DATA_LENGTH 512 CACHE STRING "Max AR vendor block length")
set(PNET_MAX_SESSION_BUFFER_SIZE 4500 CACHE STRING "Max fragmented RPC length")
set(PNET_MAX_DIRECTORYPATH_SIZE 240 CACHE STRING "Max directory path size")
set(PNET_MAX_FILENAME_SIZE 30 CACHE STRING "Max filename size")
set(PNET_MAX_PORT_DESCRIPTION_SIZE 60 CACHE STRING "Max port description size")
set(PNET_MIN_RDHT 3 CACHE STRING "Min redundancy data hold time (ms)")

# Logging defaults matching pnet_options.h.in
set(LOG_LEVEL FATAL CACHE STRING "Default log level (DEBUG|INFO|WARNING|ERROR|FATAL)")
set(PF_ETH_LOG ON CACHE STRING "pf_eth log")
set(PF_LLDP_LOG ON CACHE STRING "pf_lldp log")
set(PF_SNMP_LOG ON CACHE STRING "pf_snmp log")
set(PF_MRP_LOG ON CACHE STRING "pf_mrp log")
set(PF_CPM_LOG ON CACHE STRING "pf_cpm log")
set(PF_PPM_LOG ON CACHE STRING "pf_ppm log")
set(PF_DCP_LOG ON CACHE STRING "pf_dcp log")
set(PF_RPC_LOG ON CACHE STRING "pf_rpc log")
set(PF_ALARM_LOG ON CACHE STRING "pf_alarm log")
set(PF_AL_BUF_LOG ON CACHE STRING "pf_alarm_buffer log")
set(PF_PNAL_LOG ON CACHE STRING "PNAL log")
set(PNET_LOG ON CACHE STRING "PNET log")

set(PNET_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
set(PNET_VERSION_MINOR ${PROJECT_VERSION_MINOR})
set(PNET_VERSION_PATCH ${PROJECT_VERSION_PATCH})

set(PNET_GENERATED_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
file(MAKE_DIRECTORY ${PNET_GENERATED_DIR})

configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/pnet_options.h.in
  ${PNET_GENERATED_DIR}/pnet_options.h
)
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/pnet_version.h.in
  ${PNET_GENERATED_DIR}/pnet_version.h
)

# Embedded Linux OSAL (private to p-net; symbols hidden)
add_library(pnet_osal OBJECT
  src/osal/osal.c
  src/osal/osal_log.c
)
set_target_properties(pnet_osal PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
  POSITION_INDEPENDENT_CODE ON
  C_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON
)
target_include_directories(pnet_osal PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src/osal
)
target_compile_options(pnet_osal PRIVATE
  -Wall
  -Wextra
  -Werror
  $<$<BOOL:${PNET_OSAL_USE_SCHED_FIFO}>:-DUSE_SCHED_FIFO>
)
target_link_libraries(pnet_osal PRIVATE Threads::Threads)

# Core PROFINET device stack (platform PNAL networking/storage stays external)
add_library(pnet STATIC
  $<TARGET_OBJECTS:pnet_osal>
  src/common/pf_alarm.c
  src/common/pf_bg_worker.c
  src/common/pf_cpm.c
  src/common/pf_cpm_driver_sw.c
  src/common/pf_dcp.c
  src/common/pf_eth.c
  src/common/pf_file.c
  src/common/pf_lldp.c
  src/common/pf_ppm.c
  src/common/pf_ppm_driver_sw.c
  src/common/pf_ptcp.c
  src/common/pf_scheduler.c
  src/common/pf_udp.c
  src/device/pf_block_reader.c
  src/device/pf_block_writer.c
  src/device/pf_cim.c
  src/device/pf_cmdev.c
  src/device/pf_cmdmc.c
  src/device/pf_cmina.c
  src/device/pf_cmio.c
  src/device/pf_cmpbe.c
  src/device/pf_cmrdr.c
  src/device/pf_cmrpc.c
  src/device/pf_cmrpc_epm.c
  src/device/pf_cmrpc_helpers.c
  src/device/pf_cmrs.c
  src/device/pf_cmsm.c
  src/device/pf_cmsu.c
  src/device/pf_cmwrr.c
  src/device/pf_diag.c
  src/device/pf_fspm.c
  src/device/pf_pdport.c
  src/device/pf_plugsm.c
  src/device/pf_port.c
  src/device/pnet_api.c
  $<$<BOOL:${PNET_OPTION_SR}>:${CMAKE_CURRENT_SOURCE_DIR}/src/device/pf_cmsrl.c>
  $<$<BOOL:${PNET_OPTION_SNMP}>:${CMAKE_CURRENT_SOURCE_DIR}/src/common/pf_snmp.c>
  $<$<BOOL:${PNET_OPTION_MRP}>:${CMAKE_CURRENT_SOURCE_DIR}/src/common/pf_mrp.c>
)

generate_export_header(pnet
  BASE_NAME PNET
  EXPORT_FILE_NAME ${PNET_GENERATED_DIR}/pnet_export.h
)

set_target_properties(pnet PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
  POSITION_INDEPENDENT_CODE ON
  C_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON
)
target_include_directories(pnet
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<BUILD_INTERFACE:${PNET_GENERATED_DIR}>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/common
    ${CMAKE_CURRENT_SOURCE_DIR}/src/device
    ${CMAKE_CURRENT_SOURCE_DIR}/src/osal
)
target_link_libraries(pnet PUBLIC Threads::Threads)

if(PNET_BUILD_OSAL_TEST)
  enable_testing()
  add_executable(test_pnet_osal
    test/test_pnet_osal.c
    $<TARGET_OBJECTS:pnet_osal>
  )
  set_target_properties(test_pnet_osal PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
  )
  target_include_directories(test_pnet_osal PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/osal
  )
  target_compile_options(test_pnet_osal PRIVATE -Wall -Wextra -Werror)
  target_link_libraries(test_pnet_osal PRIVATE Threads::Threads)
  add_test(NAME pnet_osal_unit COMMAND test_pnet_osal)
endif()
