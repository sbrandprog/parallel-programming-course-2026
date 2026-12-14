# Stage 2: p99 latency vs search rate.
# Input: data/stage2-p99.csv (rate, one column per configuration),
#        data/stage2-configs.inc and data/stage2-fails-p99.inc from stage2-collect.py.
# Usage: gnuplot stage2-p99.gp

set datafile separator ","
set autoscale fix
set grid
set key outside right center
set pointsize 1.1
set xlabel "Частота поисков, 1/с"
set ylabel "p99, мс"
set xrange [0:315]
set yrange [0:315]
load "data/stage2-configs.inc"
load "data/stage2-fails-p99.inc"

set arrow from graph 0, first 300 to graph 1, first 300 nohead dt 2 lw 1 lc rgb "#7f7f7f"
set label "дедлайн 300 мс" at graph 0.02, first 302 font ",9" tc rgb "#7f7f7f"

# ---- PNG ----
set terminal pngcairo size 1100,750 enhanced font "DejaVu Sans,11" background rgb "white"
set output "img/stage2-p99.png"
set title "p99 от частоты поисков (этап 2)"
plot for [i=1:words(LABELS)] "data/stage2-p99.csv" using 1:(column(i+1)) \
    with linespoints lw 2 pt 7 ps 1.2 lc rgb word(COLORS,i) title word(LABELS,i)
set output

# ---- SVG ----
set terminal svg size 1000,700 enhanced font "DejaVu Sans,11" background rgb "white" dynamic
set output "img/stage2-p99.svg"
set title "p99 от частоты поисков (этап 2)"
plot for [i=1:words(LABELS)] "data/stage2-p99.csv" using 1:(column(i+1)) \
    with linespoints lw 2 pt 7 ps 1.2 lc rgb word(COLORS,i) title word(LABELS,i)
set output
