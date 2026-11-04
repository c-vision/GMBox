#!/bin/sh
# Metadata fixtures only, no virtual machine or Hypervisor calls.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
W=$(mktemp -d /private/tmp/gmbox-library.XXXXXX)
trap 'rm -rf "$W"' EXIT
cc -std=c99 -g -Wall -Wextra -Werror -Wno-format-truncation -fsanitize=address,undefined \
  "$ROOT/tests/hvf_memory_test.c" -o "$W/memory"
"$W/memory" "$ROOT/tools/qemu-virt-nvme-gic3-flash.dtb"
cc -std=c99 -g -Wall -Wextra -Werror -Wno-unused-parameter -Wno-format-truncation \
  -framework Foundation "$ROOT/tests/profile_test.c" "$ROOT/src/profile.c" "$ROOT/src/i18n.c" "$ROOT/src/vm.c" "$ROOT/src/util.c" -o "$W/profile"
"$W/profile" "$W"
cc -std=c99 -Wall -Wextra -Werror -framework Foundation "$ROOT/tests/i18n_test.c" "$ROOT/src/i18n.c" -o "$W/i18n"
"$W/i18n"
