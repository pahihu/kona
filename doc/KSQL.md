# Optional ordered KSQL front end

For the separate ANSI-style SELECT dialect, see [SQL.md](SQL.md).

Load the two libraries in order from the repository root:

```k
\l lib/db.k
\l lib/ksql.k
t:.db.make[`id`sym`qty;(1 2 3 4;`b`a`b`a;10 20 30 40);(.((`T;`int);(`K;1));.,(`T;`varchar);.,(`T;`int))]
catalog:.ks.register[.();`trade;t]
p:.ks.parse "select total:sum qty by sym from trade where qty>?"
r:.ks.execute[p;catalog;,15]
r[]
```

The result columns are `a`b and 60 30. A catalog is an ordinary K
dictionary mapping case-sensitive names to validated `.db` tables or
named enumeration domains.
There is no implicit lookup or modification of the global K namespace.
`.ks.run[text;catalog;parameters]` combines parse and execution.
`.ks.parse` returns a reusable statement descriptor; calling
`.ks.execute` with that descriptor does not rescan the text. Parameters
are supplied in lexical question-mark order, including a table parameter
in the from phrase. Use a general list for heterogeneous values, and
enlist a single value (including a single vector or table).

```k
p:.ks.parse "select id from ? where sym in ?"
r:.ks.execute[p;catalog;(t;`a`c)]
r@`id
```

The result is 2 4. Use only plans produced by the parser; the plan
representation is an internal K data structure, not a serialized ABI.

## Implemented syntax

Keywords and function names are lowercase; identifiers are ASCII
letters/underscore followed by letters, digits or underscores. The
parser accepts a single statement, optional trailing semicolon, spaces,
tabs and newlines. Hash comments end at a newline; a slash beginning
a line (possibly following whitespace) also starts a line comment.
Single quotes denote varchar symbols; two consecutive quotes inside a
string denote one literal quote. Numeric tokens include integer,
decimal and scientific notation, with adjacent unary signs. Source
length and expression nesting are bounded. Syntax errors identify an
offset in the source; execution errors use the K/database error text.

- `select [expressions] [by expressions] from table [where expressions [by expressions]]`
- `update expressions [by expressions] from table [where expressions [by expressions]]`
- `delete from table where expressions [by expressions]` or `delete columns from table`
- `table insert (values,...)` (one row or a column-oriented
  batch of equally sized vectors).
- Table sources are identifiers or bound table values. Quoted
  mutation targets use the explicit catalog-change API below.
- Expressions include column names, literals, parameters, parenthesized
  expressions, comma lists, aliases `name:expression`, and qualified
  `table.column` references to the full named table or a declared foreign-key
  relationship anchored on a local column. Longer paths traverse declared
  relationships from the reference table.
- Binary operators: `+ - * / % = <> < > <= >= and or in within min max`.
  Quotient is floating-point, remainder uses native K modulus. All
  binary operations associate to the right, with no SQL precedence
  ladder; parentheses override this rule. Weighted reductions `wsum`
  and `wavg` are also infix operators (weights on the left).
- Prefix functions: `sum avg min max count first last sums prds deltas
  ratios reverse distinct not abs sqrt asc desc mins maxs avgs`. One-argument
  bracket notation is also accepted. `asc` on an integer generates
  indices; on a vector it sorts values. Names of prefix functions in
  expression position are reserved.
- Where conditions separated by commas apply in sequence to surviving
  indices. Consequently aggregations in later conditions operate on the
  restricted rows. The ordinary `and` operator evaluates its operands
  over the same row set. A trailing `where ... by ...` evaluates the
  cascading predicates independently within each group of the original
  reference table and restores original surviving row order.
- Group keys can be computed. Groups are ordered by ascending key tuple
  and retain original row order within each group. Aggregation results
  must be scalar per group. `select by key` yields distinct ordered keys.
  Representable non-null grouped keys carry key metadata; other groups
  have ordinary columns. Grouped updates broadcast a scalar result or
  use a vector of group length, with all RHS expressions seeing the same
  original filtered group. One final amendment preserves original row
  order and checks constraints. Empty groups produce typed empty results when
  their aggregate can be evaluated on an empty vector.
- Unaliased column names and simple monadic calls on columns use that
  column name; other expressions use x. Name collisions receive numeric
  suffixes. A scalar result broadcasts when other result columns have a
  vector length. If all results are scalars there is one row. Standalone
  variable-length vector results are allowed; incompatible result lengths
  are errors.

## Analytic and temporal functions

```sql
select sum qty by sym from trade where qty=max qty by sym
update qty:sums qty by sym from trade
select qty wavg price by sym from trade
select d:date[20350102], ts:timestamp[date[20350102],43200] from trade
```

The optional trailing WHERE BY and the pre-FROM BY are independent:
the former groups the predicate inputs, the latter groups the surviving
rows for reduction or update. Each group retains source order. Grouped
updates can use scans, e.g. `sums qty`, or reductions, e.g. `sum qty`.
Grouped DELETE is supported through trailing WHERE BY only.

`wsum` is sum of weights times values, and `wavg` divides that sum
by the sum of weights. Both accept scalar broadcasting and equal length
numeric vectors; bracket forms `wsum[w,v]` and `wavg[w,v]` are equivalent
to infix. Zero total weight produces the native K floating division
result (0n for 0/0). `mins`, `maxs`, `avgs` are cumulative minimum,
maximum and arithmetic mean. All follow native K arithmetic, including
null and overflow semantics; there is no SQL-style automatic omission
of nulls.

Bracket constructors are explicit (ordinary columns named date, time,
etc. remain accessible): `date[YYYYMMDD]`, `day[YYYYMMDD]`,
`ymd[days]`, `month[days]`, `time[seconds]`,
`timestamp[days,seconds]`. Inputs may be scalars or vectors.
The date epoch and time units are as in DATABASE.md; for month from a
calendar date use `month[date[YYYYMMDD]]`. Invalid date/time inputs fail.
The result metadata for direct constructor projections, including
grouped results, retains the logical type; arbitrary arithmetic still
infers the physical type. Use typed bound nulls rather than null inputs
to temporal constructors. Historical literal spellings are not yet
implemented.

## Keyed sources, equijoins and subqueries

Read-only table sources may be indexed by their declared primary key:

```sql
select from trade[1001]
select qty from trade[(1003,1001,1003)]
select from trade[?]
select from positions[(1001,'IBM')]
```

A single-key table accepts a scalar or vector of key values. A composite
key takes a tuple in physical primary-key column order (one scalar or
equal-length vectors per component). Use literal/bound data, including
temporal constructors; enum key labels are accepted and encoded as for
INSERT. Every requested key must exist; missing keys are errors, not null
rows. The result retains request order and duplicates but drops uniqueness
and sorted promises. Declared child relationships remain available.

The ordered front end now accepts explicit equijoins:

```sql
select qty, name from trade join security using (sym)
select sum qty by name from trade left join security using (sym)
select from positions inner join limits using (account,sym)
```

`join` and `inner join` keep matching pairs; `left join` or
`left outer join` also retain unmatched left rows. Matching is exact on
integer, varchar and integer-backed date/day/month keys; enum keys compare
decoded labels (also against varchar). A null in any key component does
not match, even another null. Many-to-many matches are emitted in left
source order, then original right source order for each left row. Right
join columns are omitted; other column names must be distinct. Unmatched
right values are typed nulls. The join result strips key, sorted and
relationship promises; right columns become nullable when unmatched.
Chains of joins are left-associative. A joined source may itself be
a parameter, indexed table or parenthesized SELECT.

This is a KSQL-style ordered source extension, not full ANSI SQL.
Use unqualified output column names; the existing `table.column`
qualifier refers to the full named catalog table, not a joined row alias.
SQL aliases, ON expressions, right/full/cross/as-of joins are deferred.
For differently named key columns, use the direct K `.db.join` API
or alias the columns in a subquery.

```sql
select id from (select id,qty from trade where qty>?)
select id from trade where id in (select id from trade where qty>?)
select id from trade where id in (select id from trade where qty>?)
                      , id in (select id from trade where qty<?)
```

Parenthesized SELECTs in FROM or expressions are uncorrelated read-only
subqueries. A FROM subquery returns a table; an expression subquery must
return one column and yields its vector (use `first` explicitly when a
scalar is needed). Nested subqueries are parsed from the original token
stream, preserving source offsets and lexical question-mark numbering.
Each subquery is evaluated once per statement in dependency order using
the same input catalog and bound arguments. No correlated references,
arbitrary K evaluation, or mutations through derived sources are allowed.
The parser limits a statement to 64 subqueries and a join chain to 63
joins. Parameters and catalog contents are resolved anew on each plan
execution.

## Candidate catalogs and mutations

An unquoted update, delete or insert returns a validated replacement
table without changing the catalog. Update replaces existing columns
only, using the original filtered reference columns for all expressions.
Keyed positional inserts replace matching rows and append new rows,
using native hash lookup. Repeated keys within a batch are rejected.
Positional insert values must conform to existing columns and schema.
Named INSERT (below) supports omitted fields and defaults. Enum mutations
accept symbol labels or physical integer codes; other implicit type
conversion is not implemented.

The historical quoted-name convention denotes mutation rather than a
query result. In Kona, publication is explicit:

```k
p:.ks.parse "update qty:2*qty from 'trade' where sym='b'"
candidate:.ks.change[p;catalog;()]
catalog:candidate
```

`.ks.change` requires a quoted named mutation target and returns an
ordinary replacement catalog. `.ks.execute` rejects that form to
prevent accidentally discarding an intended mutation. Errors leave the
input catalog unchanged. The entire candidate catalog is checked, including declared foreign keys
and shared enum domains. There are no shared global table slots,
transaction ownership or durable commits yet.
The caller must serialize publication using the normal evaluator and
must not publish candidate values from reentrant callbacks.

## Catalog DDL and named inserts

The following explicit DDL is a Kona KSQL extension. Use
`.ks.apply[text;catalog;parameters]` (parse + change), or parse once
and reuse the plan with `.ks.change`. A successful statement returns
the complete candidate catalog; the caller explicitly assigns it.

```k
c:.()
c:.ks.apply["create domain region as ('EU','US')";c;()]
c:.ks.apply["create table customer (id int primary key, name varchar not null, area enum region default 'EU')";c;()]
c:.ks.apply["insert into customer (id,name) values ((1,2),('Ada','Bob'))";c;()]
c:.ks.apply["create table sale (customerid int references customer (id), qty int default 1)";c;()]
c:.ks.apply["insert into sale (customerid) values (2,1,2)";c;()]
.ks.run["select customerid.name, qty from sale";c;()][]
```

The result contains names Bob, Ada, Bob and quantities 1 1 1.
Supported schema statements:

- `create table name (column type [not null|null] [primary key]
  [default literal|? |null] [references parent (key)], ...)`.
  Table-level `primary key (a,b)` and
  `foreign key (a,b) references parent (x,y)` are supported.
  Primary-key order must follow physical column order. Multiple foreign
  keys may share an anchor; navigation then requires an unambiguous anchor.
- `create domain name as ('a','b')` and
  `alter domain name add 'c'` (or a symbol vector via parameter/list).
  Domains are append-only and codes remain stable; dependent schemas
  receive the new domain atomically with the candidate.
- `alter table name add column column type ...` fills existing rows
  using the declared default or typed null; `alter table name drop column
  column` restricts keys and relationship columns.
- `drop table name`, `drop domain name` reject referenced objects, even
  when their dependents are empty.
- `insert into name (columns) values (...)` appends one or more rows.
  A single column accepts a scalar or vector; multiple columns take a
  tuple of equal-length vectors or scalars for one row. Missing columns
  obtain defaults. Unlike positional keyed insert, this form rejects
  duplicate keys. Default and named-insert values are literal/bound data or explicit
  temporal constructors over such data, not arbitrary executable expressions.

Types are listed in DATABASE.md. Use temporal constructors or bound physical values for temporal types,
and bound physical values for binary types. The keyword
`null` is supported for defaults; for other mutations bind the appropriate
typed K null. Query results store physical enum codes, decodable with
`.db.decode`.

A relationship path such as `customerid.name` gathers parent values
in child row order, including in WHERE and grouped expressions.
A null in any component of a composite foreign key causes that row to
skip matching (MATCH SIMPLE); navigation yields the parent's typed null.
Multi-hop paths, e.g. `customerid.regionid.name`, start on the reference
table; each relationship is anchored on the first child column. Nulls
at any hop propagate to the final typed result. A collision with a
catalog name or multiple relationships on an anchor is an error. A
single `table.column` qualifier can still refer to the full named
catalog table; a longer path must follow declared relationships.
Parent keys must be the full declared primary key; enum relationships
compare decoded labels, including against varchar keys. Parent deletion
or key alteration is RESTRICT, not CASCADE.

## Design and source review

The supplied historical documentation is used for functionality, not
copied into this repository. In particular:

- *KSQL Reference Manual*, chapters 2–3, 5–7: right-to-left expression
  evaluation, ordered tables, aliases, cascading where, select/by,
  functional update/delete and keyed insert, uniform and aggregate
  functions. The optional K front end implements this core tier.
- *Introduction to Kdb*: the sales examples demonstrate selection,
  aggregation and qualification across tables. The archive's sales
  script and CSV files are useful future import and foreign-key tests.
- The suppliers/parts, trade, portfolio, timeseries and TPC-D examples
  emphasize enumerations, foreign-key navigation, time functions,
  grouped updates and analytic scans. The parameter example specifically
  motivates list and table parameter support.
- *Kdb for DBAs*, *Kdb Programming Guide*, and the accompanying
  contention, ACID, data locality and I/O notes favor column-oriented
  processing, serialized writes and logged recovery. Keep the existing
  AGENTS.md transaction model; do not build row locks or MVCC.
- The tick reference and partitioned Northwind sample describe later
  real-time subscription and historical partition stages; they are not
  prerequisites for the KSQL parser or basic in-memory catalog.

There is no C SQL parser or query engine. The parser lowers input to
structured K expression descriptors (fixed operation tags; bound
objects), and the evaluator dispatches them to existing K functions and
vector primitives. Input strings are **never** evaluated as K code.
Column resolution and qualification are explicit; no arbitrary K calls,
system commands or FFI callbacks are exposed. The library uses interned
symbols, so provide service-level limits before exposing it to untrusted
network clients. Arithmetic and null behavior inherit Kona primitives
and existing `.db` types except for explicitly adapted operations.

## Next stages

Extend expression and query execution with historical temporal and
varbinary literal spellings, correlated subqueries, additional join forms,
additional uniform functions, and ANSI SQL syntax as a separate dialect (including
its precedence, GROUP BY/HAVING, joins and ORDER BY). Add KSQL script
loading and views, then serialized transactions and durable recovery.
Do not claim compatibility with the archived native database or KDBC
binary formats. No historical binaries or documentation are distributed.

Run `make test-ksql test-catalog` or `make test-database` in the repository root.
Tests compare original compact examples and independently specified
K values in default and KONA_NO_IR=1 modes, including warm plans and
failed catalog changes. Native macOS/Windows qualification remains
external to the Linux test environment.
