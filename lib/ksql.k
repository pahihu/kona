/ Optional KSQL front end. Load db.k first, then this file.
/ Token = (kind;value;zero-based source offset). No input is evaluated as K.
.ks.err:{[p;m]'("ksql at ",($p),": ",m)}
.ks.require:{[ok;p;m]if[~ok;.ks.err[p;m]];1}
.ks.alpha:{(x _in "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_")}
.ks.digit:{x _in "0123456789"}
.ks.namechar:{(.ks.alpha x)|.ks.digit x}
.ks.lex:{[s]
 .db.need[(4:s) _in -3 3;"ksql source"];s: :[3=4:s;,s;s];.db.need[(#s)<65536;"ksql source length"]
 .db.need[~(_ci 0) _in s;"ksql NUL"]
 n:#s;s:s,"  ";i:0;k:0;r:();bol:1
 while[i<n;
  p:i;c:s@i
  if[c _in " \t\r\n";if[c="\n";bol:1];i+:1]
  if[i=p;
   if[(c="#")|bol&c="/";while[(i<n)&~(s@i)="\n";i+:1]]
   if[i=p;
    bol:0
    if[c="'";i+:1;v:"";done:0;while[(i<n)&~done;c:s@i;i+:1;if[~c="'";v,:,c];if[c="'";if[(s@i)="'";v,:"'";i+:1;c:" "];if[c="'";done:1]]];.ks.require[done;p;"unterminated string"];r,: ,(`lit;`$v;p)]
    if[i=p;if[.ks.alpha c;i+:1;while[.ks.namechar s@i;i+:1];r,: ,(`word;`$s@p+!i-p;p)]]
    if[i=p;if[(.ks.digit c)|(c=".")&.ks.digit s@i+1;
     while[.ks.digit s@i;i+:1];f:0
     if[(s@i)=".";f:1;i+:1;while[.ks.digit s@i;i+:1]]
     if[(s@i) _in "eE";f:1;i+:1;if[(s@i) _in "+-";i+:1];.ks.require[.ks.digit s@i;i;"exponent digits expected"];while[.ks.digit s@i;i+:1]]
     v:s@p+!i-p;v: :[f;0.0$v;0$v]
     .ks.require[~v _in :[f;0n 0i -0i;0N 0I -0I];p;"number out of range"]
     r,: ,(`lit;v;p)]]
    if[i=p;
     if[c="?";r,: ,(`param;k;p);k+:1;i+:1]
     if[i=p;v:s@i+!2;if[(v~"<=")|(v~">=")|(v~"<>");i+:2;r,: ,(`op;`$v;p)];if[i=p;.ks.require[c _in "+-*/%=<>(),[]:.;";p;"unexpected character"];i+:1;r,: ,(`op;`$,c;p)]]
    ]
   ]
  ]
 ];r,,(`end;`;n)}
.ks.monads:`sum`avg`min`max`count`first`last`sums`prds`deltas`ratios`reverse`distinct`not`abs`sqrt`asc`desc`mins`maxs`avgs
.ks.constructors:`date`day`month`time`ymd
.ks.binarycalls:`timestamp`wsum`wavg
.ks.dyads:`$'("+";"-";"*";"/";"%";"=";"<>";"<";">";"<=";">=";"and";"or";"in";"within";"min";"max";"wsum";"wavg")
.ks.reserved:`select`update`delete`insert`by`from`where`as
.ks.val:{[t;i]t[i;1]}
.ks.kind:{[t;i]t[i;0]}
.ks.pos:{[t;i]t[i;2]}
.ks.is:{[t;i;v] (v~t[i;1])&t[i;0] _in `op`word}
.ks.expect:{[t;i;v].ks.require[.ks.is[t;i;v];.ks.pos[t;i];"expected ",$v];i+1}
.ks.ident:{[t;i]v:.ks.val[t;i];.ks.require[(`word=.ks.kind[t;i])&~v _in .ks.reserved;.ks.pos[t;i];"name expected"];v}
.ks.readexpr:{[t;i;d;atom]
 .ks.require[d<64;.ks.pos[t;i];"expression nesting"]
 if[~atom;
  a:_f[t;i;d+1;1];i:a@1;a:*a
  if[(.ks.kind[t;i] _in `op`word)&(.ks.val[t;i]) _in .ks.dyads;
   v:.ks.val[t;i];b:_f[t;i+1;d+1;0];i:b@1;a:(`bin;v;a;*b)]
  :(a;i)]
 k:.ks.kind[t;i];v:.ks.val[t;i];p:.ks.pos[t;i]
 if[k _in `lit`param`subquery;:((k;v);i+1)]
 if[.ks.is[t;i;`$"("];
  a:_f[t;i+1;d+1;0];i:a@1;a:*a
  if[.ks.is[t;i;`$","];l:,a;while[.ks.is[t;i;`$","];b:_f[t;i+1;d+1;0];l,: ,*b;i:b@1];a:(`list;l)]
  :(a;.ks.expect[t;i;`$")"])]
 if[(.ks.is[t;i;`$"-"])|.ks.is[t;i;`$"+"];
  if[(`lit=.ks.kind[t;i+1])&(p+1)=.ks.pos[t;i+1];
   num:.ks.val[t;i+1];if[(4:num) _in 1 2; if[v=`$"-";num:-num];:((`lit;num);i+2)]]]
 if[(k=`word)&(v _in .ks.constructors,.ks.binarycalls)&.ks.is[t;i+1;`$"["];
  a:_f[t;i+2;d+1;0];j:a@1
  if[v _in .ks.binarycalls;
   j:.ks.expect[t;j;`$","];b:_f[t;j;d+1;0];:((`bin;v;*a;*b);.ks.expect[t;b@1;`$"]"])]
  :((`un;v;*a);.ks.expect[t;j;`$"]"])]
 if[(k _in `op`word)&(v _in .ks.monads)|(.ks.is[t;i;`$"-"])|.ks.is[t;i;`$"+"];
  if[.ks.is[t;i+1;`$"["];a:_f[t;i+2;d+1;0];:((`un;v;*a);.ks.expect[t;a@1;`$"]"])]
  a:_f[t;i+1;d+1;0];:((`un;v;*a);a@1)]
 v:.ks.ident[t;i];i+:1
 if[.ks.is[t;i;`$"."];
  names:,v
  while[.ks.is[t;i;`$"."];.ks.require[(#names)<64;.ks.pos[t;i];"relationship depth"];names,:,.ks.ident[t;i+1];i+:2]
  :(:[2=#names;(`qual;*names;names@1);(`path;names)];i)]
 ((`col;v);i)}
.ks.expr:{[t;i;d].ks.readexpr[t;i;d;0]}
/ A phrase is a general list of (explicit alias or empty symbol;expression).
.ks.phrase:{[t;i].ks.phraseat[t;i;0]}
.ks.phraseat:{[t;i;d]
 r:();more:1
 while[more;
  .ks.require[~.ks.stop[t;i];.ks.pos[t;i];"expression expected"]
  n:`;if[(`word=.ks.kind[t;i])&.ks.is[t;i+1;`$":"];n:.ks.ident[t;i];i+:2]
  a:.ks.expr[t;i;d];r,: ,(n;*a);i:a@1
  more:.ks.is[t;i;`$","];if[more;i+:1]
 ];(r;i)}
.ks.stop:{[t;i] .ks.kind[t;i]=`end}
.ks.parse:{[s]
 t:.ks.lex s;o:.ks.val[t;0]
 if[1<#t;if[.ks.is[t;1;`insert];:.ks.parseinsert[t]]]
 if[(.ks.kind[t;0]=`word)&o _in `create`drop`alter;:.ks.parseddl[t]]
 if[.ks.is[t;0;`insert];:.ks.parsenamedinsert[t]]
 params:+/t[;0]=`param
 c:.ks.collapse[t];t:*c;q:.ks.readquery[t;0;0];i:q@1
 if[.ks.is[t;i;`$";"];i+:1]
 .ks.require[.ks.stop[t;i];.ks.pos[t;i];"unexpected token"]
 plan:*q;plan[5]:params;plan,,c@1}
/ Collapse innermost parenthesized SELECTs to typed subquery tokens.
/ The token stream retains original offsets and lexical parameter indices.
.ks.findsub:{[t]
 i:(#t)-2
 while[i>-1;if[(.ks.is[t;i;`$"("])&.ks.is[t;i+1;`select];:i];i-:1];-1}
.ks.subend:{[t;i]
 depth:1;j:i+1
 while[(j<#t)&depth>0;
  if[.ks.is[t;j;`$"("];depth+:1]
  if[.ks.is[t;j;`$")"];depth-:1];j+:1]
 .ks.require[0=depth;.ks.pos[t;i];"unterminated subquery"];j-1}
.ks.collapse:{[t]
 plans:();i:.ks.findsub t
 while[i>-1;
  .ks.require[(#plans)<64;.ks.pos[t;i];"subquery limit"]
  j:.ks.subend[t;i];body:(t@(i+1)+!(j-(i+1))),,(`end;`;.ks.pos[t;j])
  q:.ks.readquery[body;0;0]
  .ks.require[.ks.stop[body;q@1];.ks.pos[body;q@1];"unexpected subquery token"]
  t:(i#t),(,(`subquery;#plans;.ks.pos[t;i])),(j+1) _ t
  plans,:,*q;i:.ks.findsub t
 ];(t;plans)}
.ks.readquery:{[t;i;d]
 .ks.require[d<64;.ks.pos[t;i];"expression nesting"]
 o:.ks.val[t;i]
 .ks.require[(`word=.ks.kind[t;i])&o _in `select`update`delete;.ks.pos[t;i];"select, update or delete expected"]
 i+:1;a:();b:();w:();wb:()
 if[~(.ks.is[t;i;`from])|.ks.is[t;i;`by];q:.ks.phraseat[t;i;d];a:*q;i:q@1]
 if[.ks.is[t;i;`by];q:.ks.phraseat[t;i+1;d];b:*q;i:q@1]
 i:.ks.expect[t;i;`from];q:.ks.readsource[t;i;d];src:*q;i:q@1
 if[.ks.is[t;i;`where];q:.ks.phraseat[t;i+1;d];w:*q;i:q@1;.ks.require[&/w[;0]=`;.ks.pos[t;i];"where alias"]]
 if[.ks.is[t;i;`by];.ks.require[0<#w;.ks.pos[t;i];"where required before trailing by"];q:.ks.phraseat[t;i+1;d];wb:*q;i:q@1]
 ((o;src;a;b;w;+/t[;0]=`param;wb);i)}
/ Source syntax: catalog/parameter, read-only subquery, optional key
/ selection, then zero or more equijoins. Right sources use the same
/ atomic syntax; parenthesized SELECT permits explicit nesting.
.ks.readplain:{[t;i]
 k:.ks.kind[t;i];v:.ks.val[t;i]
 .ks.require[k _in `word`lit`param`subquery;.ks.pos[t;i];"table expected"]
 if[k=`word;v:.ks.ident[t;i]]
 if[k=`lit;.ks.require[4=4:v;.ks.pos[t;i];"table name expected"]]
 ((k;v);i+1)}
.ks.readsourceatom:{[t;i;d]
 q:.ks.readplain[t;i];src:*q;i:q@1
 if[.ks.is[t;i;`$"["];q:.ks.expr[t;i+1;d+1];src:(`keysource;src;*q);i:.ks.expect[t;q@1;`$"]"]]
 (src;i)}
.ks.readsource:{[t;i;d]
 q:.ks.readsourceatom[t;i;d];src:*q;i:q@1;count:0
 while[(.ks.kind[t;i]=`word)&(.ks.val[t;i]) _in `join`inner`left;
  count+:1;.ks.require[count<64;.ks.pos[t;i];"join depth"]
  kw:.ks.val[t;i];i+:1
  if[kw=`left;if[.ks.is[t;i;`outer];i+:1]]
  if[~kw=`join;i:.ks.expect[t;i;`join]]
  q:.ks.readsourceatom[t;i;d];right:*q;i:q@1
  i:.ks.expect[t;i;`using];q:.ks.readnames[t;i];names:*q;i:q@1
  src:(`join;src;right;names;kw=`left)
 ];(src;i)}
.ks.parseinsert:{[t]
 k:.ks.kind[t;0];v:.ks.val[t;0]
 .ks.require[k _in `word`lit`param;.ks.pos[t;0];"table expected"]
 if[k=`word;v:.ks.ident[t;0]]
 if[k=`lit;.ks.require[4=4:v;.ks.pos[t;0];"table name expected"]]
 a:.ks.expr[t;2;0];i:a@1
 if[.ks.is[t;i;`$";"];i+:1]
 .ks.require[.ks.stop[t;i];.ks.pos[t;i];"unexpected token"]
 (`insert;(k;v);*a;();();+/t[;0]=`param)}

/ Fixed dispatch only. The AST never contains executable input text.
.ks.delta:{:[0=#x;x;x-0,-1 _ x]}
.ks.ratio:{:[0=#x;0#0.0;(0.0+x)%1,-1 _ x]}
.ks.un:{[o;v]
 :[o=`sum;+/v;o=`avg;(0.0++/v)%#v;o=`min;&/v;o=`max;|/v;o=`count;#v;o=`first;*v;o=`last;*|v;o=`sums;+\v;o=`prds;*\v;o=`deltas;.ks.delta v;o=`ratios;.ks.ratio v;o=`reverse;|v;o=`distinct;?v;o=`not;~v;o=`abs;_abs v;o=`sqrt;_sqrt v;o=`asc;:[1=4:v;!v;v@<v];o=`desc;v@>v;o=`mins;&\v;o=`maxs;|\v;o=`avgs;.ks.avgs v;o _in .ks.constructors;.ks.temporal[o;v];o=`$"-";-v;o=`$"+";v;'"ksql unary operator"]}
/ Weighted reductions broadcast a scalar weight/value to the vector length.
.ks.weighted:{[o;a;b]
 .db.need[((4:a) _in 1 -1 2 -2)&(4:b) _in 1 -1 2 -2;"ksql numeric weights"]
 n: :[0>4:a;#a;0>4:b;#b;1]
 a:.ks.expand[a;n];b:.ks.expand[b;n];total:+/a*b
 :[o=`wsum;total;(0.0+total)%+/a]}
.ks.avgs:{[v] (0.0++\v)%1+!#v}
.ks.temporal:{[o;v]
 :[o _in `date`day;.db.date v;o=`month;.db.month v;o=`time;.db.time v;o=`ymd;.db.ymd v;'"ksql temporal constructor"]}
.ks.within:{[a;b].db.need[2=#b;"ksql within bounds"];(~a<*b)&~a>b@1}
.ks.modulus:{[a;b]
 if[(4:a)<0;if[0=#a;:a]]
 if[(4:b)<0;if[0=#b;:b]]
 a!'b}
.ks.bin:{[o;a;b]
 :[o=`$"+";a+b;o=`$"-";a-b;o=`$"*";a*b;o=`$"/";(0.0+a)%b;o=`$"%";.ks.modulus[a;b];o=`$"=";a=b;o=`$"<>";~a=b;o=`$"<";a<b;o=`$">";a>b;o=`$"<=";~a>b;o=`$">=";~a<b;o=`and;a&b;o=`or;a|b;o=`min;a&b;o=`max;a|b;o=`in;:[0<4:a;a _in b;a _lin b];o=`within;.ks.within[a;b];o=`timestamp;.db.timestamp[a;b];o _in `wsum`wavg;.ks.weighted[o;a;b];'"ksql binary operator"]}
/ Context = (reference table;selected row indices;catalog;bound arguments).
.ks.param:{[p;i].db.need[i<#p;"ksql missing parameter"];p@i}
.ks.table:{[c;n].db.need[n _in !c;"ksql unknown table"];.db.validate[c@n]}
.ks.eval:{[a;c]
 k:*a;v:a@1
 :[k=`lit;v;k=`param;.ks.param[c@3;v];k=`col;(.db.col[c@0;v])@c@1;k=`qual;.ks.qualvalue[c;v;a@2];k=`path;.ks.pathvalue[c;v;.ks.pathattr[c;v]];k=`subquery;.ks.subvalue[(c@4)@v];k=`un;.ks.un[v;_f[a@2;c]];k=`bin;.ks.bin[v;_f[a@2;c];_f[a@3;c]];k=`list;_f[;c]'v;'"ksql expression"]}
/ Convert scalar results to a column, without coercing vectors or boxing rows.
.ks.evalresult:{[a;c].[.ks.eval;(a;c);:]}
.ks.checked:{[a;c]r:.ks.evalresult[a;c];if[*r;'r@1];r@1}
.ks.getresults:{[r]
 bad:&{*x}'r;if[#bad;'(r@*bad)@1];{x@1}'r}
.ks.evalfields:{[fields;ctx].ks.getresults[.ks.evalresult[;ctx]'fields]}
.ks.expand:{[v;n]if[0<4:v;:n#v];.db.need[n=#v;"ksql result length"];v}
.ks.type:{[v]t:4:v;:[t=-1;`int;t=-2;`float;t=-4;`varchar;t=-3;`byte;'"ksql result type"]}
.ks.nullableattr:{[at]at[`K]:0;at[`S]:0;at[`N]:1;at[`F]:();at}
.ks.calctype:{[a;v]
 :[(*a)=`un;.ks.untype[a@1;v];(*a)=`bin;.ks.bintype[a@1;v];.ks.type v]}
.ks.untype:{[op;v]:[op _in `date`day`month`time;op;.ks.type v]}
.ks.bintype:{[op;v]:[op=`timestamp;`timestamp;.ks.type v]}
.ks.resultattr:{[ctx;a;v]
 :[(*a)=`col;.db.attributes[ctx@0;a@1];(*a)=`qual;.ks.nullableattr[.ks.qualattr[ctx;a@1;a@2]];(*a)=`path;.ks.nullableattr[.ks.pathattr[ctx;a@1]];.,(`T;.ks.calctype[a;v])]}
.ks.grouprattr:{[ctx;a;v]
 at:.ks.resultattr[ctx;a;v];at[`K]:0;at[`S]:0;at[`N]:1;at[`F]:();at}
.ks.fieldname:{[node]
 if[(*node)=`un;node:node@2]
 :[(*node)=`col;node@1;(*node)=`qual;node@2;(*node)=`path;*|node@1;`]}
.ks.names:{[p]
 r:0#`;j:0;do[#p;a:p[j;0];if[a=`;a:.ks.fieldname p[j;1]];if[a=`;a:`x];b:a;k:1;while[b _in r;b:`$($a),$k;k+:1];r,:,b;j+:1];r}
/ WHERE predicates are applied successively, retaining absolute row indices.
.ks.filterone:{[c;w]
 .db.need[(*w)=`;"ksql where alias"];m:.ks.expand[.ks.checked[w@1;c];#c@1]
 .db.need[(-1=4:m)&(&/m _lin 0 1);"ksql predicate"];c[1]:c[1]@&m;c}
.ks.filter:{[c;w]c .ks.filterone/ w}
/ Trailing WHERE ... BY partitions the source before applying the
/ cascading predicates. Gather surviving absolute indices in source order.
.ks.filtergroup:{[ctx;w;ix]
 ctx[1]:ctx[1]@ix;(.ks.filter[ctx;w])@1}
.ks.filtergroupresult:{[ctx;w;ix].[.ks.filtergroup;(ctx;w;ix);:]}
.ks.filterby:{[ctx;w;b]
 n:#ctx@1;keys:.ks.expand[;n]' .ks.evalfields[b[;1];ctx]
 key: :[1=#keys;*keys;+keys];groups:=key
 if[0=#groups;:.ks.filter[ctx;w]]
 ix:,/.ks.getresults[.ks.filtergroupresult[ctx;w;]'groups]
 ctx[1]:ix@<ix;ctx}
.ks.subvalue:{[tab]
 .db.need[1=#!tab;"ksql subquery column count"];tab@*!tab}
.ks.keypart:{[t;n;v]
 v:.ks.enumvalue[.db.attributes[t;n];v];if[0<4:v;v:,v];v}
.ks.keysource:{[tab;expr;p]
 names:(!tab)@.db.keycols .db.schema tab
 .db.need[0<#names;"db no key"]
 v:.ks.ddlvalue[expr;p]
 if[1=#names;v:,v]
 .db.need[(#names)=#v;"db key count"]
 .db.keyrows[tab;.ks.keypart[tab;;]'[names;v]]}
.ks.source:{[src;catalog;p;subs]
 k:*src;v:src@1
 :[k=`param;.db.validate[.ks.param[p;v]];k=`subquery;subs@v;k=`keysource;.ks.keysource[_f[v;catalog;p;subs];src@2;p];k=`join;.db.join[_f[v;catalog;p;subs];_f[src@2;catalog;p;subs];src@3;src@3;src@4];.ks.table[catalog;v]]}
/ Evaluate select fields over vectors. A result containing only scalar
/ expressions has one row; mixed scalar/vector expressions broadcast.
.ks.checkexpr:{[node;ctx]
 k:*node;v:node@1
 if[k=`col;.db.need[v _in !(ctx@0);"db unknown column"];:1]
 if[k=`qual;.ks.qualattr[ctx;v;node@2];:1]
 if[k=`path;.ks.pathattr[ctx;v];:1]
 if[k=`un;:_f[node@2;ctx]]
 if[k=`bin;left:_f[node@2;ctx];right:_f[node@3;ctx];:left&right]
 if[k=`list;j:0;while[j<#v;ok:_f[v@j;ctx];j+:1];:1]
 1}
.ks.checkfields:{[fields;ctx]j:0;while[j<#fields;.ks.checkexpr[fields[j;1];ctx];j+:1];1}
.ks.project:{[c;phrase]
 t:c@0;n:#c@1
 if[0=#phrase;:.db.take[t;c@1]]
 names:.ks.names phrase;v:.ks.evalfields[phrase[;1];c]
 lens:{:[0<4:x;-1;#x]}'v
 sz: :[&/lens=-1;1;*lens@&~lens=-1]
 out:();sc:();direct:0#`;j:0;do[#phrase;node:phrase[j;1];if[(*node)=`col;direct,:,node@1];j+:1];keep: &/((!t)@.db.keycols .db.schema t) _lin direct;j:0;do[#v;col:.ks.expand[v@j;sz];at:.ks.resultattr[c;phrase[j;1];col];if[`F _in !at;at[`F]:()];if[~keep;at[`K]:0];out,: ,col;sc,: ,at;j+:1]
 .db.make[names;out;sc]}
/ Only explicitly named existing columns may be updated in this tier.
/ All replacement expressions see the same filtered original table.
.ks.replacefields:{[c;phrase;groups]
 t:c@0;n:#c@1;names:.ks.names phrase
 .db.need[&/names _lin !t;"ksql update column"]
 raw:();j:0;do[#phrase;nm:phrase[j;0];if[nm=`;nm:.ks.fieldname phrase[j;1]];raw,:,nm;j+:1];.db.need[names~raw;"ksql update field names"]
 v: :[0=#groups;.ks.expand[;n]' .ks.evalfields[phrase[;1];c];.ks.groupupdates[c;phrase[;1];groups]]
 b:. .ks.getresults[.ks.batchresult[t;;]'[names;v]]
 .db.update[t;c@1;b]}
.ks.execute:{[plan;catalog;stmtparams]
 .db.need[5=4:catalog;"ksql catalog"];.db.need[(4:stmtparams) _in 0 -1 -2 -3 -4;"ksql parameters"]
 .db.need[(#stmtparams)=plan@5;"ksql parameter count"]
 subplans: :[7<#plan;plan@7;()]
 subs:.ks.execsubs[subplans;catalog;stmtparams;()]
 .ks.executeone[plan;catalog;stmtparams;subs]}
.ks.execsubs:{[ps;cat;p;subs]
 :[0=#ps;subs;_f[1 _ ps;cat;p;subs,,.ks.executeone[*ps;cat;p;subs]]]}
.ks.executeone:{[plan;catalog;stmtparams;subs]
 stmtop:plan@0;.db.need[stmtop _in `select`update`delete`insert;"ksql catalog change required"];stmtsrc:plan@1;stmtfields:plan@2;stmtgroups:plan@3;stmtwhere:plan@4
 .db.need[(stmtop _in `select`update)|0=#stmtgroups;"ksql grouped mutation not yet supported"]
 .db.need[~((stmtop _in `update`delete`insert)&(`lit=*stmtsrc));"ksql in-place mutation not yet supported"]
 .db.need[(stmtop=`select)|(*stmtsrc) _in `word`param;"ksql derived mutation source"]
 stmttable:.ks.source[stmtsrc;catalog;stmtparams;subs];stmtctx:(stmttable;!.db.rows stmttable;catalog;stmtparams;subs)
 if[stmtop=`insert;.ks.checkexpr[stmtfields;stmtctx]]
 if[~stmtop=`insert;.ks.checkfields[stmtfields;stmtctx]]
 .ks.checkfields[stmtgroups;stmtctx];.ks.checkfields[stmtwhere;stmtctx]
 stmtwb: :[6<#plan;plan@6;()]
 .ks.checkfields[stmtwb;stmtctx]
 stmtctx: :[0=#stmtwb;.ks.filter[stmtctx;stmtwhere];.ks.filterby[stmtctx;stmtwhere;stmtwb]]
 :[stmtop=`select;.ks.selectquery[stmtctx;stmtfields;stmtgroups];stmtop=`update;.ks.doupdate[stmtctx;stmtfields;stmtgroups];stmtop=`delete;.ks.dodelete[stmtctx;stmtfields;stmtwhere];stmtop=`insert;.ks.addrows[stmtctx;stmtfields];'"ksql statement"]}
.ks.doupdate:{[c;a;b].db.need[0<#a;"ksql update fields"];.ks.replacefields[c;a;b]}
.ks.dodelete:{[c;a;w]
 t:c@0
 if[#a;.db.need[0=#w;"ksql delete fields and where"];.db.need[&/{(`=x@0)&`col=*x@1}'a;"ksql delete fields"];:.db.project[t;(!t) _hat a[;1;1]]]
 .db.need[0<#w;"ksql delete where"];.db.delete[t;c@1]}
.ks.run:{[s;catalog;p].ks.execute[.ks.parse s;catalog;p]}

/ Grouping uses vector key tuples and native group/grade, not row dictionaries.
/ Group contexts share the source table and gather only referenced columns.
.ks.selectquery:{[c;a;b]
 :[0=#b;.ks.project[c;a];.ks.groupquery[c;a;b]]}
.ks.groupquery:{[c;a;b]
 t:c@0;n:#c@1;names:.ks.names[b,a]
 keys:.ks.expand[;n]' .ks.evalfields[b[;1];c]
 key: :[1=#keys;*keys;+keys];groups:=key
 ix: :[0=#groups;!0;{*x}'groups]
 if[#ix;gorder:<key@ix;ix:ix@gorder;groups:groups@gorder]
 out:();sc:();j:0
 do[#b;col:(keys@j)@ix;at:.ks.resultattr[c;b[j;1];col];if[`F _in !at;at[`F]:()];at[`K]:0;at[`S]:0;out,:,col;sc,:,at;j+:1]
 if[#a;vals:.ks.groupcol[;c;groups]'a[;1];out,:vals;sc,:.ks.grouprattr[c;;]'[a[;1];vals]]
 good:1;j:0;do[#b;ty:sc[j;`T];if[(~ty _in `int`varchar`date`day`month`enum)|(|/.db.isnull[ty;out@j]);good:0];j+:1]
 if[good;j:0;do[#b;sc[j;`K]:1;j+:1]]
 .db.make[names;out;sc]}


/ Grouped updates evaluate each RHS against the same original group.
/ Relative group indices are concatenated and graded once, restoring the
/ filtered source order before a single validated table amendment.
.ks.updategroup:{[expr;ctx;ix]
 ctx[1]:ctx[1]@ix;.ks.expand[.ks.checked[expr;ctx];#ix]}
.ks.updategroupresult:{[expr;ctx;ix].[.ks.updategroup;(expr;ctx;ix);:]}
.ks.updategroupcol:{[ctx;groups;order;expr]
 :[0=#groups;.ks.updategroup[expr;ctx;!0];(,/.ks.getresults[.ks.updategroupresult[expr;ctx;]'groups])@order]}
.ks.groupupdates:{[ctx;exprs;by]
 n:#ctx@1;keys:.ks.expand[;n]' .ks.evalfields[by[;1];ctx]
 key: :[1=#keys;*keys;+keys];groups:=key
 order:<,/groups
 .ks.updategroupcol[ctx;groups;order;]'exprs}

/ Positional INSERT lists, scalar row or equal-length vectors. Keyed
/ batches replace matching rows and append new ones in input order.
.ks.addrows:{[ctx;expr]
 tab:ctx@0;names:!tab
  .db.need[(1=#names)|(*expr) _in `list`param;"ksql insert list expected"]
 vals:.ks.checked[expr;ctx];if[(1=#names)&~(*expr) _in `list`param;vals:,vals];.db.need[(#names)=#vals;"ksql insert column count"]
 b:. .ks.getresults[.ks.batchresult[tab;;]'[names;vals]]
 batch:.db.make[names;.db.cols b;.db.schema tab]
 keyix:.db.keycols .db.schema tab
 if[0=#keyix;:.db.insert[tab;batch]]
 oldkeys:.db.keys[.db.cols tab;keyix];newkeys:.db.keys[.db.cols batch;keyix]
 hit:.db.hfind[oldkeys;newkeys];inrow:&hit<#oldkeys;outrow:&hit=#oldkeys
 if[#inrow;tab:.db.update[tab;hit@inrow;.db.take[batch;inrow]]]
 if[#outrow;tab:.db.insert[tab;.db.take[batch;outrow]]]
 tab}
/ Explicit candidate-catalog publication. No global bindings are written.
.ks.register:{[catalog;name;tab]
 .db.need[5=4:catalog;"ksql catalog"];.db.need[(4=4:name)&~name=`;"ksql table name"]
 .db.catput[catalog;name;tab]}
.ks.change:{[plan;catalog;params]
 if[(*plan) _in `create`drop`alter`namedinsert;:.ks.ddlchange[plan;catalog;params]]
 .db.need[(*plan) _in `update`delete`insert;"ksql mutation expected"]
 src:plan@1;.db.need[`lit=*src;"ksql quoted mutation target expected"]
 name:src@1;plan[1;0]:`word
 if[(*plan)=`delete;if[#plan@2;.ks.checkdropcols[plan;catalog;name]]]
 tab:.ks.execute[plan;catalog;params];.ks.register[catalog;name;tab]}

.ks.groupvalue:{[expr;ctx;ix]
 ctx[1]:ctx[1]@ix;v:.ks.checked[expr;ctx];.db.need[(4:v) _in 1 2 3 4;"ksql grouped scalar expected"];v}
.ks.groupcol:{[expr;ctx;groups]
 :[0=#groups;0#.ks.groupvalue[expr;ctx;!0];.ks.groupvalue[expr;ctx;]'groups]}

/ Catalog DDL grammar uses the existing token stream. No generated K text.
.ks.endstmt:{[ts;i]
 if[.ks.is[ts;i;`$";"];i+:1]
 .ks.require[.ks.stop[ts;i];.ks.pos[ts;i];"unexpected token"];1}
.ks.readnames:{[ts;i]
 i:.ks.expect[ts;i;`$"("];names:,.ks.ident[ts;i];i+:1
 while[.ks.is[ts;i;`$","];names,:,.ks.ident[ts;i+1];i+:2]
 i:.ks.expect[ts;i;`$")"];(names;i)}
.ks.readfk:{[ts;i;child]
 i:.ks.expect[ts;i;`references];parent:.ks.ident[ts;i];z:.ks.readnames[ts;i+1]
 ((parent;child;*z);z@1)}
.ks.readdefault:{[ts;i]
 if[.ks.is[ts;i;`null];:((`null;_n);i+1)]
 z:.ks.readexpr[ts;i;0;1]
 .ks.require[.ks.defaultnode[*z];.ks.pos[ts;i];"literal or parameter default expected"];z}
.ks.defaultnode:{[a]:[(*a) _in `lit`param;1;(*a)=`un;(a@1) _in .ks.constructors;(*a)=`bin;(a@1)=`timestamp;0]}
.ks.coldef:{[ts;i]
 nm:.ks.ident[ts;i];ty:.ks.ident[ts;i+1];i+:2;dm:`;nn:1;kk:0;dv:();fk:();seen:0#`
 .ks.require[ty _in .db.types;.ks.pos[ts;i-1];"column type expected"]
 if[ty=`enum;dm:.ks.ident[ts;i];i+:1]
 while[(.ks.kind[ts;i]=`word)&(.ks.val[ts;i]) _in `not`null`primary`default`references;
  kw:.ks.val[ts;i];p:.ks.pos[ts;i];i+:1
  flag: :[kw _in `not`null;`null;kw]
  .ks.require[~flag _in seen;p;"duplicate column constraint"];seen,:,flag
  if[kw=`not;i:.ks.expect[ts;i;`null];nn:0]
  if[kw=`null;nn:1]
  if[kw=`primary;i:.ks.expect[ts;i;`key];kk:1]
  if[kw=`default;z:.ks.readdefault[ts;i];dv:*z;i:z@1]
  if[kw=`references;z:.ks.readfk[ts;i-1;,nm];fk:*z;i:z@1]
 ];((nm;ty;dm;nn;kk;dv;fk);i)}
.ks.tabledef:{[ts;i]
 i:.ks.expect[ts;i;`$"("];cols:();pk:();refs:();more:1
 while[more;
  item:0
  if[.ks.is[ts;i;`primary];item:1;
   .ks.require[0=#pk;.ks.pos[ts;i];"duplicate primary key"];i:.ks.expect[ts;i+1;`key];z:.ks.readnames[ts;i];pk:*z;i:z@1
  ]
  if[(~item)&.ks.is[ts;i;`foreign];item:1;
   i:.ks.expect[ts;i+1;`key];z:.ks.readnames[ts;i];f:.ks.readfk[ts;z@1;*z];refs,:,*f;i:f@1
  ]
  / A non-constraint item begins with a column name.
  if[~item;z:.ks.coldef[ts;i];cols,:,*z;i:z@1]
  more:.ks.is[ts;i;`$","];if[more;i+:1]
 ];i:.ks.expect[ts;i;`$")"];((cols;pk;refs);i)}
.ks.parseddl:{[ts]
 op:.ks.val[ts;0];kind:.ks.val[ts;1]
 .ks.require[(.ks.kind[ts;1]=`word)&kind _in `table`domain;.ks.pos[ts;1];"table or domain expected"]
 nm:.ks.ident[ts;2];i:3;payload:();action:`
 if[op=`create;
  if[kind=`table;z:.ks.tabledef[ts;i];payload:*z;i:z@1]
  if[kind=`domain;i:.ks.expect[ts;i;`as];z:.ks.expr[ts;i;0];payload:*z;i:z@1]]
 if[op=`alter;
  action:.ks.val[ts;i];.ks.require[(.ks.kind[ts;i]=`word)&action _in `add`drop;.ks.pos[ts;i];"add or drop expected"];i+:1
  if[kind=`table;
   i:.ks.expect[ts;i;`column]
   if[action=`add;z:.ks.coldef[ts;i];payload:*z;i:z@1]
   if[action=`drop;payload:.ks.ident[ts;i];i+:1]]
  if[kind=`domain;.ks.require[action=`add;.ks.pos[ts;i];"domain append expected"];z:.ks.expr[ts;i;0];payload:*z;i:z@1]]
 .ks.endstmt[ts;i];(op;kind;nm;action;payload;+/ts[;0]=`param)}
.ks.parsenamedinsert:{[ts]
 i:.ks.expect[ts;1;`into];nm:.ks.ident[ts;i];z:.ks.readnames[ts;i+1];names:*z;i:z@1
 i:.ks.expect[ts;i;`values];z:.ks.expr[ts;i;0];.ks.endstmt[ts;z@1]
 (`namedinsert;`table;nm;names;*z;+/ts[;0]=`param)}

/ DDL execution. Defaults and domain expressions are bound data only.
.ks.ddlvalue:{[expr;p]
 k:*expr;v:expr@1
 :[k=`lit;v;k=`param;.ks.param[p;v];k=`list;_f[;p]'v;k=`un;.ks.ddlun[v;_f[expr@2;p]];k=`bin;.ks.ddlbin[v;_f[expr@2;p];_f[expr@3;p]];'"ksql DDL value expected"]}
.ks.ddlun:{[op;v].db.need[op _in .ks.constructors;"ksql DDL value expected"];.ks.temporal[op;v]}
.ks.ddlbin:{[op;a;b].db.need[op=`timestamp;"ksql DDL value expected"];.db.timestamp[a;b]}
.ks.domainvalue:{[expr;p]
 v:.ks.ddlvalue[expr;p];if[4=4:v;v:,v];.db.domain v}
.ks.enumvalue:{[at;v]
 :[~(at@`T)=`enum;v;4=4:v;*.db.enum[at@`E;,v];-4=4:v;.db.enum[at@`E;v];v]}
.ks.colattr:{[def;cat;p]
 ty:def@1;dm:def@2;at:.((`T;ty);(`N;def@3);(`K;def@4))
 if[ty=`enum;at[`U]:dm;at[`E]:.db.catdomain[cat;dm]]
 dv:def@5
 if[#dv;v: :[(*dv)=`null;.db.null ty;.ks.ddlvalue[dv;p]];at[`D]:.ks.enumvalue[at;v]]
 at}
.ks.colattrs:{[defs;cat;p]
 :[1=#defs;,.ks.colattr[*defs;cat;p];.ks.multicolattrs[defs;cat;p]]}
.ks.multicolattrs:{[defs;cat;p]
 / Explicit traps preserve validation errors across each.
 res:{[cat;p;d].[.ks.colattr;(d;cat;p);:]}[cat;p;]'defs
 .ks.getresults res}
.ks.attachrefs:{[tab;defs;refs]
 j:0
 do[#defs;f:defs[j;6];if[#f;refs,:,f];j+:1]
 / references are installed on the candidate before catalog validation.
 j:0;while[j<#refs;res:.[.ks.addref;(tab;refs@j);:];if[*res;'res@1];tab:res@1;j+:1];tab}
.ks.addref:{[tab;f].db.foreign[tab;f@0;f@1;f@2]}
.ks.newtable:{[payload;cat;p]
 defs:payload@0;pk:payload@1;refs:payload@2
 .db.need[0<#defs;"db columns"];names:{*x}'defs;.db.catnames names
 attrs:.ks.colattrs[defs;cat;p]
 if[#pk;
  .db.catnames pk;.db.need[&/pk _lin names;"db unknown column"]
  .db.need[0=#&{x@4}'defs;"db duplicate primary key"]
  / Existing table key order is physical column order.
  .db.need[pk~names@&names _lin pk;"db key column order"]
  j:0;do[#attrs;attrs[j;`K]:(names@j) _in pk;j+:1]]
 tab:.db.new[names;attrs];.ks.attachrefs[tab;defs;refs]}
.ks.addcolumn:{[tab;def;cat;p]
 at:.ks.colattr[def;cat;p];.db.need[0=at[`K];"db add key column"]
 tab:.db.addcol[tab;def@0;at];.ks.attachrefs[tab;,def;()]}
.ks.batchcol:{[tab;n;v]
 v:.ks.enumvalue[.db.attributes[tab;n];v];if[0<4:v;v:,v];(n;v)}
.ks.batchresult:{[tab;n;v].[.ks.batchcol;(tab;n;v);:]}
.ks.namedbatch:{[tab;names;expr;p]
 .db.catnames names;.db.need[&/names _lin !tab;"db unknown column"]
 vals:.ks.ddlvalue[expr;p]
 if[1=#names;vals:,vals]
 .db.need[(#names)=#vals;"ksql insert column count"]
 . .ks.getresults[.ks.batchresult[tab;;]'[names;vals]]}
.ks.ddlchange:{[plan;cat;p]
 .db.need[5=4:cat;"db catalog"];.db.need[(4:p) _in 0 -1 -2 -3 -4;"ksql parameters"];.db.need[(#p)=plan@5;"ksql parameter count"]
 op:plan@0;kind:plan@1;nm:plan@2;action:plan@3;v:plan@4
 if[op=`create;
  x: :[kind=`table;.ks.newtable[v;cat;p];.ks.domainvalue[v;p]]
  :.db.catcreate[cat;nm;x]]
 if[op=`drop;
  x:.db.catitem[cat;nm];.db.need[ :[kind=`table;5=4:x;-4=4:x];"db catalog kind"]
  :.db.catdrop[cat;nm]]
 if[op=`namedinsert;
  tab:.db.cattable[cat;nm];b:.ks.namedbatch[tab;action;v;p];:.db.catput[cat;nm;.db.insert[tab;b]]]
 if[kind=`domain;:.db.extdomain[cat;nm;.ks.domainvalue[v;p]]]
 tab:.db.cattable[cat;nm]
 x: :[action=`add;.ks.addcolumn[tab;v;cat;p];.db.dropcol[tab;v]]
 .db.catput[cat;nm;x]}
.ks.checkdropcols:{[plan;cat;nm]
 tab:.db.cattable[cat;nm];names:{x@1}'plan@2;cols:{x@1}'names
 / Validate restricted drops independently; execute preserves old projection semantics.
 j:0;while[j<#cols;res:.[.db.dropcol;(tab;cols@j);:];if[*res;'res@1];tab:res@1;j+:1];1}
.ks.apply:{[s;cat;p].ks.change[.ks.parse s;cat;p]}

/ A qualifier is either a named catalog table or an unambiguous relationship
/ anchored on a column of the reference table. Reject a collision.
.ks.qualref:{[ctx;name]
 tab:ctx@0;refs:()
 if[name _in !tab;refs:.db.attr[.db.attributes[tab;name];`F;()]]
 .db.need[~(#refs)&name _in !(ctx@2);"ksql ambiguous qualifier"]
 .db.need[(#refs)<2;"ksql ambiguous relationship"];refs}
.ks.qualattr:{[ctx;name;col]
 refs:.ks.qualref[ctx;name]
 par: :[#refs;.ks.table[ctx@2;(*refs)@0];.ks.table[ctx@2;name]]
 .db.attributes[par;col]}
.ks.qualvalue:{[ctx;name;col]
 refs:.ks.qualref[ctx;name]
 :[#refs;(.db.follow[ctx@2;ctx@0;name;*refs;col])@ctx@1;.db.col[.ks.table[ctx@2;name];col]]}

/ Multi-hop paths must start on the reference table. Each hop maps the
/ surviving source indices to parent indices; null keys never index a
/ parent table and their output positions are filled with typed nulls.
.ks.pathref:{[ctx;anchor]
 refs:.ks.qualref[ctx;anchor];.db.need[1=#refs;"ksql relationship expected"];*refs}
.ks.pathattr:{[ctx;names]
 if[1=#names;:.db.attributes[ctx@0;*names]]
 ref:.ks.pathref[ctx;*names];ctx[0]:.ks.table[ctx@2;ref@0]
 _f[ctx;1 _ names]}
.ks.pathvalue:{[ctx;names;at]
 if[1=#names;:(.db.col[ctx@0;*names])@ctx@1]
 ref:.ks.pathref[ctx;*names];ix:.db.fkmatch[ctx@2;ctx@0;*names;ref]
 map:(.db.rows ctx@0)#0N;map[*ix]:ix@1
 hits:map@ctx@1;ok:&~hits=0N
 out:.db.fill[.,(`T;at@`T);#hits]
 ctx[0]:.ks.table[ctx@2;ref@0];ctx[1]:hits@ok
 vals:_f[ctx;1 _ names;at];out[ok]:vals;out}
