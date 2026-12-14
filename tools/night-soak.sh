#!/usr/bin/env bash
# Overnight soak with self-recovery, for an unattended run.
#
#   NODE_PW=secret tools/night-soak.sh 07:30
#
# Runs loadtest.py with a soak that fills the time until the given clock time,
# restarts it if it dies early, and reboots the node if it stops answering for
# 10 minutes. One log file: docs/testruns/<date>-night.log.
#
# The node reboot is logged as "WATCHDOG" so the morning review can tell a
# rescue reboot from a firmware crash (reset_reason shows which).
set -u
cd "$(dirname "$0")/.." || exit 1
HOST=10.80.211.251
COM=COM28
LOG="docs/testruns/$(date +%Y-%m-%d)-night.log"
[ -n "${NODE_PW:-}" ] || { echo "NODE_PW is not set" >&2; exit 1; }

end=$(date -d "tomorrow ${1:-07:30}" +%s)
if [ "$end" -lt "$(date +%s)" ]; then end=$(date -d "${1:-07:30}" +%s); [ "$end" -lt "$(date +%s)" ] && end=$((end + 86400)); fi

say() { echo "$(date '+%F %T') $*" | tee -a "$LOG"; }

say "plan: soak until $(date -d "@$end" '+%F %T'), 8 links, audio, PTT, COM28"
say "self-recovery: supervisor restart, link redial (5 tries), node reboot after 10 min silent"

# Watchdog: reboot the node if it stops answering. Separate subshell so a hung
# soak cannot stop the recovery.
(
    fails=0
    while [ "$(date +%s)" -lt "$end" ]; do
        sleep 120
        if curl -sf -m 6 "http://$HOST/api/status" -o /dev/null; then
            fails=0
            continue
        fi
        fails=$((fails + 1))
        say "WATCHDOG: no answer from $HOST (${fails}x2 min)"
        if [ "$fails" -ge 5 ]; then
            say "WATCHDOG: rebooting the node after 10 minutes with no answer"
            ck=$(mktemp)
            curl -s -m 8 -c "$ck" -H 'Content-Type: application/json' \
                -d "{\"password\":\"$NODE_PW\"}" "http://$HOST/api/login" >/dev/null
            curl -s -m 8 -b "$ck" -H 'Content-Type: application/json' -d '{}' "http://$HOST/api/reboot"
            rm -f "$ck"
            echo
            fails=0
            sleep 180
        fi
    done
) &
WD=$!

while [ "$(date +%s)" -lt "$end" ]; do
    left=$(( (end - $(date +%s)) / 60 - 7 ))   # 7 min for the phases before the soak
    [ "$left" -lt 5 ] && break
    t0=$(date +%s)
    NODE_PW="$NODE_PW" python tools/loadtest.py --host "$HOST" --com "$COM" \
        --soak "$left" --audio --ptt \
        --link 1997:T --link 634930:T \
        --link 4932:M --link 27588:M --link 27589:M --link 27590:M \
        --link 55553:M --link 59434:M \
        --reconnect 1997 --reconnect 634930 --reconnect 4932 \
        --reconnect 27588 --reconnect 27589 --reconnect 27590 \
        --reconnect 55553 --reconnect 59434 \
        2>&1 | tee -a "$LOG"
    rc=${PIPESTATUS[0]}
    ran=$(( $(date +%s) - t0 ))
    # loadtest opens the console log with "w": keep each run's copy before a restart
    [ -s loadtest-console.log ] && cp loadtest-console.log "docs/testruns/$(date +%F-%H%M)-console.log"
    say "soak process ended rc=$rc after ${ran}s"
    [ $(( $(date +%s) + 600 )) -ge "$end" ] && break     # it ran to the end: done
    if [ "$ran" -lt 90 ]; then
        say "it died at once; waiting 5 min before the restart (check COM28 is free)"
        sleep 300
    else
        sleep 30
    fi
done

kill "$WD" 2>/dev/null
say "night soak finished"
rm -f /tmp/ck*txt
