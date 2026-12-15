lab4_out := "out/lab4"
lab4_report := "lab4/report"

build_lab4_cpp:
    lab4/student-cpp/build.sh

run_lab4_bench: build_lab4_cpp
    #!/usr/bin/env bash
    set -euo pipefail
    rm -rf "{{lab4_out}}"
    mkdir -p "{{lab4_out}}"
    python3 "{{lab4_report}}/bench.py" --out "{{lab4_out}}" --worker lab4/student-cpp/run.sh --runs 3

lab4_plots:
    #!/usr/bin/env bash
    set -euo pipefail
    mkdir -p "{{lab4_report}}/data" "{{lab4_report}}/img"
    rm -f "{{lab4_report}}"/data/scalability*.csv "{{lab4_report}}"/data/traffic*.csv
    rm -f "{{lab4_report}}"/img/scalability.* "{{lab4_report}}"/img/traffic.*

    python3 "{{lab4_report}}/lab4-collect.py" --input "{{lab4_out}}" --out "{{lab4_report}}"

    cd "{{lab4_report}}"
    gnuplot scalability.gp
    gnuplot traffic.gp

run_lab4_all: run_lab4_bench lab4_plots
