# Work and time per thread inside one heavy query (Q1, 8 threads, threshold 1).
# Input: data/stage1-threads-Q1.csv (thread, routes_th, routes_tbb, ns_th, ns_tbb).
# The "simple" version is oneTBB, the "fast" version is std::jthread (see report).
# Usage: gnuplot stage1-threads.gp

set datafile separator ","
set grid
set boxwidth 0.7
set style fill solid 0.75 border -1
set xtics 1
set xrange [-0.6:7.6]
set yrange [0:*]
set key off
set xlabel "Номер потока"

# ---- Routed candidates per thread ----
set terminal pngcairo size 1200,500 enhanced font "DejaVu Sans,11" background rgb "white"
set output "img/stage1-threads-routes-Q1.png"
set multiplot layout 1,2 title "Перебрано маршрутов на поток, Q1 (8 потоков, порог 1)" font ",13"
set ylabel "Маршрутов"
set title "oneTBB (простая версия)" font ",11"
plot "data/stage1-threads-Q1.csv" using 1:3 with boxes lc rgb "#1f77b4" title "routes"
set title "std::jthread (быстрая версия)" font ",11"
plot "data/stage1-threads-Q1.csv" using 1:2 with boxes lc rgb "#d62728" title "routes"
unset multiplot
set output

set terminal svg size 1100,500 enhanced font "DejaVu Sans,11" background rgb "white" dynamic
set output "img/stage1-threads-routes-Q1.svg"
set multiplot layout 1,2 title "Перебрано маршрутов на поток, Q1 (8 потоков, порог 1)" font ",13"
set ylabel "Маршрутов"
set title "oneTBB (простая версия)" font ",11"
plot "data/stage1-threads-Q1.csv" using 1:3 with boxes lc rgb "#1f77b4" title "routes"
set title "std::jthread (быстрая версия)" font ",11"
plot "data/stage1-threads-Q1.csv" using 1:2 with boxes lc rgb "#d62728" title "routes"
unset multiplot
set output

# ---- Active time per thread ----
set terminal pngcairo size 1200,500 enhanced font "DejaVu Sans,11" background rgb "white"
set output "img/stage1-threads-time-Q1.png"
set multiplot layout 1,2 title "Активное время потока, Q1 (8 потоков, порог 1)" font ",13"
set ylabel "Время, мс"
set title "oneTBB (простая версия)" font ",11"
plot "data/stage1-threads-Q1.csv" using 1:($5/1e6) with boxes lc rgb "#1f77b4" title "ms"
set title "std::jthread (быстрая версия)" font ",11"
plot "data/stage1-threads-Q1.csv" using 1:($4/1e6) with boxes lc rgb "#d62728" title "ms"
unset multiplot
set output

set terminal svg size 1100,500 enhanced font "DejaVu Sans,11" background rgb "white" dynamic
set output "img/stage1-threads-time-Q1.svg"
set multiplot layout 1,2 title "Активное время потока, Q1 (8 потоков, порог 1)" font ",13"
set ylabel "Время, мс"
set title "oneTBB (простая версия)" font ",11"
plot "data/stage1-threads-Q1.csv" using 1:($5/1e6) with boxes lc rgb "#1f77b4" title "ms"
set title "std::jthread (быстрая версия)" font ",11"
plot "data/stage1-threads-Q1.csv" using 1:($4/1e6) with boxes lc rgb "#d62728" title "ms"
unset multiplot
set output
