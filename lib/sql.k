/ Optional ANSI-style SELECT subset. Load db.k and ksql.k first.
/ Separate grammar; no changes to ordered KSQL or evaluation of source text.
.sql.lower:{[x]v:_ic $x;`$ _ci v+32*((v>64)&v<91)}
.sql.tokens:{[src] t:.ks.lex src;i:&t[;0]=`word;t[i;1]:.sql.lower' t[i;1];t}
.sql.err:{[p;m]'("sql at ",($p),": ",m)}
.sql.needat:{[ok;t;i;m]if[~ok;.sql.err[.ks.pos[t;i];m]];1}
.sql.at:{[t;i;v].ks.is[t;i;v]}
.sql.expect:{[t;i;v].sql.needat[.sql.at[t;i;v];t;i;"expected ",$v];i+1}
.sql.reserved:`select`distinct`from`where`group`by`having`order`asc`desc`as`join`inner`left`outer`right`full`cross`on`using`and`or`not`is`null`true`false`limit`offset
.sql.ident:{[t;i]v:.ks.val[t;i];.sql.needat[(`word=.ks.kind[t;i])&~v _in .sql.reserved;t;i;"name expected"];v}
.sql.prec:{[v]
 :[v=`or;1;v=`and;2;v _in (`$'("=";"<>";"<";">";"<=";">=")),`is;4;v _in `$'("+";"-");5;v _in `$'("*";"/";"%");6;0]}
.sql.aggregates:`count`sum`avg`min`max
.sql.functions:`abs`sqrt`date`day`month`time`ymd
/ Precedence climbing, with bounded nesting and left-associative infix.
.sql.expr:{[t;i;d;minp]
 .sql.needat[d<64;t;i;"expression nesting"]
 k:.ks.kind[t;i];v:.ks.val[t;i];a:()
 if[k _in `lit`param;a:(k;v);i+:1]
 if[0=#a;if[(k=`word)&v _in `null`true`false;a:(`lit;:[v=`null;0N;v=`true;1;0]);i+:1]]
 if[0=#a;
  if[.sql.at[t;i;`$"("];q:_f[t;i+1;d+1;1];a:*q;i:.sql.expect[t;q@1;`$")"]]]
 if[0=#a;
  if[(.sql.at[t;i;`$"+"])|(.sql.at[t;i;`$"-"])|.sql.at[t;i;`not];
   p: :[v=`not;3;7];q:_f[t;i+1;d+1;p];a:(`un;v;*q);i:q@1]]
 if[0=#a;
  if[(k=`word)&.sql.at[t;i+1;`$"("];
   .sql.needat[v _in .sql.aggregates,.sql.functions;t;i;"unsupported function"]
   i+:2
   if[(v=`count)&.sql.at[t;i;`$"*"];a:(`agg;`countstar;());i+:1]
   if[0=#a;q:_f[t;i;d+1;1];a:(:[v _in .sql.aggregates;`agg;`un];v;*q);i:q@1]
   i:.sql.expect[t;i;`$")"]]]
 if[0=#a;
  v:.sql.ident[t;i];i+:1;a:(`col;v)
  if[.sql.at[t;i;`$"."];w:.sql.ident[t;i+1];a:(`qual;v;w);i+:2]]
 op:.ks.val[t;i];p: :[(.ks.kind[t;i]) _in `word`op;.sql.prec op;0]
 while[~p<minp;
  if[op=`is;
   i+:1;neg:.sql.at[t;i;`not];if[neg;i+:1]
   i:.sql.expect[t;i;`null];a:(`un;:[neg;`isnotnull;`isnull];a)]
  if[~op=`is;q:_f[t;i+1;d+1;p+1];a:(`bin;op;a;*q);i:q@1]
  op:.ks.val[t;i];p: :[(.ks.kind[t;i]) _in `word`op;.sql.prec op;0]
 ];(a;i)}
.sql.alias:{[t;i;name]
 if[.sql.at[t;i;`as];:(.sql.ident[t;i+1];i+2)]
 if[(`word=.ks.kind[t;i])&~(.ks.val[t;i]) _in .sql.reserved;:(.sql.ident[t;i];i+1)]
 (name;i)}
.sql.fields:{[t;i;aliases]
 r:();more:1
 while[more;
  a:()
  if[aliases;
   if[.sql.at[t;i;`$"*"];a:(`star;`);i+:1]
   if[0=#a;if[(.ks.kind[t;i]=`word)&(.sql.at[t;i+1;`$"."])&.sql.at[t;i+2;`$"*"];a:(`star;.sql.ident[t;i]);i+:3]]]
  if[0=#a;q:.sql.expr[t;i;0;1];a:*q;i:q@1]
  n:`;if[aliases;q:.sql.alias[t;i;`];n:*q;i:q@1]
  r,:,(n;a);more:.sql.at[t;i;`$","];if[more;i+:1]
 ];(r;i)}
.sql.sourceatom:{[t;i]
 name:.sql.ident[t;i];q:.sql.alias[t;i+1;name];((name;*q);q@1)}
/ ON is a conjunction of equality comparisons between qualified columns.
/ Retain both join key columns and all other source columns.
.sql.sources:{[t;i]
 q:.sql.sourceatom[t;i];src:*q;i:q@1;joins:()
 while[(.ks.kind[t;i]=`word)&(.ks.val[t;i]) _in `join`inner`left;
  .sql.needat[(#joins)<63;t;i;"join limit"];kw:.ks.val[t;i];i+:1
  if[kw=`left;if[.sql.at[t;i;`outer];i+:1]]
  if[~kw=`join;i:.sql.expect[t;i;`join]]
  q:.sql.sourceatom[t;i];right:*q;i:q@1
  i:.sql.expect[t;i;`on];q:.sql.expr[t;i;0;1];cond:*q;i:q@1
  joins,:,(right;cond;kw=`left)
 ];((src;joins);i)}
.sql.readorder:{[t;i]
 r:();more:1
 while[more;
  q:.sql.expr[t;i;0;1];a:*q;i:q@1;desc:.sql.at[t;i;`desc]
  if[desc|.sql.at[t;i;`asc];i+:1]
  r,:,(a;desc);more:.sql.at[t;i;`$","];if[more;i+:1]
 ];(r;i)}
.sql.parse:{[s]
 t:.sql.tokens s;i:.sql.expect[t;0;`select];distinct:.sql.at[t;i;`distinct];if[distinct;i+:1]
 q:.sql.fields[t;i;1];fields:*q;i:.sql.expect[t;q@1;`from]
 q:.sql.sources[t;i];src:*q;i:q@1;w:();g:();h:();o:()
 if[.sql.at[t;i;`where];q:.sql.expr[t;i+1;0;1];w:*q;i:q@1]
 if[.sql.at[t;i;`group];i:.sql.expect[t;i+1;`by];q:.sql.fields[t;i;0];g:{x@1}'*q;i:q@1]
 if[.sql.at[t;i;`having];q:.sql.expr[t;i+1;0;1];h:*q;i:q@1]
 if[.sql.at[t;i;`order];i:.sql.expect[t;i+1;`by];q:.sql.readorder[t;i];o:*q;i:q@1]
 if[.sql.at[t;i;`$";"];i+:1]
 .sql.needat[.ks.stop[t;i];t;i;"unexpected token"]
 (src;fields;w;g;h;o;distinct;+/t[;0]=`param)}

/ SQL names are scoped to the current source, not the global catalog.
.sql.qname:{[a;b]`$($a),".",$b}
.sql.short:{[n]s:$n;`$(1+s?".") _ s}
.sql.prefix:{[n]s:$n;`$(s?".")#s}
.sql.rename:{[t;a]
 r:. t;j:0
 do[#r;r[j;0]:.sql.qname[a;r[j;0]];r[j;2]:.db.queryattr[r[j;2];0];j+:1];.db.validate[. r]}
.sql.relation:{[cat;src].sql.rename[.db.validate[.db.cattable[cat;*src]];src@1]}
.sql.resolve:{[t;n]
 names:!t;hit:&n=.sql.short'names
 .db.need[0<#hit;"sql unknown column"];.db.need[1=#hit;"sql ambiguous column"];names@*hit}
.sql.lookupqual:{[t;a;b]
 n:.sql.qname[a;b];.db.need[n _in !t;"sql unknown qualified column"];n}
.sql.bind:{[node;t]
 k:*node;v:node@1
 :[k=`col;(`col;.sql.resolve[t;v]);k=`qual;(`col;.sql.lookupqual[t;v;node@2]);k=`un;(`un;v;_f[node@2;t]);k=`bin;(`bin;v;_f[node@2;t];_f[node@3;t]);k=`agg;:[v=`countstar;node;(`agg;v;_f[node@2;t])];node]}
.sql.onpairs:{[node;l;r]
 .db.need[`bin=*node;"sql join equality expected"]
 if[(node@1)=`and;:(_f[node@2;l;r]),_f[node@3;l;r]]
 .db.need[(node@1)=`$"=";"sql join equality expected"]
 a:node@2;b:node@3
 .db.need[(`qual=*a)&`qual=*b;"sql qualified join columns required"]
 an:.sql.qname[a@1;a@2];bn:.sql.qname[b@1;b@2]
 :[(an _in !l)&bn _in !r;,(an;bn);(bn _in !l)&an _in !r;,(bn;an);'"sql join columns must span sources"]}
.sql.join:{[l;r;cond;outer]
 .db.need[~|/(.sql.prefix'!l) _lin .sql.prefix'!r;"sql duplicate source alias"]
 pairs:.sql.onpairs[cond;l;r];ln:{*x}'pairs;rn:{x@1}'pairs
 ix:.db.joinpairs[l;r;ln;rn;outer]
 .db.validate[.((. .db.gather[l;*ix]),(. .db.gather[r;ix@1]))]}
.sql.materialize:{[src;cat]
 l:.sql.relation[cat;*src];joins:src@1;j:0
 while[j<#joins;p:joins@j;r:.sql.relation[cat;*p];l:.sql.join[l;r;p@1;p@2];j+:1];l}

/ SQL nulls use the physical database null sentinels. Comparisons and
/ boolean operators propagate UNKNOWN (0N); only TRUE survives filtering.
.sql.mask:{[v]
 ty:_abs 4:v
 :[ty=1;v=0N;ty=2;v=0n;ty=4;v=`;ty=3;v="\000";ty=0;.db.isnull[`varbinary;v];'"sql null type"]}
.sql.nullify:{[v;m]
 ty: :[(_abs 4:v)=1;`int;(_abs 4:v)=2;`float;(_abs 4:v)=4;`varchar;(_abs 4:v)=3;`byte;'"sql null type"]
 nv:.db.null ty
 if[0<4:v;: :[m;nv;v]]
 v[&m]:nv;v}
.sql.boolean:{[v].db.need[(_abs 4:v)=1;"sql boolean expected"];.db.need[&/v _lin 0 1 0N;"sql boolean expected"];v}
.sql.logic:{[op;a;b]
 a:.sql.boolean a;b:.sql.boolean b
 yes: :[op=`and;(a=1)&b=1;(a=1)|b=1]
 no: :[op=`and;(a=0)|b=0;(a=0)&b=0]
 .sql.nullify[yes;~yes|no]}
.sql.dyad:{[op;a;b]
 if[op _in `and`or;:.sql.logic[op;a;b]]
 / The untyped NULL literal uses 0N; avoid a mixed-type comparison
 / against a varchar/date/etc. when the result is necessarily UNKNOWN.
 if[.sql.scalarnull[a]|.sql.scalarnull[b];:.sql.nullbin[op;a;b]]
 v:.ks.bin[op;a;b];.sql.nullify[v;(.sql.mask a)|.sql.mask b]}
.sql.scalarnull:{[v]:[0<4:v;.sql.mask v;0]}
.sql.nullbin:{[op;a;b]
 comp:op _in `$'("=";"<>";"<";">";"<=";">=")
 v: :[comp;0N;((op=`$"/")|2=_abs 4:a)|2=_abs 4:b;0n;0N]
 :[0>4:a;(#a)#v;0>4:b;(#b)#v;v]}
.sql.monad:{[op;v]
 :[op=`isnull;.sql.mask v;op=`isnotnull;~.sql.mask v;op=`not;.sql.nullify[~.sql.boolean v;.sql.mask v];.sql.nullify[.ks.un[op;v];.sql.mask v]]}
.sql.reduce:{[op;v;n]
 if[op=`countstar;:n]
 if[op _in `sum`avg;.db.need[(_abs 4:v) _in 1 2;"sql numeric aggregate expected"]]
 v:.ks.expand[v;n];v:v@&~.sql.mask v
 :[op=`count;#v;0=#v;:[op=`avg;0n;(-2=4:v);0n;(-4=4:v);`;(-3=4:v);"\000";0N];.ks.un[op;v]]}
/ Context holds a single qualified table, row indices and bound parameters.
.sql.evalexpr:{[node;ctx]
 k:*node;v:node@1
 :[k=`lit;v;k=`param;.ks.param[ctx@2;v];k=`col;(ctx[0]@v)@ctx@1;k=`un;.sql.monad[v;_f[node@2;ctx]];k=`bin;.sql.dyad[v;_f[node@2;ctx];_f[node@3;ctx]];k=`agg;:[v=`countstar;#ctx@1;.sql.reduce[v;_f[node@2;ctx];#ctx@1]];'"sql expression"]}
.sql.evalresult:{[a;c].[.sql.evalexpr;(a;c);:]}
.sql.checked:{[a;c]r:.sql.evalresult[a;c];if[*r;'r@1];r@1}
.sql.values:{[fields;ctx].ks.getresults[.sql.evalresult[;ctx]'fields]}
.sql.hasagg:{[a]
 :[0=#a;0;(*a)=`agg;1;(*a)=`un;_f[a@2];(*a)=`bin;(_f[a@2])|_f[a@3];0]}
.sql.grpvalid:{[a;g]
 if[a _in g;:1]
 k:*a
 :[k=`col;'"sql ungrouped column";k=`agg;.db.need[~.sql.hasagg[a@2];"sql nested aggregate"];k=`un;_f[a@2;g];k=`bin;(_f[a@2;g])&_f[a@3;g];1]}
.sql.predicate:{[node;ctx]
 .sql.boolean[.ks.expand[.sql.checked[node;ctx];#ctx@1]]=1}
.sql.groupbykeys:{[ctx;g]
 v:.ks.expand[;#ctx@1]' .sql.values[g;ctx]
 key: :[1=#v;*v;+v];=key}
.sql.groupvalue:{[expr;ctx;ix]
 ctx[1]:ctx[1]@ix;v:.sql.checked[expr;ctx];:[0<4:v;v;*v]}
.sql.groupresult:{[expr;ctx;ix].[.sql.groupvalue;(expr;ctx;ix);:]}
.sql.groupcol:{[ctx;groups;expr]
 :[0=#groups;0#.sql.groupvalue[expr;ctx;!0];.ks.getresults[.sql.groupresult[expr;ctx;]'groups]]}
.sql.starfields:{[fields;t]
 out:();j:0;names:!t
 do[#fields;f:fields@j;a:f@1
  if[~`star=*a;out,:,f]
  if[`star=*a;
   .db.need[`=*f;"sql star alias"];alias:a@1
   n: :[alias=`;names;names@&alias=.sql.prefix'names]
   .db.need[0<#n;"sql unknown star qualifier"]
   out,:{[n](.sql.short n;(`col;n))}'n]
  j+:1];out}
.sql.defaultname:{[f]
 n:*f;a:f@1
 :[~n=`;n;(*a)=`agg;:[(a@1)=`countstar;`count;a@1];(*a)=`col;.sql.short[a@1];(*a)=`qual;a@2;`]}
.sql.bindfield:{[t;f]
 / Star expansion has already resolved its qualified physical column.
 a:f@1
 :[(*a)=`col;:[(a@1) _in !t;a;.sql.bind[a;t]];.sql.bind[a;t]]}
.sql.outattr:{[ctx;a;v]
 :[(*a)=`col;.db.queryattr[.db.attributes[ctx@0;a@1];1];(*a)=`agg;:[(a@1) _in `min`max;.sql.minmaxattr[ctx;a@2;v];.,(`T;.ks.type v)];.,(`T;.ks.calctype[a;v])]}
.sql.minmaxattr:{[ctx;a;v]:[(*a)=`col;.db.queryattr[.db.attributes[ctx@0;a@1];1];.,(`T;.ks.type v)]}
.sql.output:{[ctx;names;exprs;vals]
 attrs:.sql.outattr[ctx;;]'[exprs;vals]
 .db.make[names;vals;attrs]}
.sql.selectrows:{[ctx;fields;g;h]
 names:.ks.names[{[f](.sql.defaultname f;f@1)}'fields]
 exprs:.sql.bindfield[ctx@0;]'fields
 agg:(0<#g)|(|/.sql.hasagg'exprs)|0<#h
 if[~agg;
  vals:.ks.expand[;#ctx@1]' .sql.values[exprs;ctx]
  :.sql.output[ctx;names;exprs;vals]]
 .db.need[&/.sql.grpvalid[;g]'exprs;"sql grouped fields"]
 if[#h;.sql.grpvalid[h;g]]
 groups: :[0=#g;,!(#ctx@1);.sql.groupbykeys[ctx;g]]
 if[#h;m:.sql.boolean[.sql.groupcol[ctx;groups;h]];groups:groups@&m=1]
 vals:.sql.groupcol[ctx;groups;]'exprs
 .sql.output[ctx;names;exprs;vals]}
.sql.orderindex:{[a;fields;out]
 if[`lit=*a;
  n:a@1;.db.need[(1=4:n)&(n>0)&~n>#!out;"sql order ordinal"];:n-1]
 if[`col=*a;if[(a@1) _in !out;:(!out)?a@1]]
 ix:&{[a;f]a~f@1}[a;]'fields
 if[0=#ix;if[`qual=*a;qn:.sql.qname[a@1;a@2];ix:&{[n;f](`col;n)~f@1}[qn;]'fields]]
 .db.need[1=#ix;"sql order expression must be projected"];*ix}
.sql.order:{[out;fields;orders]
 ix:!.db.rows out;j:#orders
 while[j>0;j-:1;p:orders@j;col:(!out)@.sql.orderindex[*p;fields;out];v:(out@col)@ix;ix:ix@:[p@1;>v;<v]]
 .db.gather[out;ix]}
.sql.dedup:{[out]
 c:.db.cols out;k: :[1=#c;*c;+c];g:=k
 .db.gather[out;:[0=#g;!0;{*x}'g]]}
.sql.execute:{[plan;catalog;params]
 .db.need[(4:params) _in 0 -1 -2 -3 -4;"sql parameters"]
 .db.need[(#params)=plan@7;"sql parameter count"]
 .db.need[5=4:catalog;"sql catalog"]
 t:.sql.materialize[*plan;catalog];ctx:(t;!.db.rows t;params)
 fields:.sql.starfields[plan@1;t]
 w:plan@2;g:.sql.bind[;t]'plan@3;h:plan@4
 .db.need[~|/.sql.hasagg'g;"sql aggregate in group by"]
 if[#w;w:.sql.bind[w;t];.db.need[~.sql.hasagg w;"sql aggregate in where"];ctx[1]:&.sql.predicate[w;ctx]]
 if[#h;h:.sql.bind[h;t]]
 out:.sql.selectrows[ctx;fields;g;h]
 if[plan@6;out:.sql.dedup out]
 .sql.order[out;fields;plan@5]}
.sql.run:{[s;cat;p].sql.execute[.sql.parse s;cat;p]}
