# AI context guide

Start with the requested unit's contract and dependency names.

```sh
nave context examples/collections.nave --unit Main
```

To inspect behavior, request source. Add `--deps` to include transitive unit and record dependencies and `--json` for machine-readable output.

```sh
nave context examples/collections.nave --unit Main --deps --source --json
```

JSON is an array of objects. Unit objects contain `unit`, `inputs`, `output`, `dependencies` and `line`. They may also contain `types`, the names of referenced records. Record objects contain `record`, `fields` and `line`. With `--source`, objects also contain `source`. The command checks the entire file before returning context.

## Editing workflow

1. Retrieve the unit contract and relevant source.
2. Read dependency units and record definitions when their behavior or fields matter.
3. Edit the smallest relevant unit. Preserve its contract unless the task requires a change.
4. Run `nave check FILE` and inspect diagnostics.
5. Run relevant examples or tests and recheck affected callers when a contract changes.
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
