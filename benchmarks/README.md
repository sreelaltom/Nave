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

## v0.3 benchmarks

Build the standalone compiler first. The token measurement uses its context output.

```sh
make
python3 -m benchmarks.v03_benchmark measure
python3 -m benchmarks.v03_benchmark evaluate benchmarks/v03/reference
```

The optional tiktoken dependency is needed for `measure`. The saved [v0.3 token results](v03/token-results.json) compare full source with contracts and source bundles. A bundle can exceed the full source for a small project because it includes metadata.

The evaluation harness reads task prompts and test cases from [tasks.json](v03/tasks.json). Copy the starter files to a candidate directory, have a model edit them, then run `evaluate DIRECTORY`. Reference solutions verify the harness and starters establish a failing baseline. One small, non-blind model-generated sample has been evaluated. See [Initial AI editing sample](#initial-ai-editing-sample).

## v0.4 quality measurements

```sh
make
python3 -m benchmarks.v04 --tokens --runtime
```

The optional token measurement requires tiktoken. The runtime comparison needs a C compiler and Linux x86-64. The benchmark creates a synthetic project with many imports and measures full-project tokens, a contract, compact selected source and JSON source. It also records local checking and build times and compares native and C execution of recursive Fibonacci.

The [recorded results](v04-results.json) are a single machine's medians. The synthetic context savings depend on the selected dependency graph. The current native backend builds quickly but runs the Fibonacci benchmark slower than optimized C. Incremental caching still parses the graph, so small projects may see little or no speedup. Measure representative applications before making performance claims.

## Runtime comparison

After `make`, run `python3 benchmarks/runtime_compare.py`. It requires Python, `cc` and `c++` on Linux x86-64. It checks the same recursive Fibonacci result for Nave native, Python, C and C++, then reports median process execution time and one build time per compiled language. C and C++ use `-O2`. See the [recorded results](runtime-compare-results.json).

This is a single small CPU workload. Process startup is included, and the Python interpreter starts for each run. Results do not establish general performance. Add representative application workloads and memory measurements before making broader comparisons.

### Standard library workloads

After `make`, run `python3 benchmarks/std_libraries.py`. It needs Python, a C compiler and Linux x86-64, and compares text building, ranges, sorting and replacement with equivalent Python programs. See the [recorded results](std-libraries-results.json). Times include process startup and come from one machine. Python's sort, sum and replace are implemented in C, while the Nave libraries are written in Nave. Context is reported in bytes, since token counts need tiktoken.

### Edit context

After `make`, run `python3 benchmarks/edit_context.py`. For each unit in the examples and standard libraries, it rebuilds a program from only the unit's edit context, with stubs in place of the units it calls, and checks that the program compiles. In the [recorded results](edit-context-results.json), all 237 units passed, including units with capabilities and external units. The median edit context was 461 bytes, compared with 6,149 bytes for the file containing the unit.

This shows that the types and contracts are complete. It does not show that an AI edits the unit correctly, and it excludes the language guide that a model needs. Most of these units are small library helpers. Sizes are in bytes because token counts need tiktoken.

### Edit context trial

One agent wrote a payroll report and a bank ledger in Nave, then made four later changes: a new record field, a changed rule, a new command and a new unit input. With the edit context of that time, two of the four changes needed other sources or broke a second program. After records, programs with errors and `--also` were supported, a fresh Claude Sonnet agent repeated the same four changes on the original programs. It used the AI guide and edit contexts and did not open a source file in any other way. All four changes were correct, and no `check` run failed.

The two runs are not a controlled comparison. The first agent had written the programs, the task wording differed, and the second run is one attempt by one model. The programs were checked by hand with additional inputs and are not stored in the repository.

### Named arguments and record copies

Copying a five-field record with one change took as long as listing all five fields, at 371 ms against 371 ms on the direct backend and 45 ms on the C backend for three million copies. These are medians of 25 interleaved runs of one small loop on one machine, including process startup. Checking a 233-line program took 4.8 ms, compared with 4.7 ms before the change.

On 3,000 random programs, the direct backend printed the values that a Python model predicted, and the C backend did so on a sample of 600. Of 6,000 randomly damaged programs, the compiler accepted the same ones as before. None of this shows that an AI makes fewer mistakes with names. That has not been measured.

### AI guide trial

One Claude Sonnet agent, which was told to use only [docs/ai-guide.md](../docs/ai-guide.md), wrote the eight programs in [guide_trial](guide_trial) without running a compiler. It saw the task descriptions but not the test cases. All eight compiled and passed on the first attempt. After `make`, run `python3 benchmarks/guide_trial.py` to grade them again, or pass a directory of new candidates. See the [recorded results](guide_trial/results.json).

The guide is now 7,126 bytes, and its [library page](../docs/ai-libraries.md) 3,905 bytes, compared with 50,481 bytes for the language reference, grammar and library reference together. The trial used a 5,073-byte version. Points the agent reported as unclear were added afterwards, and that revision has not been tried.

This is one run of one model on small, well-known problems. It covers writing new programs, not editing existing code, and has no comparison language. Byte counts are not token counts.

### Libraries with effects

One fresh Claude Sonnet agent read only the AI guide, the library page and the [task sheet](library_trial/PROMPT.md), and wrote six programs that use files, standard input, JSON, dates and exact amounts. It ran no compiler and did not see the tests. All six passed every case on both backends on the first attempt. After `make`, run `python3 benchmarks/library_trial.py` to grade them again. See the [recorded results](library_trial/results.json).

The documents were 7,020 and 3,605 bytes at the time. The agent's questions, such as which units give a result and whether names are sorted, were answered in the pages afterwards, and that revision has not been tried. This is one run of one model on small programs, with no comparison language.

`python3 benchmarks/effect_libraries.py` times three workloads against Python. These are medians of 9 interleaved runs on one machine, including process startup. Peak memory is from one run.

| Workload | Nave, direct backend | Nave, C backend | Python |
| --- | --- | --- | --- |
| Parse and write a 330 KB JSON file | 184 ms, 117 MB | 79 ms, 64 MB | 25 ms, 13 MB |
| 200,000 exact products, rounded and added | 61 ms, 43 MB | 5 ms, 5 MB | 170 ms, 12 MB |
| Read 200,000 lines | 61 ms, 20 MB | 47 ms, 11 MB | 29 ms, 10 MB |

JSON is the weak point. The parser is written in Nave, handles one character at a time and keeps every intermediate value until the program exits, so it uses several hundred bytes of memory for each byte of input. Python's JSON and file code is written in C. Python's `decimal` has no fixed range, while `std.exact` is limited to 64 bits. See the [recorded results](effect-libraries-results.json).

The libraries are compared with Python's `json`, `base64`, `datetime`, `decimal`, `fractions` and `math` in `tests/test_libraries.py`, on about 9,000 random inputs for both backends. That covers the computing units. Files, streams, the console and the clock are covered by written cases in `tests/test_capabilities.py`, and disk errors such as a full disk have not been tested.

Programs that use no runtime operation kept the same size, and checking a 3.9 ms example took as long as before. Of 6,000 randomly damaged programs, the compiler accepted the same ones as before, and 960 damaged programs with capabilities and external units caused no crash or memory error.

### Nave and Python editing comparison

[ai_comparison](ai_comparison) holds the same small shop project in Nave and in Python, with 12 editing tasks and hidden tests. Claude Sonnet and Claude Haiku each did all tasks once in three setups, without running any code. No answer used a second attempt. The reference solutions pass all tests, and the unchanged projects pass none.

| Setup | Sonnet | Haiku | Prompt for 12 tasks | Median context per task | Median answer, Sonnet / Haiku |
| --- | --- | --- | --- | --- | --- |
| Nave, edit context and AI guide | 12/12 | 12/12 | 26,959 bytes | 1,023 bytes, plus a 5,460-byte guide | 668 / 814 bytes |
| Python, equivalent edit context | 12/12 | 12/12 | 18,655 bytes | 887 bytes | 477 / 533 bytes |
| Python, whole project | 12/12 | 12/12 | 9,807 bytes | 5,676 bytes | 532 / 556 bytes |

Both models edited Nave correctly from the guide and edit contexts alone, although they have far less experience with Nave than with Python. The comparison shows no advantage for Nave. Every setup passed every task, so the tasks are too easy to separate the languages on success, and Python needed less text in both the context and the answers. Edit context made each single task smaller than the whole project in both languages, so that saving comes from the method and not from Nave itself. With 12 tasks in one prompt, sending the whole Python project once was the smallest option.

The limits are important. There is one run per model and setup, and both models come from the same family. All 12 tasks shared one prompt, so a model could learn about the project from other tasks. The project is small, and the same author wrote the language, both projects, the tasks and the Python context format. Sizes are in bytes, not tokens. Larger projects, harder tasks, compiler feedback and mistakes that the type checker catches were not tested.

After `make`, run `python3 benchmarks/ai_comparison/compare.py grade nave benchmarks/ai_comparison/runs/sonnet-nave-edit` to grade a run again. The `prompts` and `sizes` commands write the prompts and measure the contexts. See the [recorded results](ai_comparison/results.json).

### Code placement

On one AMD Ryzen 7 5800H, shifting otherwise identical native code by nine different offsets changed the median time of recursive `fib(31)` and a self-tail-call loop by about 2 ms, or 15 to 20 percent. With each unit aligned to 64 bytes, the spread fell to 0.44 ms and 0.28 ms. Alignment to 16 or 32 bytes was less consistent. These are medians of 58 interleaved runs of two small workloads on one machine, including process startup. Treat small timing differences between compiler versions with caution.

## Initial AI editing sample

The [agent candidate](v05/agent-candidate) was generated during this development session from the three v0.3 starter tasks. It passed all three cases in the [recorded evaluation](v05/agent-results.json). The agent had access to task prompts and expected outputs. This is a small, non-blind sample with no comparison language or independent model evaluation.

Reproduce the functional checks with `python3 -m benchmarks.v03_benchmark evaluate benchmarks/v05/agent-candidate`. Measure context tokens, edit success and elapsed time on larger, held-out tasks across multiple models before drawing conclusions about AI comprehension.
