# Query time vs split threshold at P=8 threads for Q1.
# Input: data/stage1-threshold-Q<q>.csv (threshold, th, tbb), produced by stage1-collect.py.
# Usage: gnuplot stage1-threshold.gp

set datafile separator ","
set autoscale fix
set grid
set key outside right center
set pointsize 1.1
set style line 2 lc rgb "#1f77b4" lw 2 pt 7 ps 1.2
set style line 3 lc rgb "#d62728" lw 2 pt 9 ps 1.2

set xlabel "Размер задачи / порог деления (рейсов)"
set ylabel "Время запроса, мс"
set logscale x 2
set xtics (1, 2, 4, 8, 16, 32, 64)
set xrange [0.85:80]
set yrange [0:*]

# ---- PNG ----
set terminal pngcairo size 1100,750 enhanced font "DejaVu Sans,11" background rgb "white"
do for [q in "1 2 6"] {
    set output sprintf("img/stage1-threshold-Q%s.png", q)
    set title sprintf("Время от порога деления, Q%s (8 потоков)", q)
    plot sprintf("data/stage1-threshold-Q%s.csv", q) using 1:2 ls 2 with linespoints title "std::jthread (th)", \
         sprintf("data/stage1-threshold-Q%s.csv", q) using 1:3 ls 3 with linespoints title "oneTBB (tbb)"
}
set output

# ---- SVG ----
set terminal svg size 1000,700 enhanced font "DejaVu Sans,11" background rgb "white" dynamic
do for [q in "1 2 6"] {
    set output sprintf("img/stage1-threshold-Q%s.svg", q)
    set title sprintf("Время от порога деления, Q%s (8 потоков)", q)
    plot sprintf("data/stage1-threshold-Q%s.csv", q) using 1:2 ls 2 with linespoints title "std::jthread (th)", \
         sprintf("data/stage1-threshold-Q%s.csv", q) using 1:3 ls 3 with linespoints title "oneTBB (tbb)"
}
set output
