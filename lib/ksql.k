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
.ks.monads:`sum`avg`min`max`count`first`last`sums`prds`deltas`ratios`reverse`distinct`not`abs`sqrt`asc`desc
.ks.dyads:`$'("+";"-";"*";"/";"%";"=";"<>";"<";">";"<=";">=";"and";"or";"in";"within";"min";"max")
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
 if[k _in `lit`param;:((k;v);i+1)]
 if[.ks.is[t;i;`$"("];
  a:_f[t;i+1;d+1;0];i:a@1;a:*a
  if[.ks.is[t;i;`$","];l:,a;while[.ks.is[t;i;`$","];b:_f[t;i+1;d+1;0];l,: ,*b;i:b@1];a:(`list;l)]
  :(a;.ks.expect[t;i;`$")"])]
 if[(.ks.is[t;i;`$"-"])|.ks.is[t;i;`$"+"];
  if[(`lit=.ks.kind[t;i+1])&(p+1)=.ks.pos[t;i+1];
   num:.ks.val[t;i+1];if[(4:num) _in 1 2; if[v=`$"-";num:-num];:((`lit;num);i+2)]]]
 if[(k _in `op`word)&(v _in .ks.monads)|(.ks.is[t;i;`$"-"])|.ks.is[t;i;`$"+"];
  if[.ks.is[t;i+1;`$"["];a:_f[t;i+2;d+1;0];:((`un;v;*a);.ks.expect[t;a@1;`$"]"])]
  a:_f[t;i+1;d+1;0];:((`un;v;*a);a@1)]
 v:.ks.ident[t;i];i+:1
 if[.ks.is[t;i;`$"."];w:.ks.ident[t;i+1];:((`qual;v;w);i+2)]
 ((`col;v);i)}
.ks.expr:{[t;i;d].ks.readexpr[t;i;d;0]}
/ A phrase is a general list of (explicit alias or empty symbol;expression).
.ks.phrase:{[t;i]
 r:();more:1
 while[more;
  .ks.require[~.ks.stop[t;i];.ks.pos[t;i];"expression expected"]
  n:`;if[(`word=.ks.kind[t;i])&.ks.is[t;i+1;`$":"];n:.ks.ident[t;i];i+:2]
  a:.ks.expr[t;i;0];r,: ,(n;*a);i:a@1
  more:.ks.is[t;i;`$","];if[more;i+:1]
 ];(r;i)}
.ks.stop:{[t;i] .ks.kind[t;i]=`end}
.ks.parse:{[s]
 t:.ks.lex s;i:0;o:.ks.val[t;i]
 if[1<#t;if[.ks.is[t;1;`insert];:.ks.parseinsert[t]]]
 .ks.require[(`word=.ks.kind[t;i])&o _in `select`update`delete;.ks.pos[t;i];"select, update or delete expected"]
 i+:1;a:();b:();w:()
 if[~(.ks.is[t;i;`from])|.ks.is[t;i;`by];q:.ks.phrase[t;i];a:*q;i:q@1]
 if[.ks.is[t;i;`by];q:.ks.phrase[t;i+1];b:*q;i:q@1]
 i:.ks.expect[t;i;`from];k:.ks.kind[t;i];v:.ks.val[t;i]
 .ks.require[k _in `word`lit`param;.ks.pos[t;i];"table expected"]
 if[k=`word;v:.ks.ident[t;i]]
 if[k=`lit;.ks.require[4=4:v;.ks.pos[t;i];"table name expected"]]
 src:(k;v);i+:1
 if[.ks.is[t;i;`where];q:.ks.phrase[t;i+1];w:*q;i:q@1;.ks.require[&/w[;0]=`;.ks.pos[t;i];"where alias"]]
 if[.ks.is[t;i;`$";"];i+:1]
 .ks.require[.ks.stop[t;i];.ks.pos[t;i];"unexpected token"]
 (o;src;a;b;w;+/t[;0]=`param)}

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
 :[o=`sum;+/v;o=`avg;(0.0++/v)%#v;o=`min;&/v;o=`max;|/v;o=`count;#v;o=`first;*v;o=`last;*|v;o=`sums;+\v;o=`prds;*\v;o=`deltas;.ks.delta v;o=`ratios;.ks.ratio v;o=`reverse;|v;o=`distinct;?v;o=`not;~v;o=`abs;_abs v;o=`sqrt;_sqrt v;o=`asc;:[1=4:v;!v;v@<v];o=`desc;v@>v;o=`$"-";-v;o=`$"+";v;'"ksql unary operator"]}
.ks.within:{[a;b].db.need[2=#b;"ksql within bounds"];(~a<*b)&~a>b@1}
.ks.modulus:{[a;b]
 if[(4:a)<0;if[0=#a;:a]]
 if[(4:b)<0;if[0=#b;:b]]
 a!'b}
.ks.bin:{[o;a;b]
 :[o=`$"+";a+b;o=`$"-";a-b;o=`$"*";a*b;o=`$"/";(0.0+a)%b;o=`$"%";.ks.modulus[a;b];o=`$"=";a=b;o=`$"<>";~a=b;o=`$"<";a<b;o=`$">";a>b;o=`$"<=";~a>b;o=`$">=";~a<b;o=`and;a&b;o=`or;a|b;o=`min;a&b;o=`max;a|b;o=`in;:[0<4:a;a _in b;a _lin b];o=`within;.ks.within[a;b];'"ksql binary operator"]}
/ Context = (reference table;selected row indices;catalog;bound arguments).
.ks.param:{[p;i].db.need[i<#p;"ksql missing parameter"];p@i}
.ks.table:{[c;n].db.need[n _in !c;"ksql unknown table"];.db.validate[c@n]}
.ks.eval:{[a;c]
 k:*a;v:a@1
 :[k=`lit;v;k=`param;.ks.param[c@3;v];k=`col;(.db.col[c@0;v])@c@1;k=`qual;.db.col[.ks.table[c@2;v];a@2];k=`un;.ks.un[v;_f[a@2;c]];k=`bin;.ks.bin[v;_f[a@2;c];_f[a@3;c]];k=`list;_f[;c]'v;'"ksql expression"]}
/ Convert scalar results to a column, without coercing vectors or boxing rows.
.ks.evalresult:{[a;c].[.ks.eval;(a;c);:]}
.ks.checked:{[a;c]r:.ks.evalresult[a;c];if[*r;'r@1];r@1}
.ks.getresults:{[r]
 bad:&{*x}'r;if[#bad;'(r@*bad)@1];{x@1}'r}
.ks.evalfields:{[fields;ctx].ks.getresults[.ks.evalresult[;ctx]'fields]}
.ks.expand:{[v;n]if[0<4:v;:n#v];.db.need[n=#v;"ksql result length"];v}
.ks.type:{[v]t:4:v;:[t=-1;`int;t=-2;`float;t=-4;`varchar;t=-3;`byte;'"ksql result type"]}
.ks.resultattr:{[t;a;v]
 if[(a@0)=`col;: (.db.schema t)@(!t)?a@1]
 .,(`T;.ks.type v)}
.ks.fieldname:{[node]
 if[(*node)=`un;node:node@2]
 :[(*node)=`col;node@1;(*node)=`qual;node@2;`]}
.ks.names:{[p]
 r:0#`;j:0;do[#p;a:p[j;0];if[a=`;a:.ks.fieldname p[j;1]];if[a=`;a:`x];b:a;k:1;while[b _in r;b:`$($a),$k;k+:1];r,:,b;j+:1];r}
/ WHERE predicates are applied successively, retaining absolute row indices.
.ks.filterone:{[c;w]
 .db.need[(*w)=`;"ksql where alias"];m:.ks.expand[.ks.checked[w@1;c];#c@1]
 .db.need[(-1=4:m)&(&/m _lin 0 1);"ksql predicate"];c[1]:c[1]@&m;c}
.ks.filter:{[c;w]c .ks.filterone/ w}
.ks.source:{[src;catalog;p]
 k:*src;v:src@1
 if[k=`param;t:.ks.param[p;v];:.db.validate[t]]
 .ks.table[catalog;v]}
/ Evaluate select fields over vectors. A result containing only scalar
/ expressions has one row; mixed scalar/vector expressions broadcast.
.ks.checkexpr:{[node;ctx]
 k:*node;v:node@1
 if[k=`col;.db.need[v _in !(ctx@0);"db unknown column"];:1]
 if[k=`qual;oth:.ks.table[ctx@2;v];.db.need[(node@2) _in !oth;"db unknown column"];:1]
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
 out:();sc:();direct:0#`;j:0;do[#phrase;node:phrase[j;1];if[(*node)=`col;direct,:,node@1];j+:1];keep: &/((!t)@.db.keycols .db.schema t) _lin direct;j:0;do[#v;col:.ks.expand[v@j;sz];at:.ks.resultattr[t;phrase[j;1];col];if[~keep;at[`K]:0];out,: ,col;sc,: ,at;j+:1]
 .db.make[names;out;sc]}
/ Only explicitly named existing columns may be updated in this tier.
/ All replacement expressions see the same filtered original table.
.ks.replacefields:{[c;phrase]
 t:c@0;n:#c@1;names:.ks.names phrase
 .db.need[&/names _lin !t;"ksql update column"]
 raw:();j:0;do[#phrase;nm:phrase[j;0];if[nm=`;nm:.ks.fieldname phrase[j;1]];raw,:,nm;j+:1];.db.need[names~raw;"ksql update field names"]
 v:.ks.expand[;n]' .ks.evalfields[phrase[;1];c]
 .db.update[t;c@1;names!v]}
.ks.execute:{[plan;catalog;stmtparams]
 .db.need[5=4:catalog;"ksql catalog"];.db.need[(4:stmtparams) _in 0 -1 -2 -3 -4;"ksql parameters"]
 stmtop:plan@0;stmtsrc:plan@1;stmtfields:plan@2;stmtgroups:plan@3;stmtwhere:plan@4
 .db.need[(#stmtparams)=plan@5;"ksql parameter count"]
 .db.need[(stmtop=`select)|0=#stmtgroups;"ksql grouped mutation not yet supported"]
 .db.need[~((stmtop _in `update`delete`insert)&(`lit=*stmtsrc));"ksql in-place mutation not yet supported"]
 stmttable:.ks.source[stmtsrc;catalog;stmtparams];stmtctx:(stmttable;!.db.rows stmttable;catalog;stmtparams)
 if[stmtop=`insert;.ks.checkexpr[stmtfields;stmtctx]]
 if[~stmtop=`insert;.ks.checkfields[stmtfields;stmtctx]]
 .ks.checkfields[stmtgroups;stmtctx];.ks.checkfields[stmtwhere;stmtctx]
 stmtctx:.ks.filter[stmtctx;stmtwhere]
 :[stmtop=`select;.ks.selectquery[stmtctx;stmtfields;stmtgroups];stmtop=`update;.ks.doupdate[stmtctx;stmtfields];stmtop=`delete;.ks.dodelete[stmtctx;stmtfields;stmtwhere];stmtop=`insert;.ks.addrows[stmtctx;stmtfields];'"ksql statement"]}
.ks.doupdate:{[c;a].db.need[0<#a;"ksql update fields"];.ks.replacefields[c;a]}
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
 do[#b;col:(keys@j)@ix;at:.ks.resultattr[t;b[j;1];col];at[`K]:0;at[`S]:0;out,:,col;sc,:,at;j+:1]
 if[#a;vals:.ks.groupcol[;c;groups]'a[;1];out,:vals;sc,:{.,(`T;.ks.type x)}'vals]
 good:1;j:0;do[#b;ty:sc[j;`T];if[(~ty _in `int`varchar`date`day`month`enum)|(|/.db.isnull[ty;out@j]);good:0];j+:1]
 if[good;j:0;do[#b;sc[j;`K]:1;j+:1]]
 .db.make[names;out;sc]}


/ Positional INSERT lists, scalar row or equal-length vectors. Keyed
/ batches replace matching rows and append new ones in input order.
.ks.addrows:{[ctx;expr]
 tab:ctx@0;names:!tab
  .db.need[(1=#names)|(*expr) _in `list`param;"ksql insert list expected"]
 vals:.ks.checked[expr;ctx];if[(1=#names)&~(*expr) _in `list`param;vals:,vals];.db.need[(#names)=#vals;"ksql insert column count"]
 vals:{:[0<4:x;,x;x]}'vals
 batch:.db.make[names;vals;.db.schema tab]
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
 catalog[name]:.db.validate tab;catalog}
.ks.change:{[plan;catalog;params]
 .db.need[(*plan) _in `update`delete`insert;"ksql mutation expected"]
 src:plan@1;.db.need[`lit=*src;"ksql quoted mutation target expected"]
 name:src@1;plan[1;0]:`word
 tab:.ks.execute[plan;catalog;params];.ks.register[catalog;name;tab]}

.ks.groupvalue:{[expr;ctx;ix]
 ctx[1]:ctx[1]@ix;v:.ks.checked[expr;ctx];.db.need[(4:v) _in 1 2 3 4;"ksql grouped scalar expected"];v}
.ks.groupcol:{[expr;ctx;groups]
 :[0=#groups;0#.ks.groupvalue[expr;ctx;!0];.ks.groupvalue[expr;ctx;]'groups]}
