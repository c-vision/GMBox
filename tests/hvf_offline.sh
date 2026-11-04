#!/bin/sh
# Tests the actual VMM entry and partial cleanup with link-time substitutes.
# No Hypervisor framework, VM, firmware or virtual disk is used.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
W=$(mktemp -d /private/tmp/gmbox-offline.XXXXXX)
trap 'rm -rf "$W"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
cc -std=c99 -O2 -Wall -Wextra -Werror -mmacosx-version-min=15.0 \
  "-DGMBOX_INSTANCE_LOCK_PATH=\"$W/instance.lock\"" -c "$ROOT/tools/hvf_win.c" -o "$W/main.o"
nm -u "$W/main.o" | awk '
  $NF ~ /^_hv_/ && $NF !~ /^_hv_vm_(config_create|create|destroy)$/ && $NF !~ /^_hv_gic_config_(create|set_distributor_base)$/ && $NF !~ /^_hv_(vcpus_exit|vcpu_destroy|vcpu_get_reg|vcpu_get_sys_reg)$/ {
    print ".globl " $NF; print $NF ":"; print "b _hvf_mock_unexpected"
  }' > "$W/stubs.S"
cc -O2 -Wall -Wextra -Werror -pthread "$W/main.o" "$ROOT/tests/hvf_entry_mock.c" "$W/stubs.S" -o "$W/entry"
otool -L "$W/entry" > "$W/deps"
if grep -q 'Hypervisor.framework' "$W/deps"; then echo 'Unsafe test linkage' >&2; exit 1; fi
: > "$W/disk.txt"; : > "$W/vars.txt"
run_fail() {
  set +e
  env -i TMPDIR="$W" PATH=/usr/bin:/bin GMBOX_DISK="$W/disk.txt" GMBOX_VARS="$W/vars.txt" "$@" "$W/entry" > "$W/out" 2>&1
  rc=$?
  set -e
  [ "$rc" = 1 ] || { cat "$W/out"; echo "Unexpected status $rc"; exit 1; }
}
run_fail
! grep -q MOCK "$W/out"
[ ! -e "$W/instance.lock" ]
run_fail GMBOX_ALLOW_VM_START=1 GMBOX_NVME_ASYNC=1
! grep -q MOCK "$W/out"
run_fail GMBOX_ALLOW_VM_START=1 GMBOX_MOCK_FAIL=config
grep -q 'MOCK config' "$W/out"
! grep -q 'MOCK create' "$W/out"
run_fail GMBOX_ALLOW_VM_START=1 GMBOX_MOCK_FAIL=create
grep -q 'MOCK create' "$W/out"
! grep -q 'MOCK destroy' "$W/out"
run_fail GMBOX_ALLOW_VM_START=1 GMBOX_MOCK_FAIL=gic
grep -q 'MOCK gic setup failure' "$W/out"
grep -q 'MOCK destroy' "$W/out"
! grep -q UNEXPECTED "$W/out"
echo 'PASS: actual entry gate, async rejection, partial setup failures and owner cleanup (mock linkage only)'
cc -std=c99 -O2 -Wall -Wextra -Werror -pthread -mmacosx-version-min=15.0 \
  "$ROOT/tests/hvf_cleanup_mock.c" "$ROOT/tests/hvf_entry_mock.c" "$W/stubs.S" -o "$W/cleanup"
env -i TMPDIR="$W" PATH=/usr/bin:/bin "$W/cleanup"
cc -std=c99 -O2 -Wall -Wextra -Werror -pthread -mmacosx-version-min=15.0 \
  "$ROOT/tests/hvf_usb_descriptor_mock.c" "$ROOT/tests/hvf_entry_mock.c" "$W/stubs.S" -o "$W/usb-descriptors"
env -i TMPDIR="$W" PATH=/usr/bin:/bin "$W/usb-descriptors"
cc -std=c99 -O2 -Wall -Wextra -Werror -pthread -mmacosx-version-min=15.0 \
  "$ROOT/tests/hvf_nvme_address_mock.c" "$ROOT/tests/hvf_entry_mock.c" "$W/stubs.S" -o "$W/nvme-address"
env -i TMPDIR="$W" PATH=/usr/bin:/bin "$W/nvme-address"



cc -std=c99 -Wall -Wextra -Werror -pthread -fsanitize=address,undefined -g \
  "$ROOT/tests/hvf_host_test.c" -o "$W/host"
"$W/host" "$W"
sh -n "$ROOT/tools/gmbox-cycle.sh"
# Calling the cycle harness without permission must fail before building/running.
set +e
env -i TMPDIR="$W" PATH=/usr/bin:/bin /bin/sh "$ROOT/tools/gmbox-cycle.sh" > "$W/cycle-out" 2>&1
rc=$?
set -e
[ "$rc" = 2 ]
grep -q 'VM cycles blocked' "$W/cycle-out"
echo 'PASS: cycle harness safety gate and shell syntax'
# Exercise fail-fast with a harmless shell child in an isolated fake project.
mkdir -p "$W/project/tools" "$W/project/build"
cp "$ROOT/tools/gmbox-cycle.sh" "$W/project/tools/gmbox-cycle.sh"
printf 'hvf-win:\n\t@true\n' > "$W/project/Makefile"
printf '#include <stdio.h>\nint main(void){puts("0 0");return 0;}\n' > "$W/project/tools/fbstat.c"
cat > "$W/project/build/hvf_win" <<'CHILD'
#!/bin/sh
printf 'invoked\n' >> "$GMBOX_VARS"
exit 17
CHILD
chmod +x "$W/project/build/hvf_win"
set +e
env -i TMPDIR="$W" PATH=/usr/bin:/bin GMBOX_ALLOW_VM_START=1 GMBOX_TEST_PASSWORD=offline \
  /bin/sh "$W/project/tools/gmbox-cycle.sh" 3 "$W/disk.txt" "$W/vars.txt" "$W/harness" > "$W/harness-out" 2>&1
rc=$?
set -e
[ "$rc" = 1 ] || { cat "$W/harness-out"; echo "Harness status: $rc"; exit 1; }
[ "$(wc -l < "$W/vars.txt" | tr -d ' ')" = 1 ] || { cat "$W/harness-out"; cat "$W/vars.txt"; exit 1; }
grep -q 'cycle=1 result=early-exit.*exit=17' "$W/harness/cycles.log" || { cat "$W/harness-out"; cat "$W/harness/cycles.log"; exit 1; }
! grep -q 'cycle=2' "$W/harness/cycles.log"
echo 'PASS: cycle harness stops on first failed child, preserves real exit=17, no second launch (shell fixture only)'
