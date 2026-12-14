# Vertical lines and labels at the first failing rate.
set arrow from 50, graph 0 to 50, graph 1 nohead dt 2 lw 1 lc rgb '#1f77b4'
set label "blocking-pool128: fails at 50" at 50, graph 0.86 right offset -2,0 font ',9' tc rgb '#1f77b4'
set arrow from 100, graph 0 to 100, graph 1 nohead dt 2 lw 1 lc rgb '#d62728'
set label "blocking-pool256: fails at 100" at 100, graph 0.76 right offset -2,0 font ',9' tc rgb '#d62728'
set arrow from 300, graph 0 to 300, graph 1 nohead dt 2 lw 1 lc rgb '#2ca02c'
set label "async: fails at 300" at 300, graph 0.66 right offset -2,0 font ',9' tc rgb '#2ca02c'
