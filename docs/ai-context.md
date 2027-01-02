# AI context guide

Give a model that does not know Nave the [AI guide](ai-guide.md) once, then the edit context for each unit it changes. Add the [library page](ai-libraries.md) when a task involves files, the console, time, JSON, exact numbers or encodings. The guide is about 12 KB and the library page about 14 KB. Keep both in step with language and library changes. `tests/docs.sh` checks their examples and library lists.

For an overview of a program, name only its entry file. The output has one line per unit, such as `Total(item: Item, count: Int) out Decimal`, grouped by file. Units of a directory called `std` are left out. In a program with many files, search the text or go straight to an edit context instead, because the overview grows with the program.

```sh
nave context examples/modules/main.nave
```

To work on one unit, start with its contract and dependency names.

```sh
nave context examples/collections.nave --unit Main
```

To inspect behavior, request source. Add `--deps` to include transitive unit and record dependencies and `--json` for machine-readable output.

```sh
nave context examples/collections.nave --unit Main --deps --source --json
```

JSON is an array of objects. Unit objects contain `unit`, `inputs`, `output`, `dependencies` and `line`. They may also contain `types`, the names of referenced records, and `capabilities`, the effects named in the unit's `uses` line. Record objects contain `record`, `fields` and `line`. With `--source`, objects also contain `source`. The command checks the entire file before returning context.

## Edit context

To change units, records or fields, name them after the entry file of the program.

```sh
nave context examples/std/report.nave Row
nave context examples/modules/main.nave pricing.Total Item.price
```

The output contains the unit's source and file imports, a one-line contract for each unit it calls, the record types those contracts mention and each line that calls the unit. Names appear as the unit's own file would write them, so `text.Format(template: Text, values: List[Text]) out Text` can be called exactly as shown. Comments directly above a unit or record are included, so use them to state behavior that types cannot express. A contract with `uses files` or another [capability](language.md#capabilities) belongs to a unit with effects. One without it only computes its result.

Add `--json` for machine-readable output about one unit or record. Always name the entry file of the program, because uses are found only in files it reaches. Select a unit by its name alone when one file declares it, whether or not it is private. Otherwise add the file, as in `pricing.Total` or `path/pricing.nave::Total`. Units that have the same name in up to 20 files are all shown, and those with the same source together. For more, the message lists choices. `--unit NAME --edit` is a longer way to ask for the lines of one name. Called units are shown without their source, so request their own edit context when a comment does not explain enough.

### Uses in several places

Lines that are alike in several files are shown once, with all places below them. A file without a directory is in the directory named before it. `_` stands for texts and numbers that differ.

```text
# callers
Counts: => pricing.LineTotal(line, customer) >= _ and customer.group != _
    campaigns/blackweek.nave:26 clearance.nave:26 harvest.nave:26
core/pricing.nave:19 OrderTotal: set total = total + LineTotal(line, customer)
```

By default, the output has the whole units around these lines under `used in`, also once for all that are alike, so their files need not be opened. When these units have more than 8,000 bytes for one name, or 20,000 in one command, only the lines are shown. Add `--source` to get the units anyway, or `--lines` to get only lines. A name that is not found is reported after the output for the others. When the inputs of a unit change, ask for its callers next if they need new inputs too. Several names in one command share their types and units.

### Fields

A field is named with its record, as in `Stock.minimum` or `model.Stock.minimum`. The output lists the lines that create the record and those that read this field. Fields with the same name in other records are not included, which a text search cannot tell apart.

When only one record has a field with the name, `minimum` is enough.

### Records

Select a record the same way before changing its fields.

```sh
nave context examples/modules/main.nave pricing.Item
```

The output contains the record, the types of its fields and three lists of lines. `created by` lists the lines that construct it, which must change when a field is added, removed or moved. Lines that copy a record with changes, such as `Item(item, price: 5)`, are listed too but only depend on the fields they name. `fields read by` lists the lines that read a field. `named by` lists the remaining lines that mention the type. When a record has many uses, the last two lists are replaced by the number of lines for each field. Ask for a field to see them.

### Programs with errors

Edit context works while the program has errors, so it is available in the middle of a change. It can still select any unit whose first line is valid, even when its body cannot be parsed. An `errors` section shows the errors in the selected declaration and in the lines that use it, and counts the others. `nave check` lists all of them. In a unit with an error, dependencies and field reads are found by name, so the list may include a line that reads a field with the same name from another record.

### Other programs

Uses are found only in files reachable from the entry file. If other programs in the same directories import an exported declaration's file, the output ends with their names under `also imported by`. Add `--also FILE`, once for each program, to include their lines.

```sh
nave context app/main.nave prices.Total --also tools/report.nave
```

The search covers the directory that holds all files of the program and everything below it, except hidden directories. It stops after 5,000 entries and then says that it is incomplete.

## Edits by name

`nave edit FILE` reads declarations from standard input, puts each in the place of the one with the same name, and checks the program that starts at `FILE`. The file of a declaration does not have to be known or opened.

```sh
nave edit main.nave <<'E'
import "std/math.nave" as math
unit pricing.Total
    item: Item
    count: Int
    out Int
    => math.MaxInt(item.price * count, 1)
end
unit Main
-    => Total(item, 2)
+    => Total(item, 3)
E
```

- A whole declaration replaces the old one. It stays exported, and the comment above it stays when the new text has none.
- After the first line of a declaration, `-` takes out a line, `+` puts one in, and a space keeps it. Lines are compared without the space around them. A line that stands there more than once needs the line before it. This is the form in which mistakes are shown, so a shown correction can be used as it is.
- A declaration with a new name is added after the one before it in the text, or at the end of the entry file, with a message such as `added Shipping to main.nave`. Write `unit pricing.nave::Shipping` to choose the file.
- `import` lines are added to the file of the declaration after them, unless they are there already.
- `delete Total` removes a declaration and the comment above it.
- A name in several files needs its file, as in `unit pricing.Total` or `unit shop/pricing.nave::Total`. Library files cannot be changed.
- If `FILE` does not exist, it is written with the text.

When a part of the text does not fit, the message says why and nothing is written. Otherwise the files are written, also when the program now has mistakes, and these are shown as `nave check` shows them. They can be in units that the change did not touch, such as callers after a new input. `--fix` writes the corrections that were found, and `--test` then runs the [tests](language.md#tests) that the change can affect.

Tests are changed in the same way, as `test "name"` in place of `unit Name`.

## Editing workflow

1. Retrieve the edit context of all units, records and fields that change, in one command.
2. Read the source of a used unit when its contract and comments are not enough.
3. Change units with [`nave edit`](#edits-by-name). Edit the smallest relevant unit. Preserve its contract unless the task requires a change.
4. Look at what it shows: every line with an error in the whole program, and a [correction](language.md#error-messages) where it found one. Add `--fix` to have these written, then change the lines that are left. After changes with other tools, run `nave check FILE`.
5. Run the tests with `nave test FILE`, which skips those that the change cannot affect. Write some when there are none. When a record or the meaning of a unit changes, also look at the lines listed in its context, as these may still pass the check.
6. Refresh context after editing.

Context follows imports across files, as described below. Automatic behavioral summaries remain planned. The [v0.3 benchmark](../benchmarks/README.md) measures context size and provides tasks for evaluating candidate edits.

Before writing a helper, check the [standard libraries](standard-library.md). They already cover common text, math and list work.

## Multi-file context

```sh
nave context examples/modules/main.nave --unit Main --deps --source --compact
nave context examples/modules/main.nave --unit pricing.Total --source --json
```

The compact source mode emits selected source once, with a file and line comment for each declaration. Import comments include only aliases referenced by that source. It requires `--source` and cannot be combined with `--json`. Use `--deps` to include transitive units and records.

JSON names from imported files use `relative/path.nave::Name`. Imported objects include a `module` path and file-local `line`. With source enabled, an optional `imports` map connects referenced aliases to paths relative to the entry file. To select an imported export, use `--unit alias.Name`.
