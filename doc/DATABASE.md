# Optional in-memory database library

For the separate ANSI-style SELECT dialect, see [SQL.md](SQL.md).

Load `lib/db.k` from the Kona repository root with `\l lib/db.k`.
The library installs functions under `.db` and does not change K parsing,
primitive dispatch, native file formats or normal interpreter startup.
No database driver or external dependency is needed. This is the first
functional stage of an ordered, column-oriented relational database.

## Table representation

Tables are dictionaries of columns, with a schema dictionary on every
column entry. Ordinary K indexing retrieves a vector. `.db.cols` always
returns a general list of columns, including for a one-column table
(where ordinary `t[]` instead returns the single column value).

```k
\l lib/db.k
s:(.((`T;`int);(`K;1));.((`T;`varchar);(`N;0));.((`T;`float);(`D;0.0)))
trade:.db.make[`id`stock`amount;(1 2 3;`IBM`SAP`IBM;10.0 30.0 20.0);s]
trade@`amount
.db.rows trade
.db.schema trade
```

The amount column is `10 30 20.0`; there are three rows.
All columns must have equal length. Names are a nonempty symbol vector,
values and schemas are general lists of corresponding length; enlist a
single column or schema explicitly. `.db.new[names;schema]` creates an
empty typed table. `.db.validate[t]` checks an existing dictionary.
The original column order and row order are preserved by filtering and
mutation, except that projection follows its requested column order.

| Attribute | Meaning |
| --- | --- |
| `T` | Mandatory logical type symbol |
| `K` | Primary key membership (0 or 1, default 0); composite keys supported |
| `N` | Nullable flag (0 or 1, default 1); keys cannot be null |
| `D` | Insert default, otherwise logical type's null |
| `S` | Ascending sorted promise (0 or 1, default 0), checked on writes |
| `E` | Symbol-vector domain, required for non-null enum values |
| `U` | Optional name of shared enum domain |
| `F` | Foreign-key descriptors anchored on this column |
| `W`, `P` | Metadata retained for future formatting integration |

Unknown metadata is retained. The library enforces column types and key
uniqueness, not arbitrary dependencies between separately published
objects. Key flags can be on any columns. Key types are integer, varchar,
date, day, month and enum; float and binary keys are deliberately rejected.
All K data is still accessible directly, so use the library mutation
functions rather than unchecked assignment for consistent tables.

## Logical types

| Type | Physical column | Null |
| --- | --- | --- |
| int, date, day, month, enum | integer vector | `0N` |
| float, time, timestamp | double vector | `0n` |
| varchar | symbol vector | empty symbol |
| byte | character vector | NUL character |
| varbinary | general list of strings/characters/nil | `_n` |

`.db.date` converts valid YYYYMMDD integer atoms or vectors into days
relative to 2035-01-01. `.db.ymd` converts back; `.db.month` gives months
relative to January 2035. Day uses the same representation as date.
`.db.time` produces floating seconds in [0,86400), `.db.timestamp[days;secs]`
produces floating fractional days on the same epoch. These are explicit
Kona library conventions, not a claim of binary interoperability with
historical Kdb. Set null values directly rather than passing null dates
through the conversion functions. No automatic date text parsing yet.

## Table operations

The API is functional: operations return a new checked dictionary. A
failed mutation does not change its source table. Publish explicitly by
assignment. There is no transactional update of several independent
bindings, and no transaction log at this stage; see the functional catalog API below.

```k
trade:.db.insert[trade;`id`stock!(,4;,`SAP)]
trade:.db.update[trade;,3;.,(`amount;,50.0)]
trade:.db.delete[trade;,1]
selected:.db.where[trade;{(x@`amount)>15}]
result:.db.project[selected;`stock`amount]
```

- Insert accepts a dictionary of supplied columns, in any order. All
  supplied columns must agree in length and physical types. Missing
  columns get `D` or a typed null; missing non-null fields fail.
- Update accepts a vector of distinct row indices (zero-based) and a
  dictionary of replacement columns of matching length; no implicit
  numeric coercion. An atomic replacement is explicitly enlisted.
- Delete accepts a vector of indices. Take/select retains schema and
  validates constraints, including uniqueness and sort promises. An
  out-of-order take on a promised-sorted column may fail rather than
  silently preserving misleading metadata.
- Project strips all primary-key flags if any member of a composite key
  is omitted. `.db.select[t;names;predicate]` combines where and project.
- `.db.derive[t;name;schema;f]` adds or replaces a column using a trusted
  K monadic function `f` receiving the table. The result is checked.

## Enumerations, grouping and lookup

```k
domain:`IBM`SAP
code:.db.enum[domain;`SAP`IBM`SAP]
.db.decode[domain;code]
```

Enum domains contain distinct, nonempty symbols. Codes are zero-based
integers or `0N`; empty symbol encodes to null. The `E` attribute stores
the domain snapshot as an ordinary K vector. The domain is validated and conversion uses a hash lookup.

```k
.db.groups[trade;,`stock]
.db.agg[trade;,`stock;`amount;{+/x}]
.db.groupby[trade;,`stock;{+/x@`amount}]
```

`groups` returns row index vectors ordered by first occurrence. `agg`
passes each grouped column vector to a monadic function; `groupby`
passes each group as a table instead. Both return a pair (general list
of group-key columns; aggregation results). `agg` avoids building a
new table per group. These are native K operations, not SQL evaluation.

`.db.lookup[parent;key;values]` does a checked hash lookup of a vector of
non-null, exact integer or symbol keys into a unique parent column.
`.db.keylookup[parent;values]` looks up all declared key columns; values
is a general list of query vectors in key-column order. `.db.joincol`
selects a related parent column using an integer or symbol child column
(or a decoded enum column):

```k
stock:.db.make[`name`industry;(`IBM`SAP;`tech`software);(.((`T;`varchar);(`K;1));.,(`T;`varchar))]
.db.joincol[trade;`stock;stock;`name;`industry]
```

Missing parent keys are errors. Referential integrity is checked at lookup,
not maintained automatically across changes to independent tables. The
catalog API below maintains cross-table constraints on candidate publication.

## Indexed rows and equijoins

`.db.keyrows[t;values]` uses the declared primary key and
`.db.keylookup` to gather rows in request order, including repetitions.
`values` is a general list of physical key vectors in primary-key order.
Missing keys fail. It retains all source columns and foreign descriptors,
but clears uniqueness/sorted promises. `.db.gather[t;indices]` is the
lower-level read-only gather; repeated positions are allowed and 0N
positions produce typed nulls. It clears key, sorted and foreign
attributes and marks nullable output if necessary.

`.db.join[left;right;leftNames;rightNames;outer]` performs exact inner
(`outer=0`) or left (`outer=1`) equijoins. Key name vectors must have
equal nonzero length; enum keys are compared by decoded label. Only
integer, varchar, date, day, month and enum keys are supported. Any null
key component prevents matching. Non-key right columns must have unique
names not present in the left table. Left columns are emitted first,
followed by remaining right columns, retaining left order and each
matching right row's original order. Right missing values are typed
nulls, even for non-null source columns. Result schemas remove key,
sorted and foreign promises. The implementation groups right keys once,
hashes distinct keys, then expands matching row-index vectors and gathers
columns; no per-row dictionaries are materialized.

## Functional catalog

The catalog is an ordinary K dictionary of table dictionaries and named
symbol-vector enum domains, sharing one namespace. There are no global
database handles. Use `.db.catvalidate[c]` to validate all shapes, then all
relationships and shared-domain snapshots. `.db.catcreate[c;n;v]` requires
a new name, `.db.catput[c;n;v]` replaces or adds an entry, and
`.db.catdrop[c;n]` removes a name; each returns a validated candidate.
Foreign-key descriptors are triples (parent name; child column names;
parent key column names), stored as a list in the anchor column's F
attribute. `.db.foreign[t;parent;childnames;parentnames]` adds a descriptor
to a table; publish through the catalog API for cross-table validation.
`.db.follow[c;t;anchor;descriptor;column]` gathers the parent column,
producing typed nulls for null child keys. `.db.extdomain[c;n;labels]`
appends distinct symbols and updates the E snapshot on every dependent
column carrying U. `.db.addcol[t;n;at]` and `.db.dropcol[t;n]` perform
restricted schema changes; validate the candidate catalog before publishing.

This is autocommit-style functional validation, not a transaction manager.
Every candidate is currently checked in full, including vectorized hash
lookups on declared relationships. Do not bypass these checks with direct
catalog assignments. No cascades, incremental integrity cache, persistent
indexes, or crash durability are implemented.

## Development direction

The optional KSQL front end is now available in `lib/ksql.k` (load after
this library). See [KSQL.md](KSQL.md) for supported statements, reusable
plans, parameters, and functional catalog changes. Parsing and query
execution remain in K, calling this API and existing array primitives.
Native code can later replace proven hotspots (especially many-group
aggregation and composite-key operations) without changing table syntax.
The current implementation uses arrays and native hash/group primitives;
it does not claim optimal scaling of every operation or persistent indexes.
Native Kona IPC will be used for database RPC, without exact KDBC wire
compatibility. JDBC/ODBC integrations are to use the foreign-function
interface, not new built-in driver stacks.

Run `make test-database` for regression checks in both evaluators.

For a reproducible 1M/10M-row grouped aggregation benchmark, run
`python3 tests/database-benchmark.py ./k --rows 1000000 10000000`.
