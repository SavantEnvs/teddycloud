#!/usr/bin/env bash
# mayhem/build.sh — build teddycloud's fuzz harnesses and its C unit-test runner.
# Runs in the commit image as `mayhem` in /mayhem; re-runnable and offline (all deps are git
# submodules checked out with the tree).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export CC CXX
cd "$SRC"

# 1) The unit-test runner (tests/c, upstream's `make test_c` recipe, normal flags) -> bin/test_c.
#    Built here so mayhem/test.sh only runs it. make test_c also runs it; that run is the same
#    suite test.sh runs again.
# upstream builds and runs it with gcc; clang rejects a string literal in test_zip_writer.c.
make test_c CC="gcc ${COVERAGE_FLAGS}" >/dev/null

# 2) The whole project (every upstream object under obj/) with the sanitizers + SanCov, through
#    upstream's Makefile. Its own sanitizer switch is gcc-style, so it is off (NO_SANITIZERS=2,
#    which also fixes its -lm link order) and the base's flags come in through CFLAGS/LFLAGS.
#    OPTI_LEVEL is appended after the Makefile's -ggdb, so -gdwarf-3 wins.
# -fno-sanitize=function: protobuf-c calls every generated message init through a generic
# ProtobufCMessage pointer, so UBSan's function-type check fires on the first RTNL/freshness frame.
UBSAN_RELAX="-fno-sanitize=function"
CFLAGS="$SANITIZER_FLAGS $UBSAN_RELAX -fsanitize=fuzzer-no-link -Wno-unknown-warning-option" \
LFLAGS="$SANITIZER_FLAGS $UBSAN_RELAX -fsanitize=fuzzer-no-link" \
  make build NO_SANITIZERS=2 NO_WARN_FAIL=1 OPTI_LEVEL="-O1 $DEBUG_FLAGS" -j"$MAYHEM_JOBS"

# 3) Harnesses: link each against every project object except main.o (the CLI's main()).
mapfile -t OBJS < <(find obj -name '*.o' ! -path 'obj/src/main.o' | LC_ALL=C sort)
INCS=$(make -s -f Makefile -f - print-includes <<'MK'
print-includes:
	@echo $(INCLUDES)
MK
)
DEFS="-D GPL_LICENSE_TERMS_ACCEPTED -D TRACE_NOPATH_FILE -D HTTP_SERVER_MAX_CONNECTIONS=32 -DUSE_ALLOCA -DOPUS_BUILD -DFFMPEG_DECODING"
mkdir -p mayhem/out
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.c -o mayhem/out/lsan_off.o
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o mayhem/out/standalone_main.o

build_harness() { # <name> <source> [extra cflags]
  local name="$1" src="$2"; shift 2
  $CC $SANITIZER_FLAGS $UBSAN_RELAX -fsanitize=fuzzer-no-link $DEBUG_FLAGS -O1 -D_GNU_SOURCE $DEFS $INCS "$@" \
      -c "$src" -o "mayhem/out/$name.o"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "mayhem/out/$name.o" "${OBJS[@]}" \
      mayhem/out/lsan_off.o -pthread -lm -o "/mayhem/$name"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS mayhem/out/standalone_main.o "mayhem/out/$name.o" "${OBJS[@]}" \
      mayhem/out/lsan_off.o -pthread -lm -o "/mayhem/$name-standalone"
}
H=mayhem/harnesses
build_harness fuzz_http_web     $H/fuzz_http.c -DTC_API_PORT=0
build_harness fuzz_http_api     $H/fuzz_http.c -DTC_API_PORT=1
build_harness fuzz_taf          $H/fuzz_taf.c
build_harness fuzz_esp32        $H/fuzz_esp32.c
build_harness fuzz_tonies_json  $H/fuzz_tonies_json.c
build_harness fuzz_tap          $H/fuzz_tap.c
build_harness fuzz_content_json $H/fuzz_content_json.c
build_harness fuzz_settings     $H/fuzz_settings.c
build_harness fuzz_cert         $H/fuzz_cert.c
echo "build.sh: done"
