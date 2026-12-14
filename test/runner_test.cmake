file(MAKE_DIRECTORY "${TEST_DIR}/out")
file(WRITE "${TEST_DIR}/commands.txt"
  "gps 37 -122 3d\nsim-wifi\ngps 0 0 nofix\nsim-wifi\nsim-ble\nsim-drone\nsim-nrf\narm\nsim-signet\nsim-card\nstatus\nexport\nquit\n")
execute_process(
  COMMAND "${RUNNER}" --output-dir "${TEST_DIR}/out" --rollover 1
          --script "${TEST_DIR}/commands.txt"
  RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "runner failed: ${result}\n${output}\n${error}")
endif()

foreach(expected
    "\"wifi\":3,\"ble\":1,\"drones\":2,\"pcapFrames\":3,\"dropped\":0"
    "\"gps\":\"NO FIX\",\"signet\":\"running\",\"cardCount\":1"
    "\"kind\":8"
    "\"type\":\"card\"")
  string(FIND "${output}" "${expected}" found)
  if(found EQUAL -1)
    message(FATAL_ERROR "missing ${expected} in output:\n${output}")
  endif()
endforeach()

foreach(name wardrive.csv wardrive_overflow.csv wardrive001.csv)
  file(READ "${TEST_DIR}/out/${name}" csv)
  if(NOT csv MATCHES "MAC,SSID,AuthMode,FirstSeen,Channel,Frequency,RSSI")
    message(FATAL_ERROR "missing CSV header in ${name}")
  endif()
endforeach()
file(READ "${TEST_DIR}/out/wardrive.csv" fixed_csv)
file(READ "${TEST_DIR}/out/wardrive_overflow.csv" nofix_csv)
if(NOT fixed_csv MATCHES "37\\.000000,-122\\.000000" OR
   NOT nofix_csv MATCHES "-55,,,,,")
  message(FATAL_ERROR "GPS correlation is not reflected in CSV")
endif()
file(READ "${TEST_DIR}/out/wardrive_0.pcap" pcap_hex HEX)
string(SUBSTRING "${pcap_hex}" 0 48 pcap_header)
if(NOT pcap_header STREQUAL "d4c3b2a1020004000000000000000000ffff000069000000")
  message(FATAL_ERROR "incorrect PCAP global header: ${pcap_header}")
endif()
file(SIZE "${TEST_DIR}/out/wardrive_0.pcap" pcap_size)
if(pcap_size LESS 200)
  message(FATAL_ERROR "PCAP is missing simulated frames")
endif()
file(READ "${TEST_DIR}/out/manifest.json" manifest)
string(STRIP "${manifest}" manifest)
string(FIND "${output}" "\"type\":\"manifest\",\"data\":${manifest}" found)
if(found EQUAL -1 OR NOT manifest MATCHES "\"signetEvents\":1" OR
   NOT manifest MATCHES "\"drones\":2" OR NOT manifest MATCHES "wardrive_overflow.csv")
  message(FATAL_ERROR "manifest output mismatch: ${manifest}")
endif()

file(WRITE "${TEST_DIR}/bad-commands.txt"
  "sim-signet\ngps 91 0 3d\nunknown-command\nstatus\nquit\n")
execute_process(
  COMMAND "${RUNNER}" --output-dir "${TEST_DIR}/bad" --script "${TEST_DIR}/bad-commands.txt"
  RESULT_VARIABLE bad_result OUTPUT_VARIABLE bad_output)
if(bad_result EQUAL 0 OR NOT bad_output MATCHES "sim-signet" OR
   NOT bad_output MATCHES "usage: gps" OR NOT bad_output MATCHES "unknown command" OR
   NOT bad_output MATCHES "\"type\":\"status\"")
  message(FATAL_ERROR "command errors not propagated:\n${bad_output}")
endif()

file(MAKE_DIRECTORY "${TEST_DIR}/write-failure/wardrive.csv")
file(WRITE "${TEST_DIR}/export.txt" "sim-wifi\nexport\nquit\n")
execute_process(
  COMMAND "${RUNNER}" --output-dir "${TEST_DIR}/write-failure" --script "${TEST_DIR}/export.txt"
  RESULT_VARIABLE write_result OUTPUT_VARIABLE write_output)
if(write_result EQUAL 0 OR NOT write_output MATCHES "open CSV")
  message(FATAL_ERROR "export error was not propagated:\n${write_output}")
endif()

# In-memory sinks must produce the same summary without touching the output
# directory.
file(WRITE "${TEST_DIR}/memory-commands.txt"
  "gps 37 -122 3d\nsim-wifi\nexport\nquit\n")
execute_process(
  COMMAND "${RUNNER}" --output-dir "${TEST_DIR}/memory-out" --sinks memory
          --script "${TEST_DIR}/memory-commands.txt"
  RESULT_VARIABLE memory_result OUTPUT_VARIABLE memory_output)
if(NOT memory_result EQUAL 0 OR
   NOT memory_output MATCHES "\"sink\":\"memory\"" OR
   NOT memory_output MATCHES "\"csvRows\":1" OR
   NOT memory_output MATCHES "\"pcapFrames\":1" OR
   NOT memory_output MATCHES "\"type\":\"manifest\"")
  message(FATAL_ERROR "memory sink run failed:\n${memory_output}")
endif()
if(EXISTS "${TEST_DIR}/memory-out/wardrive.csv")
  message(FATAL_ERROR "memory sink unexpectedly wrote a CSV file")
endif()

# Host text BLE descriptor. The real /ble_custom.db binary schema is
# deliberately not parsed.
file(WRITE "${TEST_DIR}/ble_custom.db"
  "company 0x004C Apple, Inc.\n"
  "uuid 0000fff0-0000-1000-8000-00805f9b34fb Example Service\n")
file(WRITE "${TEST_DIR}/ble-commands.txt"
  "status\nble-lookup company 0x004C\n"
  "ble-lookup uuid 0000FFF0-0000-1000-8000-00805F9B34FB\nquit\n")
execute_process(
  COMMAND "${RUNNER}" --output-dir "${TEST_DIR}/ble-out"
          --ble-db "${TEST_DIR}/ble_custom.db"
          --script "${TEST_DIR}/ble-commands.txt"
  RESULT_VARIABLE ble_result OUTPUT_VARIABLE ble_output)
if(NOT ble_result EQUAL 0 OR
   NOT ble_output MATCHES "\"loaded\":true" OR
   NOT ble_output MATCHES "\"companies\":1" OR
   NOT ble_output MATCHES "\"uuids\":1" OR
   NOT ble_output MATCHES "Apple, Inc." OR
   NOT ble_output MATCHES "Example Service" OR
   NOT ble_output MATCHES "\"bleDbLoaded\":true")
  message(FATAL_ERROR "BLE descriptor run failed:\n${ble_output}")
endif()

# BLE Remote ID sighting, RF status, and PA restore-low behavior.
file(WRITE "${TEST_DIR}/drone-commands.txt"
  "gps 37 -122 3d\nsim-ble-drone\nstatus\nrf-status\n"
  "pa on\nrf-status\npa off\nrestore-rf\nquit\n")
execute_process(
  COMMAND "${RUNNER}" --output-dir "${TEST_DIR}/drone-out"
          --script "${TEST_DIR}/drone-commands.txt"
  RESULT_VARIABLE drone_result OUTPUT_VARIABLE drone_output)
if(NOT drone_result EQUAL 0 OR
   NOT drone_output MATCHES "\"drones\":1" OR
   NOT drone_output MATCHES "\"ble\":1" OR
   NOT drone_output MATCHES "ble-rid" OR
   NOT drone_output MATCHES "\"type\":\"rf\"" OR
   NOT drone_output MATCHES "\"paEnabled\":true" OR
   NOT drone_output MATCHES "\"paPinsRestoredLow\":true")
  message(FATAL_ERROR "drone/RF run failed:\n${drone_output}")
endif()

# Daemon mode still accepts scripted commands and exits cleanly on quit.
file(WRITE "${TEST_DIR}/daemon-commands.txt" "status\nquit\n")
execute_process(
  COMMAND "${RUNNER}" --daemon --output-dir "${TEST_DIR}/daemon-out"
          --script "${TEST_DIR}/daemon-commands.txt"
  RESULT_VARIABLE daemon_result OUTPUT_VARIABLE daemon_output)
if(NOT daemon_result EQUAL 0 OR
   NOT daemon_output MATCHES "\"state\":\"ready\"" OR
   NOT daemon_output MATCHES "\"state\":\"stopped\"" OR
   NOT daemon_output MATCHES "\"type\":\"status\"")
  message(FATAL_ERROR "daemon run failed:\n${daemon_output}")
endif()
