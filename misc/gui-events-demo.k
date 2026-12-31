/ Run with ./kgui misc/gui-events-demo.k
/ F1 on a cell sets selected; paste rectangular TSV into table.
table.names:`one`two`three
table.values:10 20 30
table.values..l:"Value"
table.values..f1:".k.selected:_i"
table.values..kr:".k.selected:_i"
selected:-1
xy:(0 2 4;10 20 30)
xy..c:`plot
xy..fg:0 990000
xy..k:"selected:_i[1]"
commands.open:"`show$`.k.table"
commands.close:"`hide$`.k.table"
commands.open..l:"Show table"
commands.close..l:"Hide table"
commands..c:`button
`show$`table`xy`commands`selected
