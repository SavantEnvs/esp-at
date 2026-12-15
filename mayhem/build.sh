#!/usr/bin/env bash
#
# mayhem/build.sh — host build of the ESP-AT open-source parsers for fuzzing.
#
# Upstream only builds as ESP-IDF firmware for xtensa/riscv chips and links a closed-source,
# prebuilt AT core (components/at/lib/libesp32*_at_core.a); there is no host target and no host
# build system to drive. So the unmodified upstream sources that parse untrusted network input are
# compiled here directly against small host shims of the ESP-IDF/FreeRTOS/lwip headers they include
# (mayhem/shim/) and an in-memory socket/task mock (mayhem/harnesses/mock_net.c).
#
# cJSON (the web server's JSON parser, ESP-IDF's json component) comes from Debian's libcjson-dev,
# installed by mayhem/Dockerfile.
#
# The legacy compressed-OTA header (bootloader_custom_ota.h) belongs to the espressif/bootloader_support_plus
# managed component, which mayhem/Dockerfile caches under /opt/toolchains/deps.
#
# Outputs (mayhem/out/, gitignored):
#   fuzz_dns_server, fuzz_web_server, fuzz_compress_ota, fuzz_ota_cmd   libFuzzer targets (ASan+UBSan, DWARF 3)
#   fuzz_dns_server-standalone, fuzz_web_server-standalone   run-once reproducers
#   dns_selftest, web_selftest, compress_ota_selftest, ota_cmd_selftest                   known-answer tests run by mayhem/test.sh (normal flags)
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
M="$SRC/mayhem"
OUT="$M/out"
mkdir -p "$OUT/obj"

AT="$SRC/components/at"
# Feature switches of the sources compiled here (the sdkconfig options that gate them in
# components/at/CMakeLists.txt).
DEFS="-DCONFIG_AT_WEB_SERVER_SUPPORT=1 -DCONFIG_AT_WEB_CAPTIVE_PORTAL_ENABLE=1"
# mayhem/shim comes first so its esp_at.h stands in for the AT core's (closed-source) one.
INCS="-I$M/shim -I$M/harnesses -I$AT/private_include -I$AT/include -I/usr/include/cjson"
# UBSan's alignment check fires on every valid DNS query: upstream reads the 2-byte-aligned
# dns_question_t at whatever odd offset the name ends (at_web_dns_server.c parse_dns_request), which
# the ESP32 targets tolerate. Only that check is relaxed; ASan and the rest of UBSan stay halting.
FUZZ_CFLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -fno-sanitize=alignment"

# lsan_off: leaks are not the bug class fuzzed here (SPEC 6.2 item 15).
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$M/lsan_off.c" -o "$OUT/obj/lsan_off.o"

# 1) project + mock objects, sanitized (the fuzzed code is instrumented too).
$CC $FUZZ_CFLAGS $DEFS $INCS -fsanitize=fuzzer-no-link -c "$AT/src/at_web_dns_server.c" -o "$OUT/obj/at_web_dns_server.o"
$CC $FUZZ_CFLAGS $DEFS $INCS -c "$M/harnesses/mock_net.c" -o "$OUT/obj/mock_net.o"

# 2) the harness, linked twice: libFuzzer target + standalone reproducer.
DNS_OBJS=("$OUT/obj/at_web_dns_server.o" "$OUT/obj/mock_net.o" "$OUT/obj/lsan_off.o")
$CC $FUZZ_CFLAGS $DEFS $INCS $LIB_FUZZING_ENGINE "$M/harnesses/fuzz_dns_server.c" "${DNS_OBJS[@]}" \
    -o "$OUT/fuzz_dns_server"
$CC $FUZZ_CFLAGS $DEFS $INCS "$STANDALONE_FUZZ_MAIN" "$M/harnesses/fuzz_dns_server.c" "${DNS_OBJS[@]}" \
    -o "$OUT/fuzz_dns_server-standalone"

# web config server: the harness #includes at_web_server_cmd.c (to reset its file-scope state per
# input) and links the OTA glue and the DNS server it starts.
$CC $FUZZ_CFLAGS $DEFS $INCS -fsanitize=fuzzer-no-link -c "$AT/src/at_ota_api.c" -o "$OUT/obj/at_ota_api.o"
$CC $FUZZ_CFLAGS $DEFS $INCS -c "$M/harnesses/mock_web.c" -o "$OUT/obj/mock_web.o"
$CC $FUZZ_CFLAGS $DEFS $INCS -fsanitize=fuzzer-no-link -c "$M/harnesses/fuzz_web_server.c" -o "$OUT/obj/fuzz_web_server.o"
WEB_OBJS=("$OUT/obj/fuzz_web_server.o" "$OUT/obj/at_ota_api.o" "$OUT/obj/mock_web.o" "${DNS_OBJS[@]}")
$CC $FUZZ_CFLAGS $LIB_FUZZING_ENGINE "${WEB_OBJS[@]}" -lcjson -o "$OUT/fuzz_web_server"
$CC $FUZZ_CFLAGS "$STANDALONE_FUZZ_MAIN" "${WEB_OBJS[@]}" -lcjson -o "$OUT/fuzz_web_server-standalone"

# compressed OTA download (legacy esp-bootloader-plus v2 image format).
BSP_INC="/opt/toolchains/deps/bootloader_support_plus-0.4.2/src/include"
CDEFS="-DCONFIG_BOOTLOADER_COMPRESSED_ENABLED=1 -DCONFIG_ENABLE_LEGACY_ESP_BOOTLOADER_PLUS_V2_SUPPORT=1"
$CC $FUZZ_CFLAGS $CDEFS $INCS -I"$BSP_INC" -fsanitize=fuzzer-no-link -c "$AT/src/at_compress_ota.c" -o "$OUT/obj/at_compress_ota.o"
$CC $FUZZ_CFLAGS $CDEFS $INCS -c "$M/harnesses/mock_flash.c" -o "$OUT/obj/mock_flash.o"
OTA_OBJS=("$OUT/obj/at_compress_ota.o" "$OUT/obj/mock_flash.o" "$OUT/obj/lsan_off.o")
$CC $FUZZ_CFLAGS $CDEFS $INCS -I"$BSP_INC" $LIB_FUZZING_ENGINE "$M/harnesses/fuzz_compress_ota.c" "${OTA_OBJS[@]}" \
    -lz -lcrypto -o "$OUT/fuzz_compress_ota"
$CC $FUZZ_CFLAGS $CDEFS $INCS -I"$BSP_INC" "$STANDALONE_FUZZ_MAIN" "$M/harnesses/fuzz_compress_ota.c" "${OTA_OBJS[@]}" \
    -lz -lcrypto -o "$OUT/fuzz_compress_ota-standalone"

# AT+CIUPDATE / AT+CIPFWVER against the OTA server's HTTP responses.
ODEFS="-DCONFIG_AT_OTA_SUPPORT=1"
$CC $FUZZ_CFLAGS $ODEFS $INCS -fsanitize=fuzzer-no-link -c "$AT/src/at_ota_cmd.c" -o "$OUT/obj/at_ota_cmd.o"
$CC $FUZZ_CFLAGS $ODEFS $INCS -c "$M/harnesses/mock_http.c" -o "$OUT/obj/mock_http.o"
OTACMD_OBJS=("$OUT/obj/at_ota_cmd.o" "$OUT/obj/mock_http.o" "$OUT/obj/at_ota_api.o" "$OUT/obj/mock_web.o" "${DNS_OBJS[@]}")
$CC $FUZZ_CFLAGS $ODEFS $INCS $LIB_FUZZING_ENGINE "$M/harnesses/fuzz_ota_cmd.c" "${OTACMD_OBJS[@]}" -o "$OUT/fuzz_ota_cmd"
$CC $FUZZ_CFLAGS $ODEFS $INCS "$STANDALONE_FUZZ_MAIN" "$M/harnesses/fuzz_ota_cmd.c" "${OTACMD_OBJS[@]}" -o "$OUT/fuzz_ota_cmd-standalone"

# 3) the known-answer suite with normal flags (no sanitizers), run by mayhem/test.sh.
$CC -O1 $COVERAGE_FLAGS $DEFS $INCS "$AT/src/at_web_dns_server.c" "$M/harnesses/mock_net.c" \
    "$M/tests/dns_selftest.c" -o "$OUT/dns_selftest"
$CC -O1 $COVERAGE_FLAGS $DEFS $INCS "$AT/src/at_web_server_cmd.c" "$AT/src/at_ota_api.c" "$AT/src/at_web_dns_server.c" \
    "$M/harnesses/mock_net.c" "$M/harnesses/mock_web.c" "$M/tests/web_selftest.c" -lcjson -o "$OUT/web_selftest"
$CC -O1 $COVERAGE_FLAGS $CDEFS $INCS -I"$BSP_INC" "$AT/src/at_compress_ota.c" "$M/harnesses/mock_flash.c" \
    "$M/tests/compress_ota_selftest.c" -lz -lcrypto -o "$OUT/compress_ota_selftest"
mkdir -p "$OUT/obj-test"
$CC -O1 $COVERAGE_FLAGS $ODEFS $INCS -c "$AT/src/at_ota_cmd.c" -o "$OUT/obj-test/at_ota_cmd.o"
$CC -O1 $COVERAGE_FLAGS $ODEFS $INCS -c "$M/harnesses/mock_http.c" -o "$OUT/obj-test/mock_http.o"
$CC -O1 $COVERAGE_FLAGS $DEFS $INCS "$M/tests/ota_cmd_selftest.c" "$OUT/obj-test/at_ota_cmd.o" "$OUT/obj-test/mock_http.o" \
    "$AT/src/at_ota_api.c" "$AT/src/at_web_dns_server.c" "$M/harnesses/mock_web.c" "$M/harnesses/mock_net.c" \
    -o "$OUT/ota_cmd_selftest"

echo "built: $(ls "$OUT" | tr '\n' ' ')"
