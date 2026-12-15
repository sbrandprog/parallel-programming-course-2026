# Network traffic: number of records in the shuffle log on levels 1, 2 and 4.
# Input: data/traffic.csv (level, label, shuffle, dlq, unique_dlq, redeliveries, elapsed_ms),
#        produced by lab4-collect.py.
# Usage: gnuplot traffic.gp

set datafile separator ","
set grid
set key off
set style fill solid 0.75 border -1
set boxwidth 0.6
set offsets 0,0,0,0.1

set xlabel "Уровень"
set ylabel "Записей в журнале shuffle"
set yrange [0:*]
set xrange [-0.6:2.6]
set xtics ("Level 1" 0, "Level 2" 1, "Level 4" 2)

# ---- PNG ----
set terminal pngcairo size 1100,750 enhanced font "DejaVu Sans,11" background rgb "white"
set output "img/traffic.png"
set title "Сетевой трафик: записей в shuffle на уровнях 1, 2 и 4"
plot "data/traffic.csv" skip 1 using 0:3 with boxes lc rgb "#1f77b4" notitle, \
     "data/traffic.csv" skip 1 using 0:3:3 with labels offset 0,0.8 font ",10" notitle
set output

# ---- SVG ----
set terminal svg size 1000,700 enhanced font "DejaVu Sans,11" background rgb "white" dynamic
set output "img/traffic.svg"
set title "Сетевой трафик: записей в shuffle на уровнях 1, 2 и 4"
plot "data/traffic.csv" skip 1 using 0:3 with boxes lc rgb "#1f77b4" notitle, \
     "data/traffic.csv" skip 1 using 0:3:3 with labels offset 0,0.8 font ",10" notitle
set output
