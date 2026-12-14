# Speedup vs number of threads for Q1, Q2, Q6 and Q11.
# Input: data/stage1-speedup-Q<q>.csv (threads, th, tbb), produced by stage1-collect.py.
# Usage: gnuplot stage1-speedup.gp

set datafile separator ","
set autoscale fix
set grid
set key outside right center
set pointsize 1.1
set style line 1 lc rgb "#7f7f7f" lw 2 dt 2
set style line 2 lc rgb "#1f77b4" lw 2 pt 7 ps 1.2
set style line 3 lc rgb "#d62728" lw 2 pt 9 ps 1.2

set xlabel "Число потоков"
set ylabel "Ускорение относительно seq"
set logscale x 2
set xtics ("1" 1, "2" 2, "4" 4, "8" 8, "16" 16)
set xrange [0.85:20]
set yrange [0:*]

# ---- PNG ----
set terminal pngcairo size 1100,750 enhanced font "DejaVu Sans,11" background rgb "white"
do for [q in "1 2 6 11"] {
    set output sprintf("img/stage1-speedup-Q%s.png", q)
    set title sprintf("Ускорение от числа потоков, Q%s (P=8)", q)
    plot sprintf("data/stage1-speedup-Q%s.csv", q) using 1:1 ls 1 with lines title "идеальное (y=x)", \
         sprintf("data/stage1-speedup-Q%s.csv", q) using 1:2 ls 2 with linespoints title "std::jthread (th)", \
         sprintf("data/stage1-speedup-Q%s.csv", q) using 1:3 ls 3 with linespoints title "oneTBB (tbb)"
}
set output

# ---- SVG ----
set terminal svg size 1000,700 enhanced font "DejaVu Sans,11" background rgb "white" dynamic
do for [q in "1 2 6 11"] {
    set output sprintf("img/stage1-speedup-Q%s.svg", q)
    set title sprintf("Ускорение от числа потоков, Q%s (P=8)", q)
    plot sprintf("data/stage1-speedup-Q%s.csv", q) using 1:1 ls 1 with lines title "идеальное (y=x)", \
         sprintf("data/stage1-speedup-Q%s.csv", q) using 1:2 ls 2 with linespoints title "std::jthread (th)", \
         sprintf("data/stage1-speedup-Q%s.csv", q) using 1:3 ls 3 with linespoints title "oneTBB (tbb)"
}
set output
