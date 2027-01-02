#!/usr/bin/env python3
"""Catalog DDL, domain evolution and whole-candidate referential checks."""
import json
from pathlib import Path
import sys
from compat import check

ROOT = Path(__file__).resolve().parents[1]
LOAD = ''.join('.' + json.dumps('\\l ' + (ROOT / 'lib' / f).as_posix()) + ';'
               for f in ('db.k', 'ksql.k'))
CASES = []


def val(label, source, expected):
    CASES.append((label, LOAD + '.' + json.dumps(source), expected))


def err(label, source, expected):
    CASES.append((label, LOAD + '@[.:;' + json.dumps(source) + ';:]',
                  '(1;' + json.dumps(expected) + ')'))


def apply(stmt, catalog='c', params='()'):
    return '.ks.apply[' + json.dumps(stmt) + ';' + catalog + ';' + params + ']'


def seq(*stmts):
    return 'c:.();' + ''.join('c:' + apply(s) + ';' for s in stmts)


def change(label, base, stmt, expected, result='!c', params='()'):
    val(label, base + 'c:' + apply(stmt, params=params) + ';' + result, expected)


def bad(label, base, stmt, expected, params='()'):
    err(label, base + apply(stmt, params=params), expected)


TABLE = seq("create table t (id int primary key, v varchar not null default 'a', qty int)")
ROWS = TABLE + 'c:' + apply('insert into t (id) values (1,2)') + ';'
PARENT = seq('create table p (id int primary key, name varchar not null)',
             "insert into p (id,name) values ((1,2),('x','y'))")
FK = PARENT + 'c:' + apply('create table q (pid int references p (id), amount int default 0)') + ';'
CHILD = FK + 'c:' + apply('insert into q (pid) values (1,2,1)') + ';'
COMPOSITE = seq('create table p (a int,b varchar,primary key (a,b))',
                "insert into p (a,b) values ((1,1,2),('x','y','x'))",
                'create table q (k int,s varchar,foreign key (k,s) references p (a,b))')
DOMAIN = seq("create domain d as ('a','b')",
             "create table t (id int primary key, code enum d default 'a')",
             "insert into t (id,code) values (1,'b')")

val('empty catalog', '.db.catvalidate[.()]', '.()')
val('typed empty table', TABLE + '(c@`t)[]', '(!0;0#`;!0)')
val('key and null flags', TABLE + 'a:.db.schema c@`t;({x@`K}\'a;{x@`N}\'a)', '(1 0 0;1 0 1)')
val('defaults on omitted columns', ROWS + '(c@`t)[]', '(1 2;`a`a;0N 0N)')
change('explicit order named insert', TABLE, "insert into t (v,id) values ('b',3)", '(,3;,`b;,0N)', '(c@`t)[]')
change('named vector parameter', TABLE, 'insert into t (id) values (?)', '3 4', '(c@`t)@`id', ',3 4')
change('default parameter', 'c:.();', 'create table t (id int default ?)', '7', '(.db.schema c@`t)[0;`D]', ',7')
val('nullable default null', seq('create table t (id int, v float default null)', 'insert into t (id) values (1)') + '(c@`t)@`v', ',0n')
change('add populated column', ROWS, 'alter table t add column x int not null default 9', '9 9', '(c@`t)@`x')
change('add nullable column', ROWS, 'alter table t add column x float', '0n 0n', '(c@`t)@`x')
change('drop column', ROWS, 'alter table t drop column qty', '`id`v', '!c@`t')
change('drop last table', ROWS, 'drop table t', '0#`', '!c')
change('drop via quoted delete', ROWS, "delete qty from 't'", '`id`v', '!c@`t')
val('create plan reuse', 'p:.ks.parse "create table t (id int default ?)";a:.ks.change[p;.();,1];b:.ks.change[p;.();,2];((.db.schema a@`t)[0;`D];(.db.schema b@`t)[0;`D])', '1 2')
bad('duplicate table', TABLE, 'create table t (id int)', 'db catalog exists')
bad('unknown type', 'c:.();', 'create table t (id potato)', 'ksql at 19: column type expected')
bad('duplicate columns', 'c:.();', 'create table t (id int,id int)', 'db duplicate column')
bad('wrong default type', 'c:.();', "create table t (id int default 'a')", 'db column type')
bad('nonnull default null', 'c:.();', 'create table t (id int not null default null)', 'db null')
bad('nonnull omitted', seq('create table t (id int,v int not null)'), 'insert into t (id) values (1)', 'db null')
bad('duplicate key append', ROWS, 'insert into t (id) values (1)', 'db duplicate key')
bad('duplicate named fields', ROWS, 'insert into t (id,id) values (3,4)', 'db duplicate column')
bad('unknown named field', ROWS, 'insert into t (missing) values (3)', 'db unknown column')
bad('named mismatched vectors', ROWS, "insert into t (id,v) values ((3,4),'b')", 'db column length')
bad('named expression not executed', ROWS, 'insert into t (id) values (2+3)', 'ksql DDL value expected')
bad('add nonnullable on rows', ROWS, 'alter table t add column x int not null', 'db null')
bad('drop primary key', ROWS, 'alter table t drop column id', 'db key column')
bad('drop key via delete', ROWS, "delete id from 't'", 'db key column')
bad('drop last column', seq('create table t (x int)'), 'alter table t drop column x', 'db columns')
bad('drop unknown table', ROWS, 'drop table missing', 'db catalog name')
bad('drop wrong kind', ROWS, 'drop domain t', 'db catalog kind')
bad('trailing comma', 'c:.();', 'create table t (id int,)', 'ksql at 23: name expected')
bad('missing parameter', 'c:.();', 'create table t (id int default ?)', 'ksql parameter count')
err('execute DDL must use change', '.ks.run["create table t (id int)";.();()]', 'ksql catalog change required')
val('catalog failure original unchanged', ROWS + 'p:.ks.parse "insert into t (id) values (1)";r:.[.ks.change;(p;c;());:];(*r;(c@`t)@`id)', '(1;1 2)')

val('child rows with references', CHILD + '(c@`q)[]', '(1 2 1;0 0 0)')
change('nullable FK', FK, 'insert into q (pid) values (?)', ',0N', '(c@`q)@`pid', ',0N')
bad('invalid child key', FK, 'insert into q (pid) values (3)', 'db foreign key')
bad('invalid positional upsert FK', FK, "'q' insert (3,1)", 'db foreign key')
bad('invalid child update', CHILD, "update pid:3 from 'q'", 'db foreign key')
bad('referenced parent delete', CHILD, "delete from 'p' where id=1", 'db foreign key')
bad('referenced parent key update', CHILD, "update id:4 from 'p' where id=1", 'db foreign key')
bad('referenced empty parent drop', FK, 'drop table p', 'db catalog name')
bad('drop referenced child column', CHILD, 'alter table q drop column pid', 'db foreign column')
bad('drop referenced child via delete', CHILD, "delete pid from 'q'", 'db foreign column')
bad('foreign parent must be key', PARENT, 'create table q (pid varchar references p (name))', 'db foreign parent key')
bad('foreign type mismatch even empty', PARENT, 'create table q (pid varchar references p (id))', 'db foreign type')
bad('foreign absent parent', 'c:.();', 'create table q (pid int references p (id))', 'db catalog name')
change('remove child then parent', CHILD + 'c:' + apply('drop table q') + ';', 'drop table p', '0#`')
val('self reference', seq('create table t (id int primary key, parent int references t (id))',
                          'insert into t (id,parent) values ((1,2),(1,1))') + '(c@`t)[]', '(1 2;1 1)')
val('valid composite FK', COMPOSITE + 'c:' + apply("insert into q (k,s) values ((1,2),('y','x'))") + ';(c@`q)[]', '(1 2;`y`x)')
bad('composite cross pair invalid', COMPOSITE, "insert into q (k,s) values (2,'y')", 'db foreign key')
bad('composite key order', 'c:.();', 'create table t (a int,b int,primary key (b,a))', 'db key column order')
change('composite nullable partial key', COMPOSITE, "insert into q (k,s) values (?, 'missing')", '(,0N;,`missing)', '(c@`q)[]', ',0N')
val('FK navigation in child order', CHILD + '.ks.run["select pid.name from q";c;()][]', '`x`y`x')
val('FK navigation where', CHILD + '.ks.run["select pid from q where pid.name=\'y\'";c;()][]', ',2')
val('FK navigation null result', FK + 'c:' + apply('insert into q (pid) values (?)', params=',2 0N 1') + ';.ks.run["select pid.name from q";c;()][]', '`y``x')
val('composite navigation', COMPOSITE + 'c:' + apply("insert into q (k,s) values ((2,1),('x','y'))") + ';.ks.run["select k.b from q";c;()][]', '`x`y')
val('full table qualifier unchanged', CHILD + '.ks.run["select p.name from q";c;()][]', '`x`y')
val('projected relationship metadata cleared', CHILD + 'u:.ks.run["select pid from q";c;()];(.db.schema u)[0;`F]', '()')

val('enum label encoded', DOMAIN + '(c@`t)@`code', ',1')
val('enum default encoded', DOMAIN + 'c:' + apply('insert into t (id) values (2)') + ';(c@`t)@`code', '1 0')
change('enum label update', DOMAIN, "update code:'a' from 't'", ',0', '(c@`t)@`code')
change('enum label positional insert', DOMAIN, "'t' insert (2,'a')", '1 0', '(c@`t)@`code')
val('domain append propagates metadata and codes stable', DOMAIN + 'old:c;c:' + apply("alter domain d add 'c'") + ';c:' + apply("insert into t (id,code) values (2,'c')") + ';(old@`d;c@`d;(c@`t)@`code;(.db.schema c@`t)[1;`E])', '(`a`b;`a`b`c;1 2;`a`b`c)')
bad('domain duplicate add', DOMAIN, "alter domain d add 'b'", 'db enum domain')
bad('domain drop restricted', DOMAIN, 'drop domain d', 'db catalog name')
bad('enum unknown label', DOMAIN, "insert into t (id,code) values (2,'z')", 'db enum value')
bad('enum invalid raw code', DOMAIN, 'insert into t (id,code) values (2,9)', 'db enum code')
bad('enum missing named domain', 'c:.();', 'create table t (v enum d)', 'db catalog name')
err('domain replacement cannot reorder existing codes', DOMAIN + '.db.catput[c;`d;`b`a]', 'db shared domain mismatch')
val('enum FK matches labels to varchar parent', seq("create domain d as ('a','b')",
                                                    'create table p (name varchar primary key)',
                                                    "insert into p (name) values ('b')",
                                                    'create table q (code enum d references p (name))',
                                                    "insert into q (code) values ('b')") + '(c@`q)@`code', ',1')
val('domain drop after dependent table', DOMAIN + 'c:' + apply('drop table t') + ';c:' + apply('drop domain d') + ';!c', '0#`')

bad('domain duplicate new labels', DOMAIN, "alter domain d add ('c','c')", 'db enum domain')
bad('create invalid domain', 'c:.();', "create domain d as ('a','a')", 'db enum domain')
bad('default invalid enum label', DOMAIN, "create table q (code enum d default 'z')", 'db enum value')
bad('invalid second FK', PARENT, 'create table q (a int references p (id),b varchar references p (id))', 'db foreign type')
MULTI = PARENT + 'c:' + apply('create table q (a int,b int,foreign key (a) references p (id),foreign key (b) references p (id))') + ';'
bad('second FK data violation', MULTI, 'insert into q (a,b) values (1,3)', 'db foreign key')
val('both FKs valid', MULTI + 'c:' + apply('insert into q (a,b) values (1,2)') + ';(c@`q)[]', '(,1;,2)')
val('empty relationship navigation', FK + '.ks.run["select pid.name from q";c;()][]', '0#`')

CHAIN = seq("create table r (id int primary key, title varchar)",
            "insert into r (id,title) values ((10,20),('red','blue'))",
            "create table p (id int primary key, rid int references r (id))",
            "insert into p (id,rid) values ((1,2),(20,10))",
            "create table q (pid int references p (id), qty int)",
            "insert into q (pid,qty) values ((2,1,2),(10,20,30))")
val('multi-hop lookup', CHAIN + '.ks.run["select pid.rid.title from q";c;()][]', '`red`blue`red')
val('multi-hop filter', CHAIN + '.ks.run["select qty from q where pid.rid.title=\'red\'";c;()][]', '10 30')
val('multi-hop group', CHAIN + '.ks.run["select sum qty by pid.rid.title from q";c;()][]', '(`blue`red;20 40)')
val('multi-hop empty filter', CHAIN + '.ks.run["select pid.rid.title from q where qty>99";c;()][]', '0#`')
val('multi-hop null intermediate', CHAIN + 'c:' + apply("insert into p (id) values (3)") + ';c:' + apply("insert into q (pid,qty) values (3,40)") + ';.ks.run["select pid.rid.title from q";c;()][]', '`red`blue`red`')
val('multi-hop null initial', CHAIN + 'c:' + apply("insert into q (qty) values (40)") + ';.ks.run["select pid.rid.title from q";c;()][]', '`red`blue`red`')
err('bad intermediate relationship', CHAIN + '.ks.run["select pid.id.title from q";c;()]', 'ksql relationship expected')
err('bad final relationship column', CHAIN + '.ks.run["select pid.rid.missing from q";c;()]', 'db unknown column')
TEMP = seq('create table t (id int primary key, d date default date[20350102], ts timestamp default timestamp[date[20350102],43200])')
val('temporal defaults', TEMP + 'c:' + apply('insert into t (id) values (1)') + ';(c@`t)[]', '(,1;,1;,1.5)')
val('temporal named insert', TEMP + 'c:' + apply('insert into t (id,d) values (1,date[20350103])') + ';(c@`t)@`d', ',2')
bad('invalid temporal default', 'c:.();', 'create table t (d date default date[20240230])', 'db date value')
bad('temporal constructor does not permit arbitrary DDL expression', TEMP, 'insert into t (id,d) values (1,date[20350101+1])', 'ksql DDL value expected')
JI = seq("create table a (k int, s varchar, v int)",
         "insert into a (k,s,v) values ((1,1,2),('x','y','x'),(10,20,30))",
         "create table b (k int, s varchar, n varchar)",
         "insert into b (k,s,n) values ((1,2,1),('x','x','x'),('red','blue','green'))")
val('composite join', JI + '.ks.run["select v,n from a join b using (k,s)";c;()][]', '(10 10 30;`red`green`blue)')
val('composite left join', JI + '.ks.run["select v,n from a left join b using (k,s)";c;()][]', '(10 10 20 30;`red`green``blue)')
val('join null keys do not match', JI + 'c:' + apply('insert into a (v) values (40)') + ';c:' + apply("insert into b (n) values ('nullkey')") + ';.ks.run["select v,n from a left join b using (k,s)";c;()][]', '(10 10 20 30 40;`red`green``blue`)')
EJOIN = seq("create domain d as ('x','y')", "create table a (s enum d, v int)", "insert into a (s,v) values (('x','y'),(1,2))",
            "create table b (s varchar, n varchar)", "insert into b (s,n) values (('y','x'),('yes','no'))")
val('join decoded enum labels', EJOIN + '.ks.run["select v,n from a join b using (s)";c;()][]', '(1 2;`no`yes)')
KEY = seq('create table t (a int,b varchar,v int,primary key (a,b))',
          "insert into t (a,b,v) values ((1,1,2),('x','y','x'),(10,20,30))")
val('key source composite', KEY + '.ks.run["select v from t[(2,\'x\')]";c;()][]', ',30')
val('key source composite batch', KEY + '.ks.run["select v from t[((2,1),(\'x\',\'y\'))]";c;()][]', '30 20')
KEYFK = seq('create table p (id int primary key,n varchar)',
            "insert into p (id,n) values ((1,2),('x','y'))",
            'create table q (id int primary key,pid int references p (id))',
            'insert into q (id,pid) values ((10,20),(1,2))')
val('indexed relationship path', KEYFK + '.ks.run["select pid.n from q[(20,10,20)]";c;()][]', '`y`x`y')
if __name__ == '__main__':
    sys.exit(bool(check(str(Path(sys.argv[1] if len(sys.argv)>1 else './k').resolve()), CASES, 'Catalog DDL')))
