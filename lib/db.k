/ Optional column-oriented database library. Load with \l lib/db.k.
/ Tables are ordinary dictionaries of vectors with schema attributes.
/ All modifying operations return a new validated table; publish explicitly.
.db.need:{[ok;msg]if[~ok;'msg];1}
.db.names:{!x}
.db.find:{[a;b] :[0=#b;!0;(#b)#a?/:b]}
.db.hfind:{[a;b] :[0=#b;!0;(#b)#(a;_hash a)?/:b]}
.db.cols:{(. x)[;1]}
.db.schema:{(. x)[;2]}
.db.rows:{#*.db.cols x}
.db.attr:{[a;k;d]:[k _in !a;a@k;d]}
.db.types:`int`float`varchar`byte`varbinary`date`day`month`time`timestamp`enum
.db.null:{[t] :[t _in `int`date`day`month`enum;0N;t _in `float`time`timestamp;0n;t=`varchar;`;t=`byte;"\000";_n]}
.db.empty:{[t] :[t _in `int`date`day`month`enum;!0;t _in `float`time`timestamp;0#0.0;t=`varchar;0#`;t=`byte;"";()]}
.db.isnull:{[t;c] :[t=`varbinary;{_n~x}'c;c=.db.null t]}
.db.typeok:{[t;c] .db.need[t _in .db.types;"db type"];:[t _in `int`date`day`month`enum;-1=4:c;t _in `float`time`timestamp;-2=4:c;t=`varchar;-4=4:c;t=`byte;-3=4:c;(0=4:c)& &/{(4:x) _in -3 3 6}'c]}
.db.flag:{(1=4:x)&x _in 0 1}
.db.keycols:{[a] &{.db.attr[x;`K;0]}'a}
.db.keys:{[c;k] :[1=#k;c@*k;+(c@k)]}
/ Validate a schema and physical columns before returning a table.
.db.domain:{[dm] .db.need[-4=4:dm;"db enum domain"];.db.need[(#dm)=#?dm;"db enum domain"];.db.need[~` _in dm;"db enum domain"];dm}
.db.checkenum:{[at;cl] dm:.db.domain .db.attr[at;`E;0#`];ix:cl@&~.db.isnull[`enum;cl];.db.need[&/(~ix<0)&ix<#dm;"db enum code"]}
.db.checkdata:{[at;cl;nr] .db.need[5=4:at;"db schema"];ty:.db.attr[at;`T;`];.db.need[.db.typeok[ty;cl];"db column type"];.db.need[nr=#cl;"db column length"];nn:.db.attr[at;`N;1];kk:.db.attr[at;`K;0];ss:.db.attr[at;`S;0];.db.need[(.db.flag nn)&(.db.flag kk)&.db.flag ss;"db flag"];if[(0=nn)|kk;.db.need[~|/.db.isnull[ty;cl];"db null"]];if[kk;.db.need[ty _in `int`varchar`date`day`month`enum;"db key type"]];if[ss;.db.need[(!nr)~<cl;"db sorted"]];if[ty=`time;tm:cl@&~.db.isnull[ty;cl];.db.need[&/(~tm<0)&tm<86400;"db time value"]];if[ty=`enum;.db.checkenum[at;cl]];1}
.db.fill:{[at;nr] ty:at@`T;v:.db.attr[at;`D;.db.null ty];if[ty=`varbinary;if[3=4:v;v:,v];:nr#,v];nr#v}
.db.checkdefault:{[at]
 v:at@`D;ty:at@`T
 .db.need[ :[ty=`varbinary;(4:v) _in -3 3 6;0<4:v];"db default type"]
 .db.checkdata[at;.db.fill[at;1];1]}
.db.checkcol:{[at;cl;nr] .db.checkdata[at;cl;nr];if[`D _in !at;.db.checkdefault at];1}
.db.validate:{[t] .db.need[5=4:t;"db table"];n:!t;.db.need[0<#n;"db columns"];.db.need[(#n)=#?n;"db duplicate column"];.db.need[~` _in n;"db column name"];c:.db.cols t;a:.db.schema t;nr:#*c;i:0;do[#n;.db.checkcol[a@i;c@i;nr];i+:1];k:.db.keycols a;if[#k; .db.need[nr=#?.db.keys[c;k];"db duplicate key"]];t}

.db.make:{[n;c;a] .db.need[-4=4:n;"db column names"];.db.need[0=4:c;"db column list"];.db.need[(#n)=#c;"db column count"];.db.need[0=4:a;"db schema list"];.db.need[(#n)=#a;"db schema count"];.db.need[(#n)=#?n;"db duplicate column"];r:();i:0;do[#n;r,:,(n@i;c@i;a@i);i+:1];.db.validate[. r]}
.db.new:{[n;a] .db.make[n;{.db.empty x@`T}'a;a]}
.db.col:{[t;n] .db.need[n _in !t;"db unknown column"];t@n}
/ Projection preserves metadata, but drops all key flags if any key is lost.
.db.project:{[t;n] .db.need[-4=4:n;"db column names"];.db.need[(#n)=#?n;"db duplicate column"];.db.need[&/n _lin !t;"db unknown column"];r:(. t)@.db.find[!t;n];k:.db.keycols .db.schema t;if[~&/((!t)@k) _lin n;i:0;do[#r;r[i;2;`K]:0;i+:1]];.db.validate[. r]}
.db.take:{[t;i] .db.need[-1=4:i;"db indices"];.db.need[&/(~i<0)&i<.db.rows t;"db index"];r:. t;j:0;do[#r;r[j;1]:r[j;1]@i;j+:1];.db.validate[. r]}
.db.where:{[t;f] m:f t;.db.need[-1=4:m;"db predicate"];.db.need[(#m)=.db.rows t;"db predicate length"];.db.need[&/m _lin 0 1;"db predicate"];.db.take[t;&m]}
.db.delete:{[t;i] .db.need[-1=4:i;"db indices"];.db.need[&/(~i<0)&i<.db.rows t;"db index"];.db.take[t;(!.db.rows t) _hat i]}
/ Batch dictionaries need only include supplied columns; omitted columns get defaults.
.db.insert:{[t;b] .db.need[5=4:b;"db batch"];.db.need[&/(!b) _lin !t;"db unknown column"];.db.need[0<#b;"db empty batch schema"];nr:#*.db.cols b;r:. t;i:0;do[#r;at:r[i;2];n:r[i;0];ty:at@`T;v: :[n _in !b;b@n;.db.fill[at;nr]];.db.need[.db.typeok[ty;v];"db column type"];.db.need[nr=#v;"db column length"];r[i;1]:r[i;1],v;i+:1];.db.validate[. r]}
.db.update:{[t;i;b] .db.need[-1=4:i;"db indices"];.db.need[&/(~i<0)&i<.db.rows t;"db index"];.db.need[(#i)=#?i;"db duplicate index"];.db.need[5=4:b;"db batch"];.db.need[&/(!b) _lin !t;"db unknown column"];r:. t;n:!b;j:0;do[#n;p:(!t)?n@j;v:b@n@j;.db.need[.db.typeok[r[p;2;`T];v];"db column type"];.db.need[(#i)=#v;"db column length"];r[p;1;i]:v;j+:1];.db.validate[. r]}
.db.enum:{[domain;v] .db.need[(-4=4:domain)&-4=4:v;"db enum type"];.db.domain domain;i:.db.hfind[domain;v];.db.need[&/(v=`)|i<#domain;"db enum value"];i[&v=`]:0N;i}
.db.decode:{[domain;i] .db.need[-1=4:i;"db enum type"];.db.domain domain;j:&~i=0N;.db.need[&/(~(i@j)<0)&(i@j)<#domain;"db enum code"];r:(#i)#`;r[j]:domain@i@j;r}
.db.date:{[v] .db.need[(4:v) _in 1 -1;"db date type"];.db.need[&/((~v<10101)&~v>99991231);"db date range"];r:_jd v;.db.need[v~_dj r;"db date value"];r}
.db.ymd:{[d] .db.need[(4:d) _in 1 -1;"db date type"];.db.need[&/((~d<_jd 10101)&~d>_jd 99991231);"db date range"];_dj d}
.db.time:{[v] .db.need[(4:v) _in 1 -1 2 -2;"db time type"];.db.need[&/((~v<0)&v<86400);"db time value"];0.0+v}
.db.timestamp:{[days;secs] .db.ymd days;days+(.db.time secs)%86400.0}
/ Hash-based lookup is exact for integer and symbol key vectors.
.db.lookup:{[p;k;v] .db.need[k _in !p;"db unknown column"];c:p@k;.db.need[(4:c) _in -1 -4;"db key type"];.db.need[(4:c)=4:v;"db key type"];.db.need[(#c)=#?c;"db duplicate key"];nv: :[-1=4:c;0N;`];.db.need[~(|/c=nv)| |/v=nv;"db null key"];i:.db.hfind[c;v];.db.need[&/i<#c;"db foreign key"];i}
.db.joincol:{[child;fk;parent;pk;col] v:.db.col[child;fk];at:(. child)[(!child)?fk;2];if[(at@`T)=`enum;v:.db.decode[at@`E;v]];(.db.col[parent;col])@.db.lookup[parent;pk;v]}
.db.groups:{[t;keys] .db.need[-4=4:keys;"db column names"];.db.need[(#keys)=#?keys;"db duplicate column"];.db.need[0<#keys;"db group keys"];.db.need[&/keys _lin !t;"db unknown column"];c:(.db.cols t)@.db.find[!t;keys];k: :[1=#keys;*c;+c];=k}
.db.groupby:{[t;keys;f] g:.db.groups[t;keys];out:();ix:!0;i:0;do[#g;ix,:*g@i;out,:,(f .db.take[t;g@i]);i+:1];c:(.db.cols t)@.db.find[!t;keys];res:();i:0;do[#c;res,:,(c@i)@ix;i+:1];(res;out)}

/ Computed column, group reduction, and key lookup. No string evaluation.
.db.derive:{[t;n;a;f] .db.need[4=4:n;"db column name"];v:f t;r:. t;:[n _in !t;r[(!t)?n]:(n;v;a);r,:,(n;v;a)];.db.validate[. r]}
.db.select:{[t;names;predicate] .db.project[.db.where[t;predicate];names]}
.db.agg:{[t;keys;col;f] g:.db.groups[t;keys];v:.db.col[t;col];ix:!0;out:();i:0;do[#g;ix,:*g@i;out,:,(f v@g@i);i+:1];c:(.db.cols t)@.db.find[!t;keys];res:();i:0;do[#c;res,:,(c@i)@ix;i+:1];(res;out)}
.db.keylookup:{[t;values] k:.db.keycols .db.schema t;.db.need[0<#k;"db no key"];.db.need[(#k)=#values;"db key count"];c:(.db.cols t)@k;i:0;nr:#*values;do[#k;.db.need[(4:c@i)=4:values@i;"db key type"];.db.need[nr=#values@i;"db key length"];i+:1];a:.db.keys[c;!#k];b:.db.keys[values;!#k];ix:.db.hfind[a;b];.db.need[&/ix<#a;"db foreign key"];ix}
.db.month:{[d] y:.db.ymd d;(12*((y%10000)-2035))+(((y%100)!100)-1)}

/ Catalog entries are tables (dictionaries) or named enum domains (symbol vectors).
/ U names a shared domain; E retains the physical domain snapshot.
/ F is a list of (parent table;child columns;parent columns) descriptors
/ anchored on the first child column. MATCH SIMPLE: any null skips the row.
.db.catitem:{[cat;n] .db.need[n _in !cat;"db catalog name"];cat@n}
.db.cattable:{[cat;n] t:.db.catitem[cat;n];.db.need[5=4:t;"db catalog table"];t}
.db.catdomain:{[cat;n] .db.domain[.db.catitem[cat;n]]}
.db.catnames:{[n] .db.need[(-4=4:n)&0<#n;"db column names"];.db.need[(#n)=#?n;"db duplicate column"];n}
.db.attributes:{[t;n] .db.need[n _in !t;"db unknown column"];(.db.schema t)@(!t)?n}
.db.foreign:{[t;parent;child;pk]
 .db.catnames child;.db.catnames pk
 .db.need[(4=4:parent)&~parent=`;"db foreign table"]
 .db.need[(#child)=#pk;"db foreign arity"]
 .db.need[&/child _lin !t;"db unknown column"]
 r:. t;j:(!t)?*child;f:.db.attr[r[j;2];`F;()]
 .db.need[~(parent;child;pk) _in f;"db duplicate foreign key"]
 r[j;2;`F]:f,,(parent;child;pk);.db.validate[. r]}
.db.fkvalues:{[t;n]
 at:.db.attributes[t;n];v:t@n
 :[at[`T]=`enum;.db.decode[at[`E];v];v]}
.db.fktype:{[at] :[at[`T]=`enum;`varchar;at[`T]]}
.db.fkmatch:{[cat;t;anchor;ref]
 .db.need[(0=4:ref)&3=#ref;"db foreign descriptor"]
 dest:ref@0;cn:.db.catnames ref@1;pn:.db.catnames ref@2
 .db.need[(4=4:dest)&~dest=`;"db foreign table"]
 .db.need[anchor=*cn;"db foreign anchor"];.db.need[(#cn)=#pn;"db foreign arity"]
 .db.need[&/cn _lin !t;"db unknown column"]
 par:.db.cattable[cat;dest];pkey:(!par)@.db.keycols .db.schema par
 .db.need[(0<#pkey)&pn~pkey;"db foreign parent key"]
 typ:.db.fktype' .db.attributes[t;]'cn;ptyp:.db.fktype' .db.attributes[par;]'pn
 .db.need[typ~ptyp;"db foreign type"]
 c:.db.fkvalues[t;]'cn;p:.db.fkvalues[par;]'pn
 masks:{[ty;v].db.isnull[ty;v]}'[typ;c]
 rows:&~|/masks
 c:{x@y}[;rows]'c
 a:.db.keys[p;!#pn];b:.db.keys[c;!#cn]
 hits:.db.hfind[a;b];.db.need[&/hits<#a;"db foreign key"];(rows;hits)}
.db.checkfk:{[cat;t;anchor;ref].db.fkmatch[cat;t;anchor;ref];1}
/ Explicitly trap each check so errors cannot be lost in a loop/adverb.
.db.assertresults:{[res]
 bad:&{*x}'res
 if[#bad;'(res@*bad)@1];1}
.db.shape:{[v]:[-4=4:v;.db.domain v;.db.validate v]}
.db.shaperesult:{[v].[.db.shape;,v;:]}
.db.entryresult:{[cat;n].[.db.checkentry;(cat;n);:]}
.db.checklinks:{[cat;t;n]
 at:.db.attributes[t;n];u:.db.attr[at;`U;`]
 if[~u=`;.db.need[(4=4:u)&at[`T]=`enum;"db shared domain"];.db.need[at[`E]~.db.catdomain[cat;u];"db shared domain mismatch"]]
 refs:.db.attr[at;`F;()];.db.need[0=4:refs;"db foreign descriptors"]
 :[0=#refs;1;&/.db.checkfk[cat;t;n;]'refs]}
.db.checkentry:{[cat;n]
 v:cat@n
 if[-4=4:v;.db.domain v;:1]
 &/.db.checklinks[cat;v;]'!v}
.db.catvalidate:{[cat]
 .db.need[5=4:cat;"db catalog"];n:!cat
 .db.need[(#n)=#?n;"db duplicate catalog name"];.db.need[~` _in n;"db catalog name"]
 / Validate all table/domain shapes before reading parent columns.
 .db.assertresults[.db.shaperesult'(. cat)[;1]]
 .db.assertresults[.db.entryresult[cat;]'n];cat}
.db.catput:{[cat;n;v]
 .db.need[5=4:cat;"db catalog"];.db.need[(4=4:n)&~n=`;"db catalog name"]
 cat[n]:v;.db.catvalidate cat}
.db.catcreate:{[cat;n;v]
 .db.need[~n _in !cat;"db catalog exists"];.db.catput[cat;n;v]}
.db.catdrop:{[cat;n]
 .db.catitem[cat;n];r:(. cat)@&~(!cat)=n;.db.catvalidate[. r]}
.db.addcol:{[t;n;at]
 .db.need[~n _in !t;"db column exists"];r:. t
 r,: ,(n;.db.fill[at;.db.rows t];at);.db.validate[. r]}
.db.dropcol:{[t;n]
 .db.need[n _in !t;"db unknown column"]
 / Do not silently drop a local relationship when its anchor disappears.
 refs:,/.db.attr[;`F;()]' .db.schema t
 .db.need[~|/{[n;r]n _in r@1}[n;]'refs;"db foreign column"]
 .db.need[~.db.attr[.db.attributes[t;n];`K;0];"db key column"]
 .db.project[t;(!t) _hat ,n]}
/ Domain codes are stable: only append distinct new symbols, then update
/ E on every dependent column in the same candidate catalog.
.db.extendtable:{[tab;n;dm]
 if[~5=4:tab;:tab]
 r:. tab;j:0
 do[#r;if[n=.db.attr[r[j;2];`U;`];r[j;2;`E]:dm];j+:1];. r}
.db.extdomain:{[cat;n;extra]
 old:.db.catdomain[cat;n];.db.domain extra
 .db.need[~|/extra _lin old;"db enum domain"]
 dm:old,extra;r:. cat;j:0
 do[#r;if[n=r[j;0];r[j;1]:dm];if[~n=r[j;0];r[j;1]:.db.extendtable[r[j;1];n;dm]];j+:1]
 .db.catvalidate[. r]}

/ Follow one declared relationship via vector hash lookup; null child keys
/ produce the physical null of the requested parent column.
.db.follow:{[cat;t;anchor;ref;col]
 par:.db.validate[.db.cattable[cat;ref@0]];at:.db.attributes[par;col]
 ix:.db.fkmatch[cat;t;anchor;ref]
 r:.db.fill[.,(`T;at@`T);.db.rows t];r[*ix]:(par@col)@ix@1;r}

/ Query gathers are not table mutations: repetition and reordering are
/ permitted, and missing right-hand rows are explicitly represented by 0N.
/ Remove guarantees that cannot be preserved by arbitrary gathers.
.db.queryattr:{[at;nullable]
 at[`K]:0;at[`S]:0;at[`F]:();if[nullable;at[`N]:1];at}
.db.gathercol:{[v;at;ix]
 good:&~ix=0N
 if[(#good)=#ix;:v@ix]
 out:.db.fill[.,(`T;at@`T);#ix];out[good]:v@ix@good;out}
.db.gather:{[t;ix]
 .db.need[-1=4:ix;"db indices"]
 .db.need[&/(ix=0N)|(~ix<0)&ix<.db.rows t;"db index"]
 r:. t;j:0;nullable:|/ix=0N
 do[#r;r[j;1]:.db.gathercol[r[j;1];r[j;2];ix];r[j;2]:.db.queryattr[r[j;2];nullable];j+:1]
 .db.validate[. r]}
.db.keyrows:{[t;values]
 t:.db.validate t;r:. .db.gather[t;.db.keylookup[t;values]]
 / All source columns are retained; foreign descriptors remain valid.
 at:.db.schema t;j:0
 do[#r;if[`F _in !at@j;r[j;2;`F]:(at@j)@`F];j+:1]
 .db.validate[. r]}
/ Equijoins compare only exact key types (including decoded enum labels).
/ Group the right side once, hash the distinct keys, then expand the
/ matching row-index vectors in left order and original right order.
.db.joinkeys:{[t;n]
 ty:.db.fktype' .db.attributes[t;]'n
 .db.need[&/ty _lin `int`varchar`date`day`month;"db join key type"]
 v:.db.fkvalues[t;]'n
 valid:&~|/{[a;b].db.isnull[a;b]}'[ty;v]
 (ty;valid;.db.keys[v;!#n])}
.db.joinpairs:{[l;r;ln;rn;outer]
 .db.catnames ln;.db.catnames rn
 .db.need[(#ln)=#rn;"db join arity"]
 a:.db.joinkeys[l;ln];b:.db.joinkeys[r;rn]
 .db.need[(*a)~*b;"db join key type"]
 ri:b@1;rv:(b@2)@ri;groups:=rv
 uk: :[0=#groups;0#rv;rv@{*x}'groups]
 matches:{x@y}[ri;]'groups
 missing: :[outer;,0N;!0]
 matches,:,missing
 li:a@1;hit:(.db.rows l)# #uk
 hit[li]:.db.hfind[uk;(a@2)@li]
 selected:matches@hit
 (&{#x}'selected;:[0=#selected;!0;,/selected])}
.db.join:{[l;r;ln;rn;outer]
 l:.db.validate l;r:.db.validate r
 .db.need[.db.flag outer;"db join outer flag"]
 cols:(!r) _hat rn
 .db.need[~|/cols _lin !l;"db join column collision"]
 ix:.db.joinpairs[l;r;ln;rn;outer]
 left:.db.gather[l;*ix];right:.db.gather[r;ix@1]
 .db.validate[.((. left),(. right)@.db.find[!r;cols])]}
