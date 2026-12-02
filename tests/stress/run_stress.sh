#!/bin/bash
# Overhead and stress runs against the real Proctor window on a virtual display (Xvfb).
#
#   tests/stress/run_stress.sh <Proctor binary> <tests build dir> <results dir> [overhead|stress|all]
#
# Needs: Xvfb, xdotool, imagemagick (import). Run as a normal user.
# Writes overhead.csv, stress.csv and screenshots/ into the results dir.
set -u
APP=$1
TB=$2
OUT=$3
PART=${4:-all}
mkdir -p "$OUT/screenshots"
export DISPLAY=:77 LANG=C.UTF-8 NO_AT_BRIDGE=1
unset WAYLAND_DISPLAY
HZ=$(getconf CLK_TCK)
CORES=$(nproc)
WARMUP=${WARMUP:-10}
MEASURE=${MEASURE:-45}

Xvfb :77 -screen 0 1280x800x24 -nolisten tcp >/dev/null 2>&1 &
XVFB=$!
sleep 2
trap 'kill $XVFB 2>/dev/null' EXIT

APPPID=""
WIN=""
APPHOME=""

start_app() { # $1 = optional HOME to use
    APPHOME=${1:-$(mktemp -d)}
    HOME=$APPHOME "$APP" >/dev/null 2>&1 &
    APPPID=$!
    WIN=""
    for _ in $(seq 100); do
        WIN=$(xdotool search --onlyvisible --pid "$APPPID" 2>/dev/null | head -1)
        [ -n "$WIN" ] && break
        sleep 0.1
    done
    sleep 2
}

stop_app() {
    kill "$APPPID" 2>/dev/null
    wait "$APPPID" 2>/dev/null
    rm -rf "$APPHOME"
}

alive() { kill -0 "$APPPID" 2>/dev/null && echo yes || echo no; }

click() { xdotool mousemove --window "$WIN" "$1" "$2" click 1 >/dev/null 2>&1; sleep 0.4; }

# Window is 1180x760 at (0,0): tab bar and toggle buttons at fixed positions.
view() {
    case $1 in
        list)        click 176 20; click 890 74; click 1067 74 ;;
        graph)       click 176 20; click 890 74; click 1127 74 ;;
        pid-list)    click 176 20; click 976 74; click 1067 74 ;;
        pid-graph)   click 176 20; click 976 74; click 1127 74 ;;
        performance) click 283 20 ;;
        activity)    click 380 20 ;;
    esac
}

shot() { import -window "$WIN" "$OUT/screenshots/$1.png" 2>/dev/null; }

cpu_ticks() { awk '{print $14 + $15}' "/proc/$APPPID/stat" 2>/dev/null || echo 0; }
rss_kb() { awk '/^VmRSS/ {print $2}' "/proc/$APPPID/status" 2>/dev/null || echo 0; }

# sample SECONDS -> "cpu_one_core_% cpu_machine_% rss_avg_MB rss_max_MB"
sample() {
    local secs=$1 t0 t1 c0 c1 sum=0 max=0 n=0 r
    t0=$(date +%s.%N)
    c0=$(cpu_ticks)
    for _ in $(seq "$secs"); do
        sleep 1
        r=$(rss_kb)
        sum=$((sum + r))
        n=$((n + 1))
        [ "$r" -gt "$max" ] && max=$r
    done
    c1=$(cpu_ticks)
    t1=$(date +%s.%N)
    awk -v c0="$c0" -v c1="$c1" -v t0="$t0" -v t1="$t1" -v hz="$HZ" -v cores="$CORES" -v sum="$sum" -v n="$n" -v max="$max" \
        'BEGIN { core = (c1 - c0) / hz / (t1 - t0) * 100; printf "%.2f %.3f %.1f %.1f", core, core / cores, sum / n / 1024, max / 1024 }'
}

process_count() { ls /proc | grep -c '^[0-9]*$'; }

bg_start() { # spawn_many COUNT -> sets BGPGID
    "$TB/spawn_many" "$1" 900 2>/dev/null > /tmp/bg.pid &
    sleep 1
    BGPGID=$(head -1 /tmp/bg.pid)
    while [ "$(process_count)" -lt "$1" ]; do sleep 0.5; done
    sleep 2
}
bg_stop() { kill -- -"$BGPGID" 2>/dev/null; sleep 2; }

overhead_row() { # label view
    view "$2"
    sleep "$WARMUP"
    local s
    s=$(sample "$MEASURE")
    echo "$1,$2,$(process_count),${s// /,}" | tee -a "$OUT/overhead.csv"
}

run_overhead_idle() {
    echo "load,view,processes,cpu_one_core_pct,cpu_machine_pct,rss_avg_mb,rss_max_mb" > "$OUT/overhead.csv"
    start_app
    for v in list graph performance activity; do overhead_row idle "$v"; done
    shot overhead-idle-graph
    stop_app
}

run_overhead_load() {
    for n in 1000 5000 10000; do
        bg_start "$n"
        start_app
        overhead_row "+$n processes" list
        overhead_row "+$n processes" graph
        [ "$n" = 10000 ] && { view list; sleep 2; shot stress-10000-list; view graph; sleep 3; shot stress-10000-graph; }
        stop_app
        bg_stop
    done
}

stress_row() { # scenario result details
    echo "$1,$2,$3" | tee -a "$OUT/stress.csv"
}

run_stress() {
    echo "scenario,proctor_alive,details" > "$OUT/stress.csv"

    # 1) Process churn: thousands of short-lived processes per second for 60 s.
    start_app
    view list
    f0=$(awk '/^processes/ {print $2}' /proc/stat)
    ( end=$((SECONDS + 60)); while [ $SECONDS -lt $end ]; do for _ in $(seq 200); do /bin/true & done; wait; done ) &
    CHURN=$!
    s=$(sample 60)
    wait $CHURN 2>/dev/null
    f1=$(awk '/^processes/ {print $2}' /proc/stat)
    stress_row "process churn (60 s)" "$(alive)" "$(( (f1 - f0) / 60 )) new processes per second; cpu one core / machine / rss avg / rss max: $s"
    shot stress-churn

    # 2) A deep process chain in the per-process views (recursive tree building).
    #    Creating a chain gets slower with depth, so wait until it is complete (at most 200 s).
    for depth in 3000; do
        "$TB/fork_chain" "$depth" 900 > /tmp/chain.pid &
        sleep 1
        CHAINPGID=$(head -1 /tmp/chain.pid)
        for _ in $(seq 200); do
            [ "$(pgrep -g "$CHAINPGID" | wc -l)" -ge "$depth" ] && break
            sleep 1
        done
        reached=$(pgrep -g "$CHAINPGID" | wc -l)
        view pid-list
        sleep 6
        a1=$(alive)
        [ "$a1" = yes ] && shot "stress-chain-$depth-pid-list"
        if [ "$a1" = yes ]; then view pid-graph; sleep 6; fi
        a2=$(alive)
        [ "$a2" = yes ] && shot "stress-chain-$depth-pid-graph"
        stress_row "process chain depth $depth" "$a2" "depth reached: $reached; pid-list view alive: $a1; pid-graph view alive: $a2; processes: $(process_count)"
        kill -- -"$CHAINPGID" 2>/dev/null
        sleep 3
        if [ "$a2" = no ]; then stop_app; start_app; fi
    done
    view list

    # 3) 1,000 zombies.
    "$TB/make_zombies" 1000 900 > /tmp/zombies.pid &
    sleep 4
    ZPID=$(head -1 /tmp/zombies.pid)
    s=$(sample 10)
    stress_row "1000 zombie processes" "$(alive)" "zombies: $(awk '$3=="Z"' /proc/[0-9]*/stat 2>/dev/null | wc -l); $s"
    shot stress-zombies
    kill "$ZPID" 2>/dev/null
    sleep 2

    # 4) Every core busy.
    BUSY=()
    for _ in $(seq "$CORES"); do
        ( while :; do :; done ) &
        BUSY+=($!)
    done
    sleep 3
    view performance
    s=$(sample 20)
    stress_row "all $CORES cores at 100 %" "$(alive)" "$s"
    shot stress-cpu-saturation
    kill "${BUSY[@]}" 2>/dev/null
    sleep 2

    # 5) Half the memory in use.
    half=$(awk '/MemTotal/ {print int($2 / 1024 / 2)}' /proc/meminfo)
    python3 -c "import time; b = b'x' * ($half * 1024 * 1024); time.sleep(60)" & # filled, so the pages are really used
    MEMHOG=$!
    sleep 15
    s=$(sample 10)
    stress_row "${half} MB allocated (half the RAM)" "$(alive)" "$s"
    shot stress-memory
    kill $MEMHOG 2>/dev/null
    view list
    stop_app

    # 6) Large audit log at start-up (200,000 lines, about 30 MB).
    H=$(mktemp -d)
    mkdir -p "$H/.local/share/lpm"
    now=$(date -Iseconds)
    awk -v now="$now" 'BEGIN { for (i = 1; i <= 200000; i++) printf "{\"action\":\"signal\",\"name\":\"p%d\",\"pid\":%d,\"result\":\"SIGTERM accepted\",\"time\":\"%s\",\"user\":\"tester\"}\n", i, i, now }' \
        > "$H/.local/share/lpm/audit.log"
    t0=$(date +%s%N)
    start_app "$H"
    t1=$(date +%s%N)
    view activity
    sleep 1
    s=$(sample 5)
    stress_row "200000-line audit log at start-up" "$(alive)" "window shown after $(( (t1 - t0) / 1000000 - 2000 )) ms; $s"
    shot stress-big-audit-log
    stop_app
}

# Start-up time: launch until the window is on screen, five cold starts.
run_startup() {
    echo "run,window_shown_ms" > "$OUT/startup.csv"
    for i in 1 2 3 4 5; do
        APPHOME=$(mktemp -d)
        t0=$(date +%s%N)
        HOME=$APPHOME "$APP" >/dev/null 2>&1 &
        APPPID=$!
        until xdotool search --onlyvisible --pid "$APPPID" >/dev/null 2>&1; do sleep 0.01; done
        t1=$(date +%s%N)
        echo "$i,$(( (t1 - t0) / 1000000 ))" | tee -a "$OUT/startup.csv"
        sleep 1
        stop_app
    done
}

case $PART in
    startup) run_startup ;;
    overhead-idle) run_overhead_idle ;;
    overhead-load) run_overhead_load ;;
    overhead) run_overhead_idle; run_overhead_load ;;
    stress) run_stress ;;
    all) run_overhead_idle; run_overhead_load; run_stress ;;
esac
echo "done: $PART"
