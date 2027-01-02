# Optional ordered KSQL front end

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

- `select [expressions] [by expressions] from table [where expressions]`
- `update expressions from table [where expressions]`
- `delete from table where expressions` or `delete columns from table`
- `table insert (values,...)` (one row or a column-oriented
  batch of equally sized vectors).
- Table sources are identifiers or bound table values. Quoted
  mutation targets use the explicit catalog-change API below.
- Expressions include column names, literals, parameters, parenthesized
  expressions, comma lists, aliases `name:expression`, and qualified
  `table.column` references to the full named table or a single-hop
  declared foreign-key relationship anchored on a local column.
- Binary operators: `+ - * / % = <> < > <= >= and or in within min max`.
  Quotient is floating-point, remainder uses native K modulus. All
  binary operations associate to the right, with no SQL precedence
  ladder; parentheses override this rule.
- Prefix functions: `sum avg min max count first last sums prds deltas
  ratios reverse distinct not abs sqrt asc desc`. One-argument
  bracket notation is also accepted. `asc` on an integer generates
  indices; on a vector it sorts values. Names of prefix functions in
  expression position are reserved.
- Where conditions separated by commas apply in sequence to surviving
  indices. Consequently aggregations in later conditions operate on the
  restricted rows. The ordinary `and` operator evaluates its operands
  over the same row set.
- Group keys can be computed. Groups are ordered by ascending key tuple
  and retain original row order within each group. Aggregation results
  must be scalar per group. `select by key` yields distinct ordered keys.
  Representable non-null grouped keys carry key metadata; other groups
  have ordinary columns. Empty groups produce typed empty results when
  their aggregate can be evaluated on an empty vector.
- Unaliased column names and simple monadic calls on columns use that
  column name; other expressions use x. Name collisions receive numeric
  suffixes. A scalar result broadcasts when other result columns have a
  vector length. If all results are scalars there is one row. Standalone
  variable-length vector results are allowed; incompatible result lengths
  are errors.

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
  duplicate keys. Default and named-insert values are literal/bound data,
  not arbitrary executable expressions.

Types are listed in DATABASE.md. Use bound physical values for temporal
and binary types until literal constructors are implemented. The keyword
`null` is supported for defaults; for other mutations bind the appropriate
typed K null. Query results store physical enum codes, decodable with
`.db.decode`.

A relationship path such as `customerid.name` gathers parent values
in child row order, including in WHERE and grouped expressions.
A null in any component of a composite foreign key causes that row to
skip matching (MATCH SIMPLE); navigation yields the parent's typed null.
The path is single-hop, anchored on the first child column; collision
with a catalog name or multiple relationships on the anchor is an error.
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

Extend expression and query execution with temporal constructors,
varbinary literals, multi-hop foreign-key paths and keyed table indexing,
subqueries, grouped updates/where-by, weighted aggregates, additional
uniform functions, and ANSI SQL syntax as a separate dialect (including
its precedence, GROUP BY/HAVING, joins and ORDER BY). Add KSQL script
loading and views, then serialized transactions and durable recovery.
Do not claim compatibility with the archived native database or KDBC
binary formats. No historical binaries or documentation are distributed.

Run `make test-ksql test-catalog` or `make test-database` in the repository root.
Tests compare original compact examples and independently specified
K values in default and KONA_NO_IR=1 modes, including warm plans and
failed catalog changes. Native macOS/Windows qualification remains
external to the Linux test environment.
