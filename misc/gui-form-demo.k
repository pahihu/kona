/ Single-window reactive desktop demo: ./kgui misc/gui-form-demo.k
desk.prices:10.0 12.5 9.0 11.0
desk.prices..c:`data
desk.prices..l:"Prices"
desk.prices..f:{8$x}
desk.prices..fg:{990000*x<10}
desk.quantity:2 4 3 1
desk.quantity..c:`data
desk.total..d:"+/prices*quantity"
desk.total..c:`data
desk.total..l:"Total"
desk.controls.enabled:1
desk.controls.enabled..c:`check
desk.controls.choice:`daily
desk.controls.choice..o:`daily`weekly`monthly
desk.controls.choice..c:`radio
desk.controls.reset:".k.desk.prices:10.0 12.5 9.0 11.0"
desk.controls.reset..c:`button
desk.controls..a:`enabled`choice`reset
desk.trend..d:"prices*quantity"
desk.trend..c:`chart
desk.trend..l:"Amounts"
desk.xy:(1 3 4 9;10 15 11 19)
desk.xy..c:`plot
desk.xy..l:"XY observations"
desk..a:(`prices`quantity;`total`controls;`trend`xy)
desk..l:"Reactive dashboard"
`show$`desk
