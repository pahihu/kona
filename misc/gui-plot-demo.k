/ Run with ./kgui misc/gui-plot-demo.k
/ Named independent XY pairs, ordered lines, stems and mixed numeric gaps.
curves.first:(0 1 2 3 4;10 15 8 20 12)
curves.second:(0 2 4;4 -6 15)
curves..c:`plot
curves..style:`line
curves..bg:969699
curves.first..l:"First series"
curves.first..fg:0 990000
curves.first..kl:"Selected first-series sample"
curves.first..klr:"Inspect first-series sample"
curves.first..k:".k.selected:_i[1]"
curves.first..kr:".k.selected:_i[1]"
curves.second..l:"Second series"
curves.second..fg:0 9900
curves.second..style:`stem
selected:-1
gaps:(1;_n;2.5;_n;4)
gaps..c:`chart
gaps..l:"Mixed numeric series with missing values"
`show$`curves`selected`gaps

/ Connected unordered XY with source-order turns and custom tick functions.
path:(0 3 1 4 0;0 2 4 0 0)
path..c:`plot
path..style:`line
path..xf:{($x)," s"}
path..yf:{($x)," V"}
path..kl:"Selected vertex"
`show$`path
