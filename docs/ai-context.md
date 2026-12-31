# AI context guide

Use the smallest context that answers the task. Begin with the requested unit's contract and dependency names.

```sh
nave context examples/order.nave --unit OrderTotal
```

To inspect behavior, request source. Add `--deps` when the task requires transitive dependencies and `--json` for machine-readable output.

```sh
nave context examples/order.nave --unit OrderTotal --deps --source --json
```

JSON is an array of objects. Each object contains `unit`, `inputs`, `output`, `dependencies` and `line`. With `--source`, it also contains `source`. Dependencies are direct calls; `--deps` includes the transitive closure. The command checks the entire file before returning context.

## Editing workflow

1. Retrieve the unit contract and relevant source.
2. Read dependencies when their behavior matters to the change.
3. Edit the smallest relevant unit. Preserve its contract unless the task requires a change.
4. Run `nave check FILE` and inspect diagnostics.
5. Run relevant examples or tests and recheck affected callers when a contract changes.
6. Refresh context after editing.

The current context output covers one file. It does not yet track imports across files or summarize runtime behavior. The [token benchmark](../benchmarks/README.md) measures context size and source formatting. AI editing accuracy remains unmeasured.
