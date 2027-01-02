#!/usr/bin/env python3
"""Separate ANSI-style SQL SELECT subset, compared with independent K values."""
import json
from pathlib import Path
import sys
from compat import check

ROOT = Path(__file__).resolve().parents[1]
LOAD = ''.join('.' + json.dumps('\\l ' + (ROOT / 'lib' / f).as_posix()) + ';'
               for f in ('db.k', 'ksql.k', 'sql.k'))
BASE = ('t:.db.make[`id`sym`qty`price;(1 2 3 4;`b`a`b`a;10 20 30 40;2.0 3.0 4.0 5.0);'
        '(.((`T;`int);(`K;1));.,(`T;`varchar);.,(`T;`int);.,(`T;`float))];cat:.,(`t;t);')
J = BASE + ('u:.db.make[`sym`name;(`a`a`z;`x`y`z);(.,(`T;`varchar);.,(`T;`varchar))];cat[`u]:u;')
N = BASE + ('u:.db.make[`id`v;(1 2 3 4;10 0N 30 0N);(.,(`T;`int);.,(`T;`int))];cat[`u]:u;')
CASES = []


def val(label, source, expected, base=BASE):
    CASES.append((label, LOAD + '.' + json.dumps(base + source), expected))


def query(label, statement, expected, params='()', base=BASE, suffix='[]'):
    val(label, '.sql.run[' + json.dumps(statement) + ';cat;' + params + ']' + suffix, expected, base)


def bad(label, statement, message, params='()', base=BASE):
    source = base + '.sql.run[' + json.dumps(statement) + ';cat;' + params + ']'
    CASES.append((label, LOAD + '@[.:;' + json.dumps(source) + ';:]', '(1;' + json.dumps(message) + ')'))


query('case insensitive keywords and names', 'SELECT ID FROM T', '1 2 3 4')
query('string literals preserve case', "select 'AbC' as name from t", '4#`AbC')
query('star', 'select * from t', '(1 2 3 4;`b`a`b`a;10 20 30 40;2.0 3 4 5)')
query('qualified star', 'select a.* from t as a', '(1 2 3 4;`b`a`b`a;10 20 30 40;2.0 3 4 5)')
query('arithmetic precedence', 'select 1+2*3 as v from t', '4#7')
query('left associative minus', 'select 9-3-2 as v from t', '4#4')
query('parentheses', 'select (1+2)*3 as v from t', '4#9')
query('division', 'select qty/4 as x from t', '2.5 5.0 7.5 10.0')
query('unary minus', 'select -qty+1 as x from t', '-9 -19 -29 -39')
query('boolean precedence', 'select id from t where id=1 or id=2 and qty>30', ',1')
query('not precedence', 'select id from t where not id=2 and qty>5', '1 3 4')
query('constant true predicate', 'select id from t where true', '1 2 3 4')
query('constant false predicate', 'select id from t where false', '!0')
query('constant projected once per row', 'select 7 from t where id>2', '7 7')
query('constant projected on empty source', 'select 7 from t where id>9', '!0')
query('parameter order', 'select ?+qty as v from t where id>?', '35 45', '(5;2)')
val('prepared plan reuse', 'p:.sql.parse "select id from t where qty>?";a:.sql.execute[p;cat;,20];b:.sql.execute[p;cat;,30];(a[];b[])', '(3 4;,4)')
val('ordered KSQL unchanged', 'a:.sql.run["select 2*qty+1 from t";cat;()];b:.ks.run["select 2*qty+1 from t";cat;()];(a[];b[])', '(21 41 61 81;22 42 62 82)')
query('group select order', 'select sum(qty) as n,sym from t group by sym order by sym', '(60 40;`a`b)')
query('computed key', 'select id%2 as k,sum(qty) from t group by id%2 order by k', '(0 1;60 40)')
query('expression of grouped column', 'select id+1 as x from t group by id order by x', '2 3 4 5')
query('global aggregate', 'select count(*),sum(qty),avg(qty),min(qty),max(qty) from t', '(,4;,100;,25.0;,10;,40)')
query('empty global aggregate', 'select count(*),sum(qty),avg(qty),min(qty) from t where id>99', '(,0;,0N;,0n;,0N)')
query('empty explicit grouping', 'select sym,sum(qty) from t where id>99 group by sym', '(0#`;!0)')
query('having', 'select sym,sum(qty) as n from t group by sym having sum(qty)>40', '(,`a;,60)')
query('having global', 'select count(*) as n from t having count(*)>10', '!0')
query('having not projected aggregate', 'select sym from t group by sym having sum(qty)>40', ',`a')
query('order alias', 'select sym,sum(qty) as n from t group by sym order by n desc', '(`a`b;60 40)')
query('order exact expression', 'select sym,sum(qty) as n from t group by sym order by sum(qty)', '(`b`a;40 60)')
query('order ordinal', 'select id,qty from t order by 2 desc', '(4 3 2 1;40 30 20 10)')
query('mixed direction order', 'select sym,id from t order by sym desc,id asc', '(`b`b`a`a;1 3 2 4)')
query('distinct', 'select distinct sym from t order by sym', '`a`b')
query('empty distinct', 'select distinct sym,id from t where id>10', '(0#`;!0)')
query('null literal', 'select null as n from t', '4#0N')
query('null comparison unknown', 'select id from t where sym=null', '!0')
query('null or true', 'select id from t where null or id=2', ',2')
query('null and false or true', 'select id from t where (null and false) or id=2', ',2')
query('not null unknown', 'select id from t where not null', '!0')
query('null arithmetic', 'select null+price from t', '4#0n')
query('is null', 'select id from u where v is null', '2 4', base=N)
query('is not null', 'select id from u where v is not null', '1 3', base=N)
query('null comparison with not', 'select id from u where not v=10', ',3', base=N)
query('null propagation', 'select v+1 from u', '11 0N 31 0N', base=N)
query('skip null aggregates', 'select count(v),count(*),sum(v),avg(v),min(v),max(v) from u', '(,2;,4;,40;,20.0;,10;,30)', base=N)
query('all null aggregates', 'select count(v),sum(v),avg(v) from u where v is null', '(,0;,0N;,0n)', base=N)
query('qualified ON inner join', 'select a.id,b.name from t a join u as b on a.sym=b.sym', '(2 2 4 4;`x`y`x`y)', base=J)
query('reverse ON equality', 'select a.id,b.name from t a join u b on b.sym=a.sym', '(2 2 4 4;`x`y`x`y)', base=J)
query('left outer join', 'select a.id,b.name from t a left outer join u b on a.sym=b.sym', '(1 2 2 3 4 4;``x`y``x`y)', base=J)
query('left join is null', 'select a.id from t a left join u b on a.sym=b.sym where b.name is null', '1 3', base=J)
query('left join count', 'select count(b.name),count(*) from t a left join u b on a.sym=b.sym', '(,4;,6)', base=J)
query('left join unknown', "select a.id from t a left join u b on a.sym=b.sym where not b.name='x'", '2 4', base=J)
query('join group having', 'select b.name,sum(a.qty) as n from t a join u b on a.sym=b.sym group by b.name having sum(a.qty)>50 order by name', '(`x`y;60 60)', base=J)
query('composite ON', 'select a.id,b.id from t a join t b on a.sym=b.sym and a.id=b.id order by 1', '(1 2 3 4;1 2 3 4)')
query('join chain', 'select a.id,b.id,c.id from t a join t b on a.id=b.id join t c on b.id=c.id', '(1 2 3 4;1 2 3 4;1 2 3 4)')
query('join qualified star sort', 'select a.* from t a order by a.id desc', '(4 3 2 1;`a`b`a`b;40 30 20 10;5.0 4 3 2)')
bad('unknown column', 'select bad from t', 'sql unknown column')
bad('unknown qualifier', 'select a.id from t', 'sql unknown qualified column')
bad('ambiguous join column', 'select sym from t a join u b on a.sym=b.sym', 'sql ambiguous column', base=J)
bad('duplicate alias', 'select a.id from t a join u a on a.sym=a.sym', 'sql duplicate source alias', base=J)
bad('join non-equality', 'select a.id from t a join u b on a.sym>b.sym', 'sql join equality expected', base=J)
bad('join mismatched type', 'select a.id from t a join u b on a.id=b.sym', 'db join key type', base=J)
bad('join unqualified key', 'select a.id from t a join u b on a.sym=sym', 'sql qualified join columns required', base=J)
bad('ungrouped column', 'select id,sum(qty) from t group by sym', 'sql ungrouped column')
bad('nested aggregate', 'select sum(sum(qty)) from t', 'sql nested aggregate')
bad('aggregate in where', 'select sum(qty) from t where sum(qty)>10', 'sql aggregate in where')
bad('aggregate in group by', 'select sum(qty) from t group by sum(qty)', 'sql aggregate in group by')
bad('non-numeric sum', 'select sum(sym) from t', 'sql numeric aggregate expected')
bad('nonprojected order field', 'select id from t order by qty', 'sql order expression must be projected')
bad('bad parameter count', 'select id from t where id=?', 'sql parameter count')
bad('nonboolean where', 'select id from t where qty', 'sql boolean expected')
bad('no arbitrary function call', 'select system(id) from t', 'sql at 7: unsupported function')

if __name__ == '__main__':
    sys.exit(bool(check(str(Path(sys.argv[1] if len(sys.argv)>1 else './k').resolve()), CASES, 'ANSI SQL')))
