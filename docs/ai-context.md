# AI context guide

Give a model that does not know Nave the [AI guide](ai-guide.md) once, then the edit context for each unit it changes. Add the [library page](ai-libraries.md) when a task involves files, the console, time, JSON, exact numbers or encodings. The guide is about 10 KB and the library page about 14 KB. Keep both in step with language and library changes. `tests/docs.sh` checks their examples and library lists.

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

To change one unit, request its edit context.

```sh
nave context examples/std/report.nave --unit Row --edit
```

The output contains the unit's source and file imports, a one-line contract for each unit it calls, the record types those contracts mention and each line that calls the unit. Names appear as the unit's own file would write them, so `text.Format(template: Text, values: List[Text]) out Text` can be called exactly as shown. Comments directly above a unit or record are included, so use them to state behavior that types cannot express. A contract with `uses files` or another [capability](language.md#capabilities) belongs to a unit with effects. One without it only computes its result.

Add `--json` for machine-readable output. Always name the entry file of the program, because uses are found only in files it reaches. Select a unit by its name alone when one file declares it, whether or not it is private. Otherwise add the file, as in `pricing.Total` or `path/pricing.nave::Total`. When a name is ambiguous, the message lists the choices. Called units are shown without their source, so request their own edit context when a comment does not explain enough.

### Records

Select a record the same way before changing its fields.

```sh
nave context examples/modules/main.nave --unit pricing.Item --edit
```

The output contains the record, the types of its fields and three lists of lines. `created by` lists the lines that construct it, which must change when a field is added, removed or moved. Lines that copy a record with changes, such as `Item(item, price: 5)`, are listed too but only depend on the fields they name. `fields read by` lists the lines that read a field. `named by` lists the remaining lines that mention the type.

### Programs with errors

Edit context works while the program has errors, so it is available in the middle of a change. It can still select any unit whose first line is valid, even when its body cannot be parsed. An `errors` section shows the errors in the selected declaration and in the lines that use it, and counts the others. `nave check` lists all of them. In a unit with an error, dependencies and field reads are found by name, so the list may include a line that reads a field with the same name from another record.

### Other programs

Uses are found only in files reachable from the entry file. If other programs in the same directories import an exported declaration's file, the output ends with their names under `also imported by`. Add `--also FILE`, once for each program, to include their lines.

```sh
nave context app/main.nave --unit prices.Total --edit --also tools/report.nave
```

The search covers the directory that holds all files of the program and everything below it, except hidden directories. It stops after 5,000 entries and then says that it is incomplete.

## Editing workflow

1. Retrieve the edit context of the unit or record.
2. Read the source of a used unit when its contract and comments are not enough.
3. Edit the smallest relevant unit. Preserve its contract unless the task requires a change.
4. Run `nave check FILE`. It reports the first error in each unit, so one run shows most of the places to fix.
5. Run relevant examples or tests. When a contract or record changes, update the lines listed in its context.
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
