/ Desktop demo. Run: ./kgui misc/gui-demo.k
price:10.0 12.5 9.0 11.0
quantity:2 4 3 1
total..d:"+/price*quantity"
total..l:"Total"
ragged.names:`one`two`three`four
ragged.prices:10.0 12.5 9.0
ragged.counts:2 4
flag:1
flag..c:`check
flag..l:"Enabled"
choice:`daily
choice..c:`radio
choice..o:`daily`weekly`monthly
reset:"price:10.0 12.5 9.0 11.0"
reset..c:`button
reset..l:"Reset prices"
trend..d:"price*quantity"
trend..c:`plot
`show$`price`quantity`total`ragged`flag`choice`reset`trend
