# Optional ANSI-style SQL SELECT subset

This is a separate, read-only front end for the same column dictionaries
and explicit catalog used by [KSQL](KSQL.md). It does not change the
ordered right-to-left rules of K or KSQL. Load the libraries in order:

```k
\l lib/db.k
\l lib/ksql.k
\l lib/sql.k
t:.db.make[`id`sym`qty;(1 2 3 4;`b`a`b`a;10 20 30 40);(.((`T;`int);(`K;1));.,(`T;`varchar);.,(`T;`int))]
catalog:.ks.register[.();`trade;t]
p:.sql.parse "SELECT sym, SUM(qty) AS total FROM trade WHERE qty > ? GROUP BY sym HAVING SUM(qty) > 30 ORDER BY total DESC"
r:.sql.execute[p;catalog;,15]
r[]
```

The output is one row, sym `a and total 60.
Use `.sql.run[text;catalog;parameters]` for one-shot queries. Plans may
be reused with different parameter values; their K representation is
internal and is not a serialized ABI. Bind question marks in lexical order
and enlist a single parameter. Use scalar or general-list parameter values
compatible with the expression and row count. The catalog is explicit:
no SQL text is evaluated as K source, and no global table binding is looked
up implicitly.

## Supported grammar

- Single SELECT statement with optional trailing semicolon, FROM a
  catalog table, optional WHERE, GROUP BY, HAVING, ORDER BY; SELECT DISTINCT.
- Unquoted identifiers and keywords are folded to lowercase (catalog and
  column names must therefore be stored in lowercase to be accessible).
  Single-quoted strings preserve case and use doubled quotes for escaping.
  Numeric, string, TRUE, FALSE, NULL and bound parameter expressions.
- Expressions use descending precedence: unary plus/minus, multiplication,
  division and remainder, addition/subtraction, comparison and IS [NOT]
  NULL, NOT, AND, OR. Infix operators of equal precedence associate left
  to right. Parentheses override precedence. Division uses K floating
  division; remainder uses %. Scalar functions: ABS, SQRT and the existing
  KSQL temporal constructors DATE, DAY, MONTH, TIME and YMD.
- Explicit or implicit column and table aliases; qualified names, * and
  alias.*. Ambiguous unqualified column references are errors. Generated
  result names use the existing KSQL disambiguation convention.
- INNER JOIN (or JOIN), LEFT [OUTER] JOIN, with ON a conjunction of
  equalities between qualified columns from opposite sides. Composite keys
  and chained joins are supported. Both sides' key columns survive the
  join; keys must have compatible database types. Null keys do not match.
  Duplicate source aliases are rejected.
- GROUP BY expressions, HAVING and COUNT(*), COUNT(expr), SUM, AVG, MIN,
  MAX. An aggregate argument cannot contain another aggregate, and
  nonaggregate column references must be grouped. HAVING may reference
  aggregate expressions that are not projected.
- ORDER BY one or more output names, one-based ordinals, or expressions
  identical to projected expressions, with ASC (default) or DESC.
  Native stable grades implement multi-column order.

## Semantics and boundaries

Filtering uses three-valued logic: UNKNOWN (physical integer null) never
passes WHERE or HAVING. Comparisons, arithmetic and boolean expressions
propagate nulls; IS NULL and IS NOT NULL explicitly inspect the physical
database sentinels. SQL NULL is represented initially by integer null
and arithmetic results infer integer or float null. The K database's
physical nulls apply, including the empty symbol for varchar-like fields.
No separate SQL boolean or NULL storage type is introduced. Scalar
functions follow the existing KSQL type and temporal conversion rules.

COUNT(*) counts rows, COUNT(expr) counts nonnull values. Other supported
aggregates skip nulls and return null for an empty or all-null input.
A global aggregate over no rows yields one row; an explicitly grouped
empty result yields zero. Nonaggregated constants broadcast to the input
row count. Ordering of nulls follows native K grade; NULLS FIRST/LAST is
not implemented. Nulls in grouping and DISTINCT form a single key.
Output values use the existing database schema/type conventions; direct
source fields preserve logical type metadata without key constraints.

This is not a complete ANSI SQL implementation. SQL INSERT/UPDATE/DELETE
and DDL, subqueries, UNION/set operations, IN/BETWEEN/LIKE, quoted
identifiers, arbitrary ON conditions, USING, right/full/cross joins,
aggregate DISTINCT, windows, LIMIT/OFFSET and ordering on nonprojected
expressions are not implemented here. Use the existing ordered KSQL API
for catalog mutations and its supported query extensions (including USING
and uncorrelated subqueries). Neither dialect automatically publishes a
catalog or persists it.

All parsing and query orchestration is in K. The implementation uses
native vector predicates, grouping, aggregate operations, grade and
database join-pair/gather operations; no C SQL evaluator or new native
primitive is required. Run `make test-sql` (also included in
`make test-database`) for independent K-value and error comparisons in
both default and KONA_NO_IR=1 modes.
