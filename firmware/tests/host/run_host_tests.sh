#!/usr/bin/env bash
# Run from any directory within a checkout. Do not disable assertions.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
mode=${1:-sanitized}
case "$mode" in
  sanitized) flags=(-g -O1 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie);;
  optimized) flags=(-g -O2 -Wall -Wextra -Werror -pedantic);;
  *) printf 'Unknown test mode: %s\n' "$mode" >&2; exit 2;;
esac
src=firmware/libraries/MarineProtocol/src
tests=firmware/tests/host
vendor="$src/vendor/ascon"
build=$(mktemp -d)
trap 'rm -rf -- "$build"' EXIT
"${CC:-gcc}" -std=c99 "${flags[@]}" -c "$vendor/aead.c" -o "$build/ascon.o"
for test in "$tests"/*_test.cpp; do
  name=$(basename "$test" .cpp)
  objects=()
  case "$name" in
    ascon_kat_test|ascon_wrapper_test|secure_packet_test|*_crypto_test) objects=("$build/ascon.o");;
  esac
  "${CXX:-g++}" -std=c++11 "${flags[@]}" -I"$src" -I"$vendor" -I"$tests/fakes" "$test" "${objects[@]}" -o "$build/$name"
  if [[ "$name" == ascon_kat_test ]]; then
    "$build/$name" "$tests/vectors/ascon-aead128.txt"
  else
    "$build/$name"
  fi
done
printf 'Marine host suite (%s): PASS\n' "$mode"
