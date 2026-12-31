# Token efficiency benchmark

The benchmark uses actual tiktoken encodings and records the version in the report. Run it from the repository root.

```sh
python3 -m pip install -e '.[bench]'
python3 -m benchmarks.token_efficiency --output benchmarks/token-results.json
```

The first run may download tokenizer vocabularies. The optional dependency is not needed to compile Nave programs.

## Initial results

Both o200k_base and cl100k_base gave the same counts for these source samples. JSON counts differed slightly.

| Sample | Full source | Compact full source | Selected source | Contract text | Contract JSON |
| --- | ---: | ---: | ---: | ---: | ---: |
| Order example | 145 | 108 | 113 | 43 | 85 / 81 |
| Synthetic project | 2,341 | 1,832 | 64 | 36 | 75 / 71 |

Selected source includes the requested unit and its transitive dependencies. Contract text and JSON describe those units without their implementations. They cannot replace source when a task needs behavior details.

The synthetic project has 100 independent item units, a shared multiplication unit and an entry unit. Its requested entry uses only one item. The 97.27% reduction reflects that deliberately narrow dependency graph and should not be treated as a typical project result.

Compact source removes comments, indentation and optional operator whitespace. The benchmark verifies that the compact and formatted versions generate the same C. Compact source can be harder to read and loses comments, so formatted source remains the default.

These measurements cover input tokens only. They do not establish AI comprehension, editing success, generation cost, runtime speed or superiority over other languages. Test those separately with representative tasks and multiple models.
