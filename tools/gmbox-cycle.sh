#!/bin/sh
# Explicitly authorized native-only tests. Stop the batch on the first failure.
# GMBOX_ALLOW_VM_START=1 GMBOX_TEST_PASSWORD=... script cycles disk.raw vars.fd workdir
set -eu
[ "${GMBOX_ALLOW_VM_START:-}" = 1 ] || {
  echo 'VM cycles blocked: explicit live-test authorization is required.' >&2; exit 2;
}
N=${1:?cycles}; DISK=${2:?disk}; VARS=${3:?vars}; W=${4:?absolute session workdir}
PW=${GMBOX_TEST_PASSWORD:?set GMBOX_TEST_PASSWORD}
case "$N" in ''|*[!0-9]*|0) echo 'Invalid cycle count' >&2; exit 2;; esac
for path in "$DISK" "$VARS" "$W"; do
  case "$path" in /*) ;; *) echo 'Absolute paths required' >&2; exit 2;; esac
done
ROOT=$(cd "$(dirname "$0")/.." && pwd)
# Never erase a previous test or start a second harness on the same workdir.
mkdir "$W" || exit 1
cc -O2 -o "$W/fbstat" "$ROOT/tools/fbstat.c"
make -C "$ROOT" hvf-win >/dev/null
now() { perl -MTime::HiRes=time -e 'printf "%.1f",time'; }
el() { perl -e "printf '%.1f', $(now)-$1"; }
expired() { perl -e "exit(($(el "$t0") > $1) ? 0 : 1)"; }
pid=''
fifo="$W/in.fifo"; log="$W/cycles.log"
stop_child() {
  [ -n "$pid" ] || return 0
  if kill -0 "$pid" 2>/dev/null; then
    kill -TERM "$pid" 2>/dev/null || true
    n=0
    while kill -0 "$pid" 2>/dev/null && [ "$n" -lt 100 ]; do
      sleep 0.1; n=$((n+1))
    done
    if kill -0 "$pid" 2>/dev/null; then
      echo "Child $pid did not stop; batch aborted, no new VM will be started." >&2
      return 1
    fi
  fi
  wait "$pid" 2>/dev/null || true
  pid=''
}
cleanup() {
  if stop_child; then
    exec 3>&-
    rm -f "$fifo"
  fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
# FD 3 keeps both FIFO ends open so a dead guest cannot block a shell write.
for i in $(seq 1 "$N"); do
  mkfifo "$fifo"
  exec 3<>"$fifo"
  t0=$(now)
  (
    cd "$ROOT"
    exec env GMBOX_INPUT="$fifo" GMBOX_AUTOENTER=1 GMBOX_FB_DUMP="$W/screen.bmp" \
      GMBOX_FB_INTERVAL=2 GMBOX_DISK="$DISK" GMBOX_VARS="$VARS" \
      GMBOX_WATCHDOG_SEC=900 "$ROOT/build/hvf_win"
  ) >"$W/vm$i.log" 2>&1 </dev/null &
  pid=$!
  tl=''; td=''; res=ok; ts=''; rc=na
  while :; do
    if ! kill -0 "$pid" 2>/dev/null; then res=early-exit; break; fi
    st=$("$W/fbstat" "$W/screen.bmp" 2>/dev/null) || st='0 0'
    cw=${st% *}; lum=${st#* }
    if [ "$(echo "$cw > 0.2" | bc)" = 1 ] && [ "$lum" -lt 100 ]; then tl=$(el "$t0"); break; fi
    lim=150; [ "$i" != 1 ] || lim=300
    if expired "$lim"; then res=timeout-lock; break; fi
    sleep 0.5
  done
  if [ "$res" = ok ]; then
    sleep 3; printf 'key space\n' >&3; sleep 4
    printf 'type %s\nwait 300\nkey enter\n' "$PW" >&3
    while :; do
      if ! kill -0 "$pid" 2>/dev/null; then res=early-exit; break; fi
      st=$("$W/fbstat" "$W/screen.bmp" 2>/dev/null) || st='0 0'; lum=${st#* }
      if [ "$lum" -gt 200 ]; then td=$(el "$t0"); break; fi
      if expired 150; then res=timeout-desktop; break; fi
      sleep 0.5
    done
  fi
  if [ "$res" = ok ]; then
    sleep 5
    ts0=$(now)
    printf 'key win+r\nwait 1500\ntype shutdown /s /t 0\nwait 300\nkey enter\n' >&3
    k=0
    while kill -0 "$pid" 2>/dev/null && [ "$k" -lt 240 ]; do
      sleep 0.5; k=$((k+1))
      [ "$k" != 40 ] || printf 'key enter\n' >&3
    done
    if kill -0 "$pid" 2>/dev/null; then
      res=timeout-shutdown
    else
      rc=0
      wait "$pid" || rc=$?
      pid=''
      [ "$rc" = 0 ] || res=failed-exit
    fi
    ts=$(el "$ts0")
  fi
  if [ "$res" != ok ] && [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then
    rc=0
    wait "$pid" || rc=$?
    pid=''
  fi
  printf 'cycle=%s result=%s lock=%ss desktop=%ss shutdown=%ss exit=%s\n' \
    "$i" "$res" "${tl:-na}" "${td:-na}" "${ts:-na}" "$rc" | tee -a "$log"
  if [ "$res" != ok ]; then
    exit 1
  fi
  exec 3>&-
  rm -f "$fifo"
  [ ! -f "$W/screen.bmp" ] || mv "$W/screen.bmp" "$W/last$i.bmp"
done
printf 'done: %s/%s cycles ok\n' "$N" "$N" | tee -a "$log"
