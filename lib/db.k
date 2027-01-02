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
.db.checkcol:{[at;cl;nr] .db.need[5=4:at;"db schema"];ty:.db.attr[at;`T;`];.db.need[.db.typeok[ty;cl];"db column type"];.db.need[nr=#cl;"db column length"];nn:.db.attr[at;`N;1];kk:.db.attr[at;`K;0];ss:.db.attr[at;`S;0];.db.need[(.db.flag nn)&(.db.flag kk)&.db.flag ss;"db flag"];if[(0=nn)|kk;.db.need[~|/.db.isnull[ty;cl];"db null"]];if[kk;.db.need[ty _in `int`varchar`date`day`month`enum;"db key type"]];if[ss;.db.need[(!nr)~<cl;"db sorted"]];if[ty=`time;tm:cl@&~.db.isnull[ty;cl];.db.need[&/(~tm<0)&tm<86400;"db time value"]];if[ty=`enum;.db.checkenum[at;cl]];1}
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
.db.insert:{[t;b] .db.need[5=4:b;"db batch"];.db.need[&/(!b) _lin !t;"db unknown column"];.db.need[0<#b;"db empty batch schema"];nr:#*.db.cols b;r:. t;i:0;do[#r;at:r[i;2];n:r[i;0];ty:at@`T;v: :[n _in !b;b@n;nr#.db.attr[at;`D;.db.null ty]];.db.need[.db.typeok[ty;v];"db column type"];.db.need[nr=#v;"db column length"];r[i;1]:r[i;1],v;i+:1];.db.validate[. r]}
.db.update:{[t;i;b] .db.need[-1=4:i;"db indices"];.db.need[&/(~i<0)&i<.db.rows t;"db index"];.db.need[(#i)=#?i;"db duplicate index"];.db.need[5=4:b;"db batch"];.db.need[&/(!b) _lin !t;"db unknown column"];r:. t;n:!b;j:0;do[#n;p:(!t)?n@j;v:b@n@j;.db.need[.db.typeok[r[p;2;`T];v];"db column type"];.db.need[(#i)=#v;"db column length"];r[p;1;i]:v;j+:1];.db.validate[. r]}
.db.enum:{[domain;v] .db.need[(-4=4:domain)&-4=4:v;"db enum type"];.db.domain domain;i:.db.hfind[domain;v];.db.need[&/(v=`)|i<#domain;"db enum value"];i[&v=`]:0N;i}
.db.decode:{[domain;i] .db.need[-1=4:i;"db enum type"];.db.domain domain;j:&~i=0N;.db.need[&/(~(i@j)<0)&(i@j)<#domain;"db enum code"];r:(#i)#`;r[j]:domain@i@j;r}
.db.date:{[v] .db.need[(4:v) _in 1 -1;"db date type"];.db.need[&/,((~v<10101)&~v>99991231);"db date range"];r:_jd v;.db.need[v~_dj r;"db date value"];r}
.db.ymd:{[d] .db.need[(4:d) _in 1 -1;"db date type"];.db.need[&/,((~d<_jd 10101)&~d>_jd 99991231);"db date range"];_dj d}
.db.time:{[v] .db.need[(4:v) _in 1 -1 2 -2;"db time type"];.db.need[&/,(~v<0)&v<86400;"db time value"];0.0+v}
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
