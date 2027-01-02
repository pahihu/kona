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
dictionary mapping case-sensitive table names to validated `.db` tables.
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
  `table.column` references to the full named table.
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
Insert values must conform to existing columns and schema; merging
different table schemas, filling omitted fields via KSQL, and implicit
type conversion are not implemented. Direct `.db.insert` remains
available for named partial batches and defaults.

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
input catalog unchanged. There are no shared global table slots,
transaction ownership, cross-table validation or durable commits yet.
The caller must serialize publication using the normal evaluator and
must not publish candidate values from reentrant callbacks.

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

Complete the catalog/DDL milestone: table construction syntax and
CREATE/DROP/ALTER, shared enum domains and enforced relationships,
metadata, defaults and referential validation of the whole candidate.
Extend expression and query execution with temporal constructors,
varbinary literals, foreign-key paths and keyed table indexing,
subqueries, grouped updates/where-by, weighted aggregates, additional
uniform functions, and ANSI SQL syntax as a separate dialect (including
its precedence, GROUP BY/HAVING, joins and ORDER BY). Add KSQL script
loading and views, then serialized transactions and durable recovery.
Do not claim compatibility with the archived native database or KDBC
binary formats. No historical binaries or documentation are distributed.

Run `make test-ksql` or `make test-database` in the repository root.
Tests compare original compact examples and independently specified
K values in default and KONA_NO_IR=1 modes, including warm plans and
failed catalog changes. Native macOS/Windows qualification remains
external to the Linux test environment.
