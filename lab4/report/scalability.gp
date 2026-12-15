# Scalability: execution time vs number of partitions for levels 1 and 2.
# Input: data/scalability.csv (partitions, level1_ms, level2_ms), produced by lab4-collect.py.
# Usage: gnuplot scalability.gp

set datafile separator ","
set grid
set key outside right center
set pointsize 1.1
set style line 1 lc rgb "#d62728" lw 2 pt 7 ps 1.2
set style line 2 lc rgb "#1f77b4" lw 2 pt 9 ps 1.2

set xlabel "Число партиций P"
set ylabel "Время выполнения, мс"
set xtics ("1" 1, "2" 2, "4" 4, "8" 8)
set xrange [0.5:9]
set yrange [0:*]

# ---- PNG ----
set terminal pngcairo size 1100,750 enhanced font "DejaVu Sans,11" background rgb "white"
set output "img/scalability.png"
set title "Масштабируемость: время выполнения от числа партиций"
plot "data/scalability.csv" using 1:2 with linespoints ls 1 title "Level 1 (без Combiner)", \
     "data/scalability.csv" using 1:3 with linespoints ls 2 title "Level 2 (с Combiner)"
set output

# ---- SVG ----
set terminal svg size 1000,700 enhanced font "DejaVu Sans,11" background rgb "white" dynamic
set output "img/scalability.svg"
set title "Масштабируемость: время выполнения от числа партиций"
plot "data/scalability.csv" using 1:2 with linespoints ls 1 title "Level 1 (без Combiner)", \
     "data/scalability.csv" using 1:3 with linespoints ls 2 title "Level 2 (с Combiner)"
set output
