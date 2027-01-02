#!/usr/bin/env python3
"""KSQL parser and vector execution, against independent K expected values."""
import json
from pathlib import Path
import sys
from compat import check

ROOT = Path(__file__).resolve().parents[1]
LOAD = ''.join('.' + json.dumps('\\l ' + (ROOT / 'lib' / f).as_posix()) + ';'
               for f in ('db.k', 'ksql.k'))
BASE = ('t:.db.make[`id`sym`qty`price;(1 2 3 4;`b`a`b`a;10 20 30 40;2.0 3.0 4.0 5.0);'
        '(.((`T;`int);(`K;1));.,(`T;`varchar);.,(`T;`int);.,(`T;`float))];cat:.,(`t;t);')
CASES = []


def val(label, source, expected):
    CASES.append((label, LOAD + '.' + json.dumps(BASE + source), expected))


def query(label, statement, expected, params='()', suffix='[]'):
    val(label, '.ks.run[' + json.dumps(statement) + ';cat;' + params + ']' + suffix, expected)


def err(label, source, expected):
    CASES.append((label, LOAD + '@[.:;' + json.dumps(BASE + source) + ';:]',
                  '(1;' + json.dumps(expected) + ')'))


def bad(label, statement, expected, params='()'):
    err(label, '.ks.run[' + json.dumps(statement) + ';cat;' + params + ']', expected)


query('all columns', 'select from t', '(1 2 3 4;`b`a`b`a;10 20 30 40;2.0 3.0 4.0 5.0)')
query('two simple columns', 'select qty, price from t', '(10 20 30 40;2.0 3.0 4.0 5.0)')
query('right to left arithmetic', 'select x:2*qty+1 from t', '22 42 62 82')
query('parenthesized arithmetic', 'select x:(2*qty)+1 from t', '21 41 61 81')
query('signed constant', 'select x:-2+3 from t', ',1')
query('quotient and remainder', 'select x:qty/4, y:qty%3 from t', '(2.5 5.0 7.5 10.0;1 2 0 1)')
query('cascading where', "select qty from t where sym='b', qty=max qty", ',30')
query('noncascading and', "select qty from t where (sym='b') and qty=max qty", '!0')
query('membership', "select id from t where sym in ('a','b'), id in (1,3)", '1 3')
query('within', 'select qty from t where id within (2,3)', '20 30')
query('float exponent and decimals', 'select x:1.5e1+.5 from t', ',15.5')
query('quote escaping', "select x:'O''Brien' from t", ',`$"O\'Brien"')
query('empty string', "select x:'' from t", ',`')
query('quoted input inert', "select x:';x:99;system' from t", ',`$";x:99;system"')
query('comments and multiline', '/ comment\nselect qty # comment\nfrom t where id=2;', ',20')
query('native prefix and bracket forms', 'select x:sum[qty], y:avg qty from t', '(,100;,25.0)')
query('prefix analytics', 'select x:sums qty, y:deltas qty, z:ratios qty from t',
      '(10 30 60 100;10 10 10 10;10.0 2.0 1.5 1.33333333333333)')
query('index generator', 'select x:asc 4 from t', '!4')
query('scalar broadcast', 'select id, x:1 from t', '(1 2 3 4;1 1 1 1)')
query('distinct variable-length result', 'select distinct sym from t', '`b`a')
val('default duplicate names', 'u:.ks.run["select qty, qty, qty from t";cat;()];!u', '`qty`qty1`qty2')
val('projection retains key', 'u:.ks.run["select id, qty from t";cat;()];(. u)[0;2;`K]', '1')
val('projection drops incomplete key', 'u:.ks.run["select qty from t";cat;()];(. u)[0;2;`K]', '0')
query('typed empty selection', 'select id, price from t where id>10', '(!0;0#0.0)')
query('group order and reductions', 'select total:sum qty, n:count qty by sym from t', '(`a`b;60 40;2 2)')
query('distinct by', 'select by sym from t', '`a`b')
query('computed grouping', 'select sum qty by parity:id%2 from t', '(0 1;60 40)')
query('empty grouped result', 'select sum qty by sym from t where id>10', '(0#`;!0)')
query('group filter before aggregation', 'select sum qty by sym from t where qty>10', '(`a`b;60 30)')
query('composite groups', 'select sum qty by sym, parity:id%2 from t', '(`a`b;0 1;60 40)')
query('source parameter', 'select qty from ? where qty>?', '30 40', '(t;20)')
query('list parameter', 'select id from t where sym in ?', '2 4', ',`a`z')
query('parameter data not source', 'select id from t where sym=?', '!0', ',`$"a; x:1"')
val('parameter reuse', 'p:.ks.parse "select qty from t where id>?";u:.ks.execute[p;cat;,1];v:.ks.execute[p;cat;,3];(u[];v[])', '(20 30 40;,40)')
val('late catalog resolution', 'p:.ks.parse "select qty from t";u:.ks.execute[p;cat;()];c:.ks.register[cat;`t;.db.delete[t;,0]];v:.ks.execute[p;c;()];(u[];v[])', '(10 20 30 40;20 30 40)')
val('qualified reference', 'u:.db.take[t;0 2];cat[`u]:u;.ks.run["select id from t where id in u.id";cat;()][]', '1 3')
query('update filtered column', 'update qty:2*qty from t where id=2', '(1 2 3 4;`b`a`b`a;10 40 30 40;2.0 3.0 4.0 5.0)')
query('delete rows', 'delete from t where id=2', '(1 3 4;`b`b`a;10 30 40;2.0 4.0 5.0)')
query('delete columns', 'delete sym, price from t', '(1 2 3 4;10 20 30 40)')
query('insert scalar row', "t insert (5,'c',50,6.0)", '(1 2 3 4 5;`b`a`b`a`c;10 20 30 40 50;2.0 3.0 4.0 5.0 6.0)')
query('keyed insert replace and append', "t insert ((2,5),('c','a'),(25,50),(3.5,6.0))",
      '(1 2 3 4 5;`b`c`b`a`a;10 25 30 40 50;2.0 3.5 4.0 5.0 6.0)')
val('explicit catalog candidate', 'p:.ks.parse "update qty:2*qty from \'t\' where id=2";c:.ks.change[p;cat;()];((cat@`t)@`qty;(c@`t)@`qty)', '(10 20 30 40;10 40 30 40)')
val('failed change original stable', 'p:.ks.parse "update id:1 from \'t\' where id=2";r:.[.ks.change;(p;cat;());:];(*r;(cat@`t)@`id)', '(1;1 2 3 4)')
bad('unknown column', 'select missing from t', 'db unknown column')
bad('unknown table', 'select from other', 'ksql unknown table')
bad('missing parameters', 'select qty from t where id=?', 'ksql parameter count')
bad('excess parameters', 'select qty from t', 'ksql parameter count', ',1')
bad('predicate nonboolean', 'select from t where 2', 'ksql predicate')
bad('unknown update column', 'update new:1 from t', 'ksql update column')
bad('update key failure', 'update id:1 from t where id=2', 'db duplicate key')
bad('update duplicate columns', 'update qty:qty, qty:qty from t', 'ksql update column')
bad('quoted mutation requires change', "update qty:2*qty from 't'", 'ksql in-place mutation not yet supported')
query('grouped aggregate update', 'update sum qty by sym from t', '(1 2 3 4;`b`a`b`a;40 60 40 60;2.0 3.0 4.0 5.0)')
bad('non-aggregate grouped field', 'select qty by sym from t', 'ksql grouped scalar expected')
bad('missing where expression', 'select from t where', 'ksql at 19: expression expected')
bad('unclosed quote', "select x:'abc from t", 'ksql at 9: unterminated string')
bad('invalid exponent', 'select x:1e+ from t', 'ksql at 12: exponent digits expected')
bad('overflow number', 'select x:1e999 from t', 'ksql at 9: number out of range')
bad('reject trailing statement', 'select from t; select from t', 'ksql at 15: unexpected token')
bad('reject code character', 'select x:{1} from t', 'ksql at 9: unexpected character')

query('scalar update', 'update qty:99 from t where id=2', '(1 2 3 4;`b`a`b`a;10 99 30 40;2.0 3.0 4.0 5.0)')
query('empty computed group', 'select sum qty by parity:id%2 from t where id>10', '(!0;!0)')
val('group key metadata', 'u:.ks.run["select sum qty by sym from t";cat;()];(. u)[0;2;`K]', '1')
val('one-column insertion', 'u:.db.project[t;,`id];cat[`u]:u;.ks.run["u insert (5)";cat;()][]', '1 2 3 4 5')
bad('arithmetic error', "select qty+'a' from t", 'type')
bad('nested predicate error', "select qty from t where id in (1,qty+'a')", 'type')
bad('group expression error', "select sum qty+'a' by id from t", 'type')
bad('update expression error', "update qty:qty+'a' from t", 'type')
bad('insert expression error', "t insert (4,'a',qty+'a',5.0)", 'type')
bad('unknown nested column', 'select qty+unknown from t', 'db unknown column')

bad('incompatible result lengths', 'select qty, x:(1,2) from t', 'ksql result length')
bad('incompatible update length', 'update qty:(1,2) from t', 'ksql result length')
val('insert into empty key table', 'cat[`u]:.db.take[t;!0];.ks.run["u insert (1,\'a\',10,2.0)";cat;()][]', '(,1;,`a;,10;,2.0)')

query('grouped update scan', 'update qty:sums qty by sym from t', '(1 2 3 4;`b`a`b`a;10 20 40 60;2.0 3.0 4 5)')
query('grouped update filtered', 'update qty:sum qty by sym from t where id>1', '(1 2 3 4;`b`a`b`a;10 60 30 60;2.0 3.0 4 5)')
query('grouped update simultaneous RHS', 'update qty:sum qty, price:avg qty by sym from t', '(1 2 3 4;`b`a`b`a;40 60 40 60;20.0 30.0 20 30)')
query('grouped update empty filter', 'update qty:sum qty by sym from t where id>8', '(1 2 3 4;`b`a`b`a;10 20 30 40;2.0 3.0 4 5)')
bad('grouped update wrong vector size', 'update qty:(1,2,3) by sym from t', 'ksql result length')
bad('grouped update arithmetic failure', "update qty:qty+'a' by sym from t", 'type')
bad('grouped update key constraint', 'update id:first id by sym from t', 'db duplicate key')
query('weighted aggregates', 'select a:qty wsum price,b:qty wavg price from t', '(,400.0;,4.0)')
query('weighted bracket arguments', 'select wavg[qty,price] from t', ',4.0')
query('weighted scalar broadcast', 'select 2 wsum qty from t', ',200')
query('weighted grouped', 'select qty wavg price by sym from t', '(`a`b;4.33333333333333 3.5)')
bad('weighted type error', 'select sym wavg price from t', 'ksql numeric weights')
query('running analytics', 'select a:mins qty,b:maxs qty,c:avgs qty from t', '(10 10 10 10;10 20 30 40;10.0 15 20 25)')
query('temporal constructors', 'select a:date[20350102],b:day[20350101],c:month[date[20350201]],d:time[43200],e:timestamp[date[20350102],43200] from t', '(,1;,0;,1;,43200.0;,1.5)')
val('temporal output metadata', 'u:.ks.run["select a:date[20350102],b:timestamp[date[20350102],43200] from t";cat;()];{x@`T}\' .db.schema u', '`date`timestamp')
query('date/vector roundtrip', 'select ymd[date[?]] from t', '20240229 20350101', ',20240229 20350101')
bad('invalid date constructor', 'select date[20240230] from t', 'db date value')
bad('invalid time constructor', 'select time[86400] from t', 'db time value')
query('temporal grouped', 'select date[20350102] by sym from t', '(`a`b;1 1)')
val('grouped temporal metadata', 'u:.ks.run["select date[20350102] by sym from t";cat;()];{x@`T}\' .db.schema u', '`varchar`date')
query('where-by per-group max', 'select qty from t where qty=max qty by sym', '30 40')
query('where-by cascading predicates', 'select qty from t where id<4,qty=max qty by sym', '20 30')
query('where-by before group projection', 'select sum qty by sym from t where qty=max qty by sym', '(`a`b;40 30)')
query('where-by update', 'update qty:0 from t where qty=max qty by sym', '(1 2 3 4;`b`a`b`a;10 20 0 0;2.0 3.0 4 5)')
query('where-by delete', 'delete from t where qty=max qty by sym', '(1 2;`b`a;10 20;2.0 3.0)')
query('where-by no survivors', 'select qty from t where id>10 by sym', '!0')
query('where-by composite', 'select qty from t where qty=max qty by sym,id%3', '10 20 30 40')
bad('where-by predicate error', "select qty from t where qty+'a' by sym", 'type')
bad('where-by bad key', 'select qty from t where qty=max qty by missing', 'db unknown column')
query('weighted zero denominator', 'select 0 wavg qty from t', ',0n')
query('empty weighted sum', 'select qty wsum price from t where id>10', ',0.0')
query('empty running analytics', 'select avgs qty from t where id>10', '0#0.0')
if __name__ == '__main__':
    sys.exit(bool(check(str(Path(sys.argv[1] if len(sys.argv)>1 else './k').resolve()), CASES, 'KSQL')))
