#!/usr/bin/env python3
"""Optional K database library: independent expected values in both engines."""
import json
from pathlib import Path
import sys
from compat import check

ROOT = Path(__file__).resolve().parents[1]
LOAD = '.' + json.dumps('\\l ' + (ROOT / 'lib/db.k').as_posix()) + ';'
BASE = ('t:.db.make[`id`qty`price;(1 2 3;10 20 30;2.0 3.0 4.0);'
        '(.((`T;`int);(`K;1));.((`T;`int);(`D;0));.,(`T;`float))];')
COMPOSITE = ('t:.db.make[`a`b`v;(1 1 2;`x`y`x;10 20 30);'
             '(.((`T;`int);(`K;1));.((`T;`varchar);(`K;1));.,(`T;`int))];')
CASES = []

def value(name, source, expected):
    CASES.append((name, LOAD + '.' + json.dumps(source), expected))


def error(name, source, message):
    CASES.append((name, LOAD + '@[.:;' + json.dumps(source) + ';:]',
                  '(1;' + json.dumps(message) + ')'))

value('table rows and schema', BASE+'(.db.rows t;!t;t[])', '(3;`id`qty`price;(1 2 3;10 20 30;2.0 3.0 4.0))')
value('single column', 't:.db.make[,`x;,1 2;,.,(`T;`int)];(.db.rows t;.db.cols t)', '(2;,1 2)')
value('empty table', 't:.db.new[`x`y;(.,(`T;`int);.,(`T;`float))];(.db.rows t;t[])', '(0;(!0;0#0.0))')
value('bulk insert default', BASE+'u:.db.insert[t;`id`price!(4 5;6.0 7.0)];(t[];u[])', '((1 2 3;10 20 30;2.0 3.0 4.0);(1 2 3 4 5;10 20 30 0 0;2.0 3.0 4.0 6.0 7.0))')
value('bulk update immutable', BASE+'u:.db.update[t;1 2;.,(`qty;40 50)];(t@`qty;u@`qty)', '(10 20 30;10 40 50)')
value('delete', BASE+'u:.db.delete[t;,1];u[]', '(1 3;10 30;2.0 4.0)')
value('delete all', BASE+'u:.db.delete[t;!3];(.db.rows u;u[])', '(0;(!0;!0;0#0.0))')
value('where', BASE+'u:.db.where[t;{(x@`qty)>15}];u[]', '(2 3;20 30;3.0 4.0)')
value('where none', BASE+'u:.db.where[t;{(x@`qty)>100}];.db.rows u', '0')
value('projection removes key', BASE+'u:.db.project[t;,`qty];(u@`qty;(. u)[0;2;`K])', '(10 20 30;0)')
value('projection preserves key', BASE+'u:.db.project[t;`id`price];(u[];(. u)[0;2;`K])', '((1 2 3;2.0 3.0 4.0);1)')
value('select', BASE+'u:.db.select[t;,`price;{(x@`qty)>15}];u@`price', '3.0 4.0')
value('computed column', BASE+'u:.db.derive[t;`amount;.,(`T;`float);{(x@`price)*x@`qty}];u@`amount', '20.0 60.0 120.0')
value('groups', COMPOSITE+'.db.groups[t;,`a]', '(0 1;,2)')
value('group reduction', COMPOSITE+'.db.agg[t;,`a;`v;{+/x}]', '(,1 2;30 30)')
value('group custom analytic', COMPOSITE+'.db.groupby[t;,`a;{+/x@`v}]', '(,1 2;30 30)')
value('composite groups', COMPOSITE+'.db.groups[t;`a`b]', '(,0;,1;,2)')
value('composite lookup', COMPOSITE+'.db.keylookup[t;(2 1;`x`y)]', '2 1')
value('single lookup', BASE+'.db.lookup[t;`id;,2]', ',1')
value('enum roundtrip', 'd:`a`b;c:.db.enum[d;`b`a`];(c;.db.decode[d;c])', '(1 0 0N;`b`a`)')
value('enum one', '.db.enum[`a`b;,`b]', ',1')
value('empty enum', '.db.enum[`a`b;0#`]', '!0')
value('foreign join', BASE+'c:.db.make[,`fk;,3 1;,.,(`T;`int)];.db.joincol[c;`fk;t;`id;`qty]', '30 10')
value('enum foreign join', 'p:.db.make[`name`v;(`a`b;10 20);(.((`T;`varchar);(`K;1));.,(`T;`int))];c:.db.make[,`fk;,1 0;,.((`T;`enum);(`E;`a`b))];.db.joincol[c;`fk;p;`name;`v]', '20 10')
value('temporal', '(.db.ymd .db.date 20240229;.db.month .db.date 20350201;.db.time 43200;.db.timestamp[.db.date 20350102;43200])', '(20240229;1;43200.0;1.5)')
value('varbinary', 't:.db.make[,`s;,("ab";"cd");,.,(`T;`varbinary)];t@`s', '("ab";"cd")')
value('nullable default', 't:.db.new[,`s;,.,(`T;`int)];u:.db.insert[t;.,(`s;,0N)];u@`s', ',0N')
value('warm repeated calls', BASE+'f:{.db.update[x;,0;.,(`qty;,99)]};u:f t;v:f t;(u@`qty;v@`qty;t@`qty)', '(99 20 30;99 20 30;10 20 30)')
value('empty grouping', 't:.db.new[,`s;,.,(`T;`int)];.db.agg[t;,`s;`s;{+/x}]', '(,!0;())')
value('missing binary default', 't:.db.new[`s`v;(.,(`T;`int);.,(`T;`varbinary))];u:.db.insert[t;.,(`s;,1)];u@`v', ',_n')
value('empty enumeration domain', '.db.enum[0#`;0#`]', '!0')
value('composite partial projection', COMPOSITE+'u:.db.project[t;`a`v];(. u)[0;2;`K]', '0')
value('failed write retains original', BASE+'r:.[.db.insert;(t;`id`price!(,3;,1.0));:];(*r;t@`id;t@`qty)', '(1;1 2 3;10 20 30)')
error('null foreign key', BASE+'.db.lookup[t;`id;,0N]', 'db null key')
error('invalid physical time', '.db.make[,`t;,0.0 86400.0;,.,(`T;`time)]', 'db time value')
error('wrong column count', '.db.make[`a`b;,1 2;(.,(`T;`int);.,(`T;`int))]', 'db column count')
error('duplicate name', '.db.make[`a`a;(1 2;3 4);(.,(`T;`int);.,(`T;`int))]', 'db duplicate column')
error('unequal rows', '.db.make[`a`b;(1 2;3 4 5);(.,(`T;`int);.,(`T;`int))]', 'db column length')
error('null constraint', '.db.make[,`a;,1 0N;,.((`T;`int);(`N;0))]', 'db null')
error('key constraint', BASE+'.db.insert[t;`id`price!(,3;,1.0)]', 'db duplicate key')
error('composite key constraint', COMPOSITE+'.db.insert[t;`a`b`v!(,1;,`x;,99)]', 'db duplicate key')
error('wrong type', BASE+'.db.update[t;,0;.,(`qty;,3.0)]', 'db column type')
error('invalid index', BASE+'.db.delete[t;,3]', 'db index')
error('bad predicate', BASE+'.db.where[t;{1 2 0}]', 'db predicate')
error('bad enum', '.db.enum[`a`b;,`c]', 'db enum value')
error('bad enum code', '.db.make[,`s;,0 2;,.((`T;`enum);(`E;`a`b))]', 'db enum code')
error('missing foreign key', BASE+'.db.lookup[t;`id;,4]', 'db foreign key')
error('invalid date', '.db.date 20240230', 'db date value')
error('invalid time', '.db.time 86400', 'db time value')
error('invalid sorted flag', '.db.make[,`a;,2 1;,.((`T;`int);(`S;1))]', 'db sorted')

value('vector date roundtrip', '.db.ymd .db.date 20240229 20350101', '20240229 20350101')
value('vector months', '.db.month .db.date 20350101 20350201', '0 1')
value('vector time', '.db.time 0 43200 86399', '0.0 43200 86399')
error('invalid vector date', '.db.date 20240229 20240230', 'db date value')
error('invalid vector time', '.db.time 0 86400', 'db time value')
value('key rows preserve query order and repetition', BASE+'.db.keyrows[t;,3 1 3][]', '(3 1 3;30 10 30;4.0 2 4)')
value('key rows clear uniqueness', BASE+'u:.db.keyrows[t;,2 2];(.db.schema u)[0;`K]', '0')
value('composite key rows', COMPOSITE+'.db.keyrows[t;(2 1;`x`y)][]', '(2 1;`x`y;30 20)')
error('missing indexed key', BASE+'.db.keyrows[t;,99 1]', 'db foreign key')
JOIN = BASE+'r:.db.make[`rid`name;(2 2 4;`x`y`z);(.,(`T;`int);.((`T;`varchar);(`N;0)))];'
value('inner paired key names', JOIN+'.db.join[t;r;,`id;,`rid;0][]', '(2 2;20 20;3.0 3;`x`y)')
value('left join stable duplicates', JOIN+'.db.join[t;r;,`id;,`rid;1][]', '(1 2 2 3;10 20 20 30;2.0 3 3 4;``x`y`)')
value('left join nullable attributes', JOIN+'s:.db.join[t;r;,`id;,`rid;1];(.db.schema s)[3;`N]', '1')
value('join empty left typed', JOIN+'.db.join[.db.take[t;!0];r;,`id;,`rid;1][]', '(!0;!0;0#0.0;0#`)')
value('join empty right inner', JOIN+'.db.join[t;.db.take[r;!0];,`id;,`rid;0][]', '(!0;!0;0#0.0;0#`)')
value('join empty right left', JOIN+'.db.join[t;.db.take[r;!0];,`id;,`rid;1][]', '(1 2 3;10 20 30;2.0 3 4;3#`)')
error('join arity', JOIN+'.db.join[t;r;`id`qty;,`rid;0]', 'db join arity')
error('join logical type mismatch', JOIN+'.db.join[t;r;,`id;,`name;0]', 'db join key type')
error('join duplicate output column', BASE+'.db.join[t;t;,`id;,`id;0]', 'db join column collision')
if __name__ == '__main__':
    sys.exit(bool(check(str(Path(sys.argv[1] if len(sys.argv)>1 else './k').resolve()), CASES, 'Database library')))
