lab3_report := "lab3/report"

lab3_1_out := "out/lab3-stage1"
lab3_1_bin := "out/build/linux-release/lab3/lab3_stage1"

lab3_data := "lab3/data"
lab3_host := "127.0.0.1"
lab3_2_out := "out/lab3-stage2"
lab3_2_bin := "out/build/linux-release/lab3/lab3_stage2"
lab3_2_rates_blocking_128 := "25,30,35,40,45,50"
lab3_2_rates_blocking_256 := "25,50,75,100"
lab3_2_rates_async := "25,50,75,100,150,200,300,350"
lab3_2_seconds := "20"
lab3_2_warmup := "5"
lab3_2_port := "7700"

_make_lab3_1_out:
    mkdir -p {{lab3_1_out}}

_clean_lab3_1_out:
    rm -rf {{lab3_1_out}}

run_lab3_1 impl="seq" threads="1" threshold="1": build_release _make_lab3_1_out
    #!/usr/bin/env bash
    set -euo pipefail
    out="{{lab3_1_out}}/{{impl}}-t{{threads}}-thr{{threshold}}.txt"
    log="{{lab3_1_out}}/{{impl}}-t{{threads}}-thr{{threshold}}.log"
    {{lab3_1_bin}} --impl {{impl}} --threads {{threads}} --threshold {{threshold}} --warmup 1 --repeat 5 --stats > "$out" 2> "$log"
    lab3/student-cpp/check.sh "$out"

run_lab3_1_speedup: (run_lab3_1 "seq" "1" "1") (run_lab3_1 "th" "1" "1") (run_lab3_1 "th" "2" "1") (run_lab3_1 "th" "4" "1") (run_lab3_1 "th" "8" "1") (run_lab3_1 "th" "16" "1") (run_lab3_1 "tbb" "1" "1") (run_lab3_1 "tbb" "2" "1") (run_lab3_1 "tbb" "4" "1") (run_lab3_1 "tbb" "8" "1") (run_lab3_1 "tbb" "16" "1")

run_lab3_1_threshold: (run_lab3_1 "th" "8" "1") (run_lab3_1 "th" "8" "2") (run_lab3_1 "th" "8" "4") (run_lab3_1 "th" "8" "8") (run_lab3_1 "th" "8" "16") (run_lab3_1 "th" "8" "32") (run_lab3_1 "th" "8" "64") (run_lab3_1 "tbb" "8" "1") (run_lab3_1 "tbb" "8" "2") (run_lab3_1 "tbb" "8" "4") (run_lab3_1 "tbb" "8" "8") (run_lab3_1 "tbb" "8" "16") (run_lab3_1 "tbb" "8" "32") (run_lab3_1 "tbb" "8" "64")

run_lab3_1_all: _clean_lab3_1_out run_lab3_1_speedup run_lab3_1_threshold

lab3_1_plots:
    mkdir -p "{{lab3_report}}/data" "{{lab3_report}}/img"
    rm -f "{{lab3_report}}"/data/stage1-*.csv
    rm -f "{{lab3_report}}"/img/stage1-*.png "{{lab3_report}}"/img/stage1-*.svg

    python3 "{{lab3_report}}/stage1-collect.py" --input "{{lab3_1_out}}" --out "{{lab3_report}}"

    cd "{{lab3_report}}" && gnuplot stage1-speedup.gp
    cd "{{lab3_report}}" && gnuplot stage1-threshold.gp
    cd "{{lab3_report}}" && gnuplot stage1-threads.gp

run_lab3_mock:
    lab3/student-cpp/run-mock.sh

gen_lab3_schedule:
    lab3/student-cpp/gen.sh

run_lab3_2 impl="blocking" rate="25" *args: build_release
    {{lab3_2_bin}} --data {{lab3_data}} --impl {{impl}} --rate {{rate}} {{args}}

_make_lab3_2_out:
    mkdir -p {{lab3_2_out}}

_clean_lab3_2_out:
    rm -rf {{lab3_2_out}}

# Sweep one implementation over comma-separated rates until the first `fails`.
# Extra *opts are passed to the harness as `--opt key=value` (e.g. margin=5).
lab3_2_measure impl rates pool="" seconds=lab3_2_seconds warmup=lab3_2_warmup *opts: _make_lab3_2_out build_release
    #!/usr/bin/env bash
    set -euo pipefail

    BIN="{{lab3_2_bin}}"
    IMPL="{{impl}}"
    POOL="{{pool}}"
    RATES="{{rates}}"
    SECONDS_PER_RATE="{{seconds}}"
    WARMUP="{{warmup}}"
    EXTRA_OPTS=()

    LABEL=$IMPL
    if [ -n "$POOL" ]; then
        LABEL="$IMPL-pool$POOL"
        EXTRA_OPTS+=(--opt "pool=$POOL")
    fi
    for opt in {{opts}}; do
        EXTRA_OPTS+=(--opt "$opt")
    done

    port_open() {
        (exec 3<>"/dev/tcp/{{lab3_host}}/{{lab3_2_port}}") >/dev/null 2>&1
    }

    MOCK_PID=""
    cleanup() {
        if [ -n "$MOCK_PID" ]; then
            kill "$MOCK_PID" 2>/dev/null || true
            wait "$MOCK_PID" 2>/dev/null || true
        fi
    }
    trap cleanup EXIT INT TERM

    if port_open; then
        echo "using the mock already listening on {{lab3_host}}:{{lab3_2_port}}"
    else
        echo "starting the mock on {{lab3_host}}:{{lab3_2_port}}"
        lab3/student-cpp/run-mock.sh --port {{lab3_2_port}} >"{{lab3_2_out}}/mock.log" 2>&1 &
        MOCK_PID=$!

        ready=0
        for _ in $(seq 1 200); do
            if ! kill -0 "$MOCK_PID" 2>/dev/null; then
                echo "mock exited during startup:" >&2
                cat "{{lab3_2_out}}/mock.log" >&2 || true
                exit 1
            fi
            if port_open; then
                ready=1
                break
            fi
            sleep 0.05
        done
        if [ "$ready" != 1 ]; then
            echo "mock did not start on {{lab3_host}}:{{lab3_2_port}}" >&2
            exit 1
        fi
    fi

    rm -f "{{lab3_2_out}}/$LABEL"-r*.txt "{{lab3_2_out}}/$LABEL"-r*.log

    echo "measuring $LABEL: rates=$RATES, ${SECONDS_PER_RATE}s + ${WARMUP}s warm-up per rate"

    first_fail=""
    IFS=',' read -r -a RATE_LIST <<< "$RATES"
    for rate in "${RATE_LIST[@]}"; do
        rate=${rate//[[:space:]]/}
        [ -n "$rate" ] || continue

        txt="{{lab3_2_out}}/$LABEL-r$rate.txt"
        log="{{lab3_2_out}}/$LABEL-r$rate.log"

        if ! "$BIN" \
            --data {{lab3_data}} \
            --impl "$IMPL" \
            --rate "$rate" \
            --seconds "$SECONDS_PER_RATE" \
            --warmup "$WARMUP" \
            --host {{lab3_host}} \
            --port {{lab3_2_port}} \
            "${EXTRA_OPTS[@]}" >"$txt" 2>"$log"; then
            echo "harness failed at rate $rate; see $log" >&2
            cat "$log" >&2 || true
            exit 1
        fi

        row=$(grep -E '^[[:space:]]+[0-9]+([.][0-9]+)?[[:space:]]' "$txt" | tail -n 1 || true)
        if [ -z "$row" ]; then
            echo "no result row in $txt" >&2
            exit 1
        fi
        echo "$row"

        status=$(awk '{print $NF}' <<< "$row")
        if [ "$status" = "fails" ]; then
            first_fail=$rate
            echo "first fails for $LABEL: rate=$rate"
            break
        fi
    done

    if [ -z "$first_fail" ]; then
        echo "no fails in the measured range for $LABEL"
    fi

run_lab3_2_sweep impl rates pool="" *opts: (lab3_2_measure impl rates pool lab3_2_seconds lab3_2_warmup opts)

run_lab3_2_blocking pool="128" rates="25,30,35,40,45,50" seconds=lab3_2_seconds warmup=lab3_2_warmup: (lab3_2_measure "blocking" rates pool seconds warmup)

run_lab3_2_async rates="25,50,75,100,150,200,300,350" seconds=lab3_2_seconds warmup=lab3_2_warmup: (lab3_2_measure "async" rates "" seconds warmup)

run_lab3_2_all: _clean_lab3_2_out (lab3_2_measure "blocking" lab3_2_rates_blocking_128 "128" lab3_2_seconds lab3_2_warmup) (lab3_2_measure "blocking" lab3_2_rates_blocking_256 "256" lab3_2_seconds lab3_2_warmup) (lab3_2_measure "async" lab3_2_rates_async "" lab3_2_seconds lab3_2_warmup)

lab3_2_plots:
    mkdir -p "{{lab3_report}}/data" "{{lab3_report}}/img"
    rm -f "{{lab3_report}}"/data/stage2-*.csv "{{lab3_report}}"/data/stage2-*.inc
    rm -f "{{lab3_report}}"/img/stage2-*.png "{{lab3_report}}"/img/stage2-*.svg
    rm -f "{{lab3_report}}/stage2-summary.md"

    python3 "{{lab3_report}}/stage2-collect.py" --input "{{lab3_2_out}}" --out "{{lab3_report}}"

    cd "{{lab3_report}}" && gnuplot stage2-p99.gp
    cd "{{lab3_report}}" && gnuplot stage2-answered.gp
