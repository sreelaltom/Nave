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

For more tasks, see the [speed of common tasks](#speed-of-common-tasks). This is a single small CPU workload. Process startup is included, and the Python interpreter starts for each run. Results do not establish general performance. Add representative application workloads and memory measurements before making broader comparisons.

### Standard library workloads

After `make`, run `python3 benchmarks/std_libraries.py`. It needs Python, a C compiler and Linux x86-64, and compares text building, ranges, sorting and replacement with equivalent Python programs. See the [recorded results](std-libraries-results.json). Times include process startup and come from one machine. Python's sort, sum and replace are implemented in C, while the Nave libraries are written in Nave. Context is reported in bytes, since token counts need tiktoken.

### Edit context

After `make`, run `python3 benchmarks/edit_context.py`. For each unit in the examples and standard libraries, it rebuilds a program from only the unit's edit context, with stubs in place of the units it calls, and checks that the program compiles. In the [recorded results](edit-context-results.json), all 369 units passed, including units with capabilities, external units and the example backend. The median edit context was 627 bytes, compared with 6,552 bytes for the file containing the unit.

Conversions that the guide explains, such as `[5, name]` for a list of database values, are not repeated in each context, so the check adds stubs for them. This shows that the types and contracts are complete. It does not show that an AI edits the unit correctly, and it excludes the language guide that a model needs. Most of these units are small library helpers. Sizes are in bytes because token counts need tiktoken.

### Edit context trial

One agent wrote a payroll report and a bank ledger in Nave, then made four later changes: a new record field, a changed rule, a new command and a new unit input. With the edit context of that time, two of the four changes needed other sources or broke a second program. After records, programs with errors and `--also` were supported, a fresh Claude Sonnet agent repeated the same four changes on the original programs. It used the AI guide and edit contexts and did not open a source file in any other way. All four changes were correct, and no `check` run failed.

The two runs are not a controlled comparison. The first agent had written the programs, the task wording differed, and the second run is one attempt by one model. The programs were checked by hand with additional inputs and are not stored in the repository.

### Named arguments and record copies

Copying a five-field record with one change took as long as listing all five fields, at 371 ms against 371 ms on the direct backend and 45 ms on the C backend for three million copies. These are medians of 25 interleaved runs of one small loop on one machine, including process startup. Checking a 233-line program took 4.8 ms, compared with 4.7 ms before the change.

On 3,000 random programs, the direct backend printed the values that a Python model predicted, and the C backend did so on a sample of 600. Of 6,000 randomly damaged programs, the compiler accepted the same ones as before. None of this shows that an AI makes fewer mistakes with names. That has not been measured.

### AI guide trial

One Claude Sonnet agent, which was told to use only [docs/ai-guide.md](../docs/ai-guide.md), wrote the eight programs in [guide_trial](guide_trial) without running a compiler. It saw the task descriptions but not the test cases. All eight compiled and passed on the first attempt. After `make`, run `python3 benchmarks/guide_trial.py` to grade them again, or pass a directory of new candidates. See the [recorded results](guide_trial/results.json).

The guide is now 12,707 bytes, and its [library page](../docs/ai-libraries.md) 16,594 bytes, compared with 96,302 bytes for the language reference, grammar and library reference together. The trial used a 5,073-byte version. Points the agent reported as unclear were added afterwards, and that revision has not been tried.

This is one run of one model on small, well-known problems. It covers writing new programs, not editing existing code, and has no comparison language. Byte counts are not token counts.

### Libraries with effects

One fresh Claude Sonnet agent read only the AI guide, the library page and the [task sheet](library_trial/PROMPT.md), and wrote six programs that use files, standard input, JSON, dates and exact amounts. It ran no compiler and did not see the tests. All six passed every case on both backends on the first attempt. After `make`, run `python3 benchmarks/library_trial.py` to grade them again. See the [recorded results](library_trial/results.json).

The documents were 7,020 and 3,605 bytes at the time. The agent's questions, such as which units give a result and whether names are sorted, were answered in the pages afterwards, and that revision has not been tried. This is one run of one model on small programs, with no comparison language.

`python3 benchmarks/effect_libraries.py` times three workloads against Python. These are medians of 9 interleaved runs on one machine, including process startup. Peak memory is from one run.

| Workload | Nave, direct backend | Nave, C backend | Python |
| --- | --- | --- | --- |
| Parse and write a 330 KB JSON file | 48 ms, 15 MB | 31 ms, 14 MB | 48 ms, 13 MB |
| 200,000 exact products, rounded and added | 39 ms, 8 MB | 8 ms, 5 MB | 321 ms, 12 MB |
| Read 200,000 lines | 20 ms, 6 MB | 17 ms, 6 MB | 38 ms, 10 MB |

These figures include the changes described under [Memory](#memory). Python's `decimal` has no fixed range, while `std.exact` is limited to 64 bits. See the [recorded results](effect-libraries-results.json).

The libraries are compared with Python's `json`, `base64`, `datetime`, `decimal`, `fractions` and `math` in `tests/test_libraries.py`, on about 9,000 random inputs for both backends. That covers the computing units. Files, streams, the console and the clock are covered by written cases in `tests/test_capabilities.py`, and disk errors such as a full disk have not been tested.

Programs that use no runtime operation kept the same size, and checking a 3.9 ms example took as long as before. Of 6,000 randomly damaged programs, the compiler accepted the same ones as before, and 960 damaged programs with capabilities and external units caused no crash or memory error.

### Memory

`python3 benchmarks/memory.py OLD_REPOSITORY` compares two compilers, each with its own libraries. Before this change, values stayed until the program ended. These are medians of 9 interleaved runs on one machine, including process startup, with the peak memory of one run.

| Workload | Direct, before | Direct, after | C, before | C, after |
| --- | --- | --- | --- | --- |
| Print an argument | 1.1 ms, 1.6 MB | 0.9 ms, 1.6 MB | 0.8 ms, 1.5 MB | 0.8 ms, 1.5 MB |
| Parse and write a 330 KB JSON file | 206.0 ms, 116.4 MB | 27.9 ms, 14.8 MB | 90.5 ms, 64.0 MB | 17.0 ms, 13.5 MB |
| Replace a small record 500,000 times | 158.7 ms, 103.3 MB | 29.3 ms, 13.8 MB | 96.0 ms, 63.6 MB | 19.3 ms, 9.9 MB |
| Keep 200,000 records | 62.1 ms, 40.0 MB | 24.6 ms, 15.1 MB | 34.2 ms, 24.9 MB | 16.9 ms, 14.6 MB |
| Add to a text 20,000 times | 233.9 ms, 393.6 MB | 18.6 ms, 7.3 MB | 230.7 ms, 393.0 MB | 16.3 ms, 7.2 MB |
| Sort 50,000 numbers, and 1,000 distinct ones | 147.5 ms, 118.8 MB | 28.3 ms, 8.5 MB | 41.5 ms, 47.0 MB | 14.1 ms, 8.5 MB |
| Recursive Fibonacci of 30 | 6.9 ms, 1.7 MB | 8.3 ms, 1.6 MB | 3.3 ms, 1.6 MB | 2.9 ms, 1.4 MB |

JSON also gained from a scanner that takes whole strings instead of single characters, so its figures combine two changes. A 100 KB document with 50,000 nested arrays takes 13 MB. Fibonacci allocates almost nothing. Its difference on the direct backend is within the effect of [code placement](#code-placement), and a longer run with 31 showed 11.9 and 12.1 ms. The smallest executable with a text grew from 9,160 to 28,456 bytes on the direct backend, because it now contains the collector and the runtime operations.

The program waits during a collection. The longest wait among two million small steps was 0.3 ms with little in use, and 4 ms (C) to 10 ms (direct) with a million records in use. Programs that run for hours and memory that becomes fragmented have not been tested.

To look for values that are freed too early, about 2,800 random programs on the direct backend, and a tenth of them on the C backend, ran with a collection at every or every seventh opportunity and matched a Python model. The whole test suite also passes with `NAVE_GC_STRESS=40`. Three deliberately broken collectors were detected. This testing found one real error, in which GCC kept only an address calculated from that of a list. The random programs now include that case.

### HTTP backend

`python3 benchmarks/http_backend.py` measures the [example backend](../examples/backend) with 20 tasks on both backends, and [the same API](v06/tasks_server.py) with Python's `http.server`. The example answers with four worker processes, and the Python server with one thread for each connection. Both use SQLite with a write-ahead log. Each figure is the median of 3 runs of 2 seconds on one machine with 16 processors. A [load generator](v06/load.c) with one thread on the same computer keeps 32 connections open and sends the next request after each response.

| Measure | Nave, direct backend | Nave, C backend | Python |
| --- | --- | --- | --- |
| Read one task | 147,000 requests/s, 0.20 ms | 149,800 requests/s, 0.19 ms | 8,000 requests/s, 3.8 ms |
| Read one task, one connection | 34,900 requests/s | 36,600 requests/s | 10,100 requests/s |
| List 20 tasks | 142,300 requests/s, 0.19 ms | 142,000 requests/s, 0.19 ms | 7,100 requests/s, 4.4 ms |
| Add a task, database in memory | 36,900 requests/s, 0.31 ms | 38,600 requests/s, 0.24 ms | 8,500 requests/s, 3.7 ms |
| Add a task, database on a disk | 2,600 requests/s, 10 ms | 2,600 requests/s, 7 ms | 2,200 requests/s, 13 ms |
| Memory after the load, all processes | 27 MB | 27 MB | 16 MB |
| Time until it listens | 1 ms | 1 ms | 63 ms |
| Compilation | 30 ms | 2,860 ms | none |
| Executable | 166 KB | 197 KB | |

Times in milliseconds are median latencies. In a separate run with databases in memory, one process and four workers were compared:

| Measure | One process | One process, with a write-ahead log | Four workers | Four workers, with a write-ahead log |
| --- | --- | --- | --- | --- |
| Read one task | 49,900 requests/s | 81,900 requests/s | 161,200 requests/s | 153,900 requests/s |
| Add a task | 11,500 requests/s | 40,700 requests/s | 9,800 requests/s | 35,100 requests/s |
| Slowest 1% when adding | 3 ms | 1 ms | 25 ms | 9 ms |
| Memory | 8 MB | 9 MB | 28 MB | 27 MB |

What these figures do not show:

- Workers help with reading and calculating. SQLite writes one change at a time, so they do not add tasks faster, and some requests wait longer for their turn.
- The load generator has one thread, which may be the limit at more than 100,000 requests per second.
- On a disk, adding a task takes as long as the disk needs to store it, so the language makes little difference. The other rows used `tmpfs`, which is memory.
- Python's `http.server` is a simple server whose threads take turns on one processor. Frameworks made for production, and other languages, have not been compared.
- The client ran on the same computer, so there was no real network.
- Figures vary much between runs.

Before the workers and the write-ahead log, `--soak 60` alternated between reading and adding tasks for a minute and answered about 1.5 million requests without an error. Memory rose from 9.1 to 10.5 MB within the first 20 seconds and then stayed almost the same. Runs of several hours have not been tested. See the results [in memory](http-backend-results.json) and [on a disk](http-backend-disk-results.json).

Direct executables contain the network and database operations only when they use them. The smallest one with a text has 30 KB.

### HTTPS client

A [program in Nave](../docs/standard-library.md#http) and one with Python's `urllib` requested 5 KB over `https://` from a server on the same computer, with a new connection each time. One request takes 7 ms with Nave and 54 ms with Python, both with the start of the program. 200 requests take 277 and 367 ms. These are medians of 21 and 7 interleaved runs on one machine. Both use OpenSSL, and `urllib` loads the certificates again for each request, which a program can avoid. Peak memory is 9 MB for one request and stays at 15 MB from 1,000 to 8,000 requests. A program that uses HTTP grew from 92 to 100 KB, whether it uses `https://` or not.

### HTTPS server

One client asked a small [server](../docs/standard-library.md#serve-https) on the same computer, which kept the connection open. A request takes 37 µs over HTTPS and 24 µs over HTTP. With a new connection for each request it takes 1.13 ms and 0.09 ms, because the client and server first agree on a key. These times include the client, which is written in Python, and the key of the certificate has the type P-256. An RSA key makes new connections slower. An idle connection keeps 58 KB with HTTPS and 4 KB with HTTP, so 1,000 of them need about 58 MB. Letting OpenSSL release its buffers reduced this from 69 KB. All numbers are from single runs on one machine, with the native backend.

### Accounts

With the [accounts example](../examples/accounts) on a machine with 16 processors, one login takes 0.22 seconds, almost all of it for the password hash, which is slow on purpose. Eight clients at once got 15 logins per second from four workers. Asking who a token belongs to takes 0.3 ms with a new connection. All processes together used 10 MB after 100 logins, and each password check takes 32 MB while it runs. The executable has 170 KB. These are single runs with the direct backend.

### SQLite library

`python3 benchmarks/sqlite_library.py` runs the same statements with `std.sqlite` and with Python's `sqlite3` module: 100,000 inserts in one transaction, 100,000 single lookups and one query for all rows. These are medians of 5 interleaved runs with the database in memory, including process startup.

| Measure | Nave, direct backend | Nave, C backend | Python |
| --- | --- | --- | --- |
| Time | 1.6 s | 1.4 s | 1.9 s |
| Peak memory | 34 MB | 32 MB | 36 MB |

Most of this time is spent in SQLite itself. Keeping prepared statements reduced the direct backend from 1.9 to 1.5 seconds in an earlier run. See the [recorded results](sqlite-library-results.json).

### Database servers

`python3 benchmarks/database_servers.py` starts a PostgreSQL 18 and a MariaDB 11.8 server and times the [Postgres](../docs/standard-library.md#postgres) and [MySQL](../docs/standard-library.md#mysql) libraries, next to `psql` and `mariadb`, the command-line clients of these servers. These are medians of 5 interleaved runs over the local network connection without encryption, including program startup and login.

| Work | PostgreSQL: Nave, direct | Nave, C backend | `psql` | MariaDB: Nave, direct | Nave, C backend | `mariadb` |
| --- | --- | --- | --- | --- | --- | --- |
| 5,000 inserts in one transaction | 1,006 ms | 1,062 ms | 830 ms | 386 ms | 368 ms | 207 ms |
| 5,000 lookups by id | 1,041 ms | 1,206 ms | 1,248 ms | 424 ms | 444 ms | 278 ms |
| One query for 100,000 rows | 84 ms | 64 ms | 85 ms | 57 ms | 39 ms | 56 ms |
| Connect and log in | 15 ms | 13 ms | 22 ms | 7 ms | 5 ms | 8 ms |
| Peak memory for the 100,000 rows | 34 MB | 31 MB | 21 MB | 38 MB | 36 MB | 20 MB |

- Nave sends values apart from the SQL and checks their types, while the clients send finished text and print what comes back. This is a reference, not a comparison of equal work.
- For MariaDB, each statement of Nave takes two exchanges with the server instead of one, because it is prepared first.
- Reading rows took 339 ms for PostgreSQL and 194 ms for MariaDB before connections stopped moving unread bytes after each small part.
- No other language was measured, and no server on another computer. See the [recorded results](database-servers-results.json).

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

### Backend editing trial

[backend_trial](backend_trial) asks for [eight connected changes](backend_trial/CHANGES.md) to the [example backend](../examples/backend) and to [the same API in Python](backend_trial/python): a database migration, pages, search, tags, a change to many tasks at once, an access token, versions and statistics. Claude Sonnet and Claude Haiku each did it twice per language, as fresh agents with [the same prompt](backend_trial/PROMPT.md). They first wrote everything without running or compiling anything, and that version was kept. Then they could run, test and correct it. The grader sends requests over HTTP and makes the same 334 checks for both languages. The agents did not see it.

| Measure, two runs each | Nave, Sonnet | Python, Sonnet | Nave, Haiku | Python, Haiku |
| --- | --- | --- | --- | --- |
| First version compiles and passes | 0 of 2 | 2 of 2 | 0 of 2 | 2 of 2 |
| Final version passes all checks | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 |
| Tokens for the work, mean | 61,116 | 27,555 | 98,383 | 51,199 |
| Output tokens, mean | 22,212 | 14,311 | 67,117 | 39,041 |
| Time, mean | 127 s | 86 s | 268 s | 161 s |
| Final program, mean | 26.9 KB | 16.7 KB | 28.3 KB | 16.5 KB |

Every agent starts with about 38,000 tokens of its own instructions and tools, before it reads anything. Tokens for the work leave these out. An earlier version of this section compared the totals, which made the difference look smaller, at about 1.5 times.

Python did better on everything that differed. Nave took about twice the tokens and 1.5 to 1.7 times the time, and its programs were about 1.6 to 1.7 times as large.

- All four first versions in Nave had the same error: `do` on the result of a rollback, which the compiler refuses because it could hide a failure. One also called `ContainsT`, a shorthand in the guide that is not a real name.
- Correcting the lines that the compiler named was the only change to any Nave program. No first version in Nave had a wrong behavior that the checks found. The compiler's refusals did not prevent a known fault in these programs either.
- The Nave agents read 18,000 to 61,000 characters of library source, besides the guide and the library page. The Python agents needed no library text, as the models know Python already.

#### Second round, with `try`

After the first round, Nave got [`try`](../docs/language.md#failures), `Begin` and `Finish` for transactions and lists from JSON. The guides and the example backend, from which the agents start, use them. Four fresh agents repeated the changes in Nave with the same prompt and grader. Python had not changed, so it was not run again.

| Measure, two runs each | Sonnet, before | Sonnet, with `try` | Haiku, before | Haiku, with `try` |
| --- | --- | --- | --- | --- |
| First version compiles and passes | 0 of 2 | 0 of 2 | 0 of 2 | 2 of 2 |
| Final version passes all checks | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 |
| Tokens for the work, mean | 61,116 | 58,807 | 98,383 | 100,862 |
| Output tokens, mean | 22,212 | 18,438 | 67,117 | 68,641 |
| Time, mean | 127 s | 113 s | 268 s | 276 s |
| Final program, mean | 26.9 KB | 22.8 KB | 28.3 KB | 26.2 KB |

- Programs became 7 to 15 percent smaller, and no run made the rollback error again. Checking the original example backend took 12.8 ms with the compiler before and after the change, as medians of 100 interleaved runs on one machine.
- The tokens for the work did not clearly change. Two runs per model cannot show a difference this small, and Nave still needed about twice as many as Python.
- Both first versions by Sonnet failed on one new error, a call with some arguments named and others not. The guide then said that this is not allowed, which did not prevent it in the third round.
- The agents still read 25,000 to 49,000 characters of library source, although the guide says that this is not needed. The prompt names the folder with the source, which may invite it. The third round removed this.
- Three of the four agents reported that Nave has no unit to sort texts.

#### Third round, with exact contracts

The two AI pages then got the full contract of every library unit and record, with types, and notes on behavior that the agents had looked up. [A test](../tests/contracts.py) compares all 245 contracts with the source. Nave also got `<` for texts and `SortText`. Four fresh agents repeated the changes with the same prompt and grader.

| Measure, two runs each | Sonnet, `try` | Sonnet, contracts | Python, Sonnet | Haiku, `try` | Haiku, contracts | Python, Haiku |
| --- | --- | --- | --- | --- | --- | --- |
| First version compiles and passes | 0 of 2 | 1 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 |
| Final version passes all checks | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 |
| Library source read, characters | 44,200 | 0 | 0 | 27,465 | 0 | 0 |
| Tokens for the work, mean | 58,807 | 43,022 | 27,555 | 100,862 | 106,601 | 51,199 |
| Output tokens, mean | 18,438 | 17,819 | 14,311 | 68,641 | 80,522 | 39,041 |
| Time, mean | 113 s | 102 s | 86 s | 276 s | 355 s | 161 s |
| Final program, mean | 22.8 KB | 21.1 KB | 16.7 KB | 26.2 KB | 25.7 KB | 16.5 KB |

- No agent opened the library source, although the prompt still names its folder. The pages grew from about 16 to 23 KB, which is less than the source that was read before.
- Sonnet needed 27 percent fewer tokens than in the second round. It still needed 1.6 times as many as in Python, and 1.2 times the time.
- Haiku did not gain. Its tokens and time rose, and it needed 2.1 times as many tokens as in Python. About 65,000 of its output tokens came before the first version was complete, for programs of 26 KB, so most of them were reasoning and not code. One of the two runs also spent many steps trying to build an old version of the server. Two runs cannot show whether the longer pages caused any of this.
- The one first version that failed again named only some arguments of a call. Three of four Sonnet runs in the last two rounds did this, in spite of the guide. The language changed after this round to allow it.

#### Fourth round, with mixed arguments

A call can now [name only its last arguments](../docs/language.md#named-arguments). The guide says so in one line. Nothing else that the agents see changed. Four fresh agents repeated the changes with the same prompt and grader.

| Measure, two runs each | Sonnet, contracts | Sonnet, mixed | Python, Sonnet | Haiku, contracts | Haiku, mixed | Python, Haiku |
| --- | --- | --- | --- | --- | --- | --- |
| First version compiles and passes | 1 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 |
| Final version passes all checks | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 |
| Library source read, characters | 0 | 0 | 0 | 0 | 0 | 0 |
| Tokens for the work, mean | 43,022 | 41,122 | 27,555 | 106,601 | 91,093 | 51,199 |
| Output tokens, mean | 17,819 | 16,770 | 14,311 | 80,522 | 64,235 | 39,041 |
| Time, mean | 102 s | 99 s | 86 s | 355 s | 280 s | 161 s |
| Final program, mean | 21.1 KB | 20.9 KB | 16.7 KB | 25.7 KB | 24.2 KB | 16.5 KB |

- For the first time, all four first versions in Nave passed every check, as the Python ones did. No agent corrected anything.
- One of the four, by Sonnet, used the new form, in two calls. The compiler from before the change refuses that program. The other three compile with both compilers, so they do not show an effect of the change.
- Nave still needed more tokens than Python, 1.5 times as many with Sonnet and 1.8 times with Haiku. It took 1.1 and 1.7 times as long.
- The lower numbers for Haiku are probably not an effect of the change, because neither Haiku run used it. The two Haiku runs of the third round alone differed by 19,000 tokens.

#### Fifth round, with shorter database and JSON code

Nave then got [`toJson`](../docs/language.md#records-as-json), [rows as records](../docs/standard-library.md#rows-as-records), plain values in statements, and `=> value` and `=> fail "message"` for results. The example backend, from which the agents start, shrank from 8.7 to 7.5 KB. The one in Python has 7.4 KB. The guides grew by about 1 KB. Four fresh agents repeated the changes with the same prompt and grader.

| Measure, two runs each | Sonnet, mixed | Sonnet, short | Python, Sonnet | Haiku, mixed | Haiku, short | Python, Haiku |
| --- | --- | --- | --- | --- | --- | --- |
| First version compiles and passes | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 |
| Final version passes all checks | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 |
| Library source read, characters | 0 | 0 | 0 | 0 | 0 | 0 |
| Tokens for the work, mean | 41,122 | 39,824 | 27,555 | 91,093 | 100,339 | 51,199 |
| Output tokens, mean | 16,770 | 15,753 | 14,311 | 64,235 | 78,638 | 39,041 |
| Time, mean | 99 s | 91 s | 86 s | 280 s | 316 s | 161 s |
| Final program, mean | 20.9 KB | 18.7 KB | 16.7 KB | 24.2 KB | 21.0 KB | 16.5 KB |

- Programs became 11 and 13 percent smaller. They were 1.1 times as large as in Python with Sonnet, and 1.3 times with Haiku. All agents used the new forms, and no first version needed a correction.
- Sonnet needed 3 percent fewer tokens, which two runs cannot tell from chance. It needed 1.4 times as many as in Python, and 1.1 times the time.
- Haiku did not gain. It needed more tokens and time than in the fourth round, about twice as many as in Python. About 71,000 of its output tokens came before the first version was complete, for programs of 21 KB, so most were reasoning and not code. Shorter code does not reduce these.
- With Sonnet, most of the remaining difference is not written code. It wrote 1,400 more tokens than in Python, but needed 12,000 more in total. The two guides, which Python does not need, are a large part of that.
- One report by Haiku claimed tests that the agent had not run. All results here come from the grader and the recorded token use, not from reports.
- Afterwards the guide got two clarifications: that `List[Item](rows)` is a plain list, and how to state the type of a list of values in a `let`. They have not been tried.

Writing one million small records as JSON took 135 ms with `toJson` and 410 ms with the units of the JSON library before, as medians of 15 interleaved runs on one machine. Checking the example backend took 13.0 ms, compared with 12.9 ms before, as medians of 60 runs.

#### Sixth round, with edits by name and tests

Nave then got the [messages that show corrections](#error-messages), `while`, [`nave edit`](../docs/ai-context.md#edits-by-name) and [`nave test`](../docs/language.md#tests). Four fresh agents repeated the changes. Their prompt differs from the earlier rounds: it names both commands and lets the agents compile from the start, so the figures are not exactly comparable with the fifth round or with Python.

| Measure, two runs each | Sonnet, short | Sonnet, edit | Python, Sonnet | Haiku, short | Haiku, edit | Python, Haiku |
| --- | --- | --- | --- | --- | --- | --- |
| First version compiles and passes | 2 of 2 | 1 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 |
| Final version passes all checks | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 |
| Tokens for the work, mean | 39,824 | 43,952 | 27,555 | 100,339 | 82,950 | 51,199 |
| Output tokens, mean | 15,753 | 16,439 | 14,311 | 78,638 | 56,349 | 39,041 |
| Time, mean | 91 s | 96 s | 86 s | 316 s | 229 s | 161 s |
| Final program, mean | 18.7 KB | 19.1 KB | 16.7 KB | 21.0 KB | 19.9 KB | 16.5 KB |

- One of the four agents used `nave edit`, for one later change, and the same one wrote a test. The others replaced whole files, which is natural when nearly everything in a program of 7 KB changes.
- Sonnet needed 10 percent more tokens than in the fifth round, and Haiku 17 percent fewer. Two runs and another prompt cannot tell this from chance. Nave still needs 1.6 times as many tokens as Python on this task.
- The one first version that failed lacked an import. The message named the missing line.
- `nave edit` and `nave test` saved no tokens that this trial can show. The [AI guide](../docs/ai-guide.md) therefore only mentions them, and the full description is in the other documents. The agents read a guide of 13,138 bytes. The shortened guide has 12,254 bytes and has not been tried.

#### Limits

The language and its guides were changed because of this task and then tried on the same task, so the later rounds favor Nave. Other programs may gain less. There are two runs per model and version, and both models come from one family. The same author wrote the language, both starting programs, the changes, the grader and the reference solutions. Every final program passed, so the changes do not separate the languages on final success. The first step did not allow the compiler, so the agents could not use `nave context` there, and none used it later. The trial therefore does not measure edit contexts, and it covers a small program whose files fit in one prompt. Tokens for the work are the total that the agent tool reported, without the input of the first request.

After `make`, run `python3 benchmarks/backend_trial/grade.py nave benchmarks/backend_trial/runs/sonnet-nave-1/final` to grade a version again. Each run keeps its `first` and `final` version, and the later rounds have names ending in `-try`, `-contracts`, `-mixed`, `-short` and `-edit`. See the [recorded results](backend_trial/results.json).

### Large project trial

[large_project](large_project) holds a program of 119 files that prints reports from the data of a shop, with the same behavior in Nave and in Python. It has 99 commands and is too large to read whole: 238 KB in Nave and 183 KB in Python. A [generator](large_project/generate.py) writes both from paired templates. Claude Sonnet and Claude Haiku each made [six changes](large_project/CHANGES.md) twice per language, as fresh agents with [the same prompt](large_project/PROMPT.md). One change adds a required input to a unit that about 50 lines call, one affects every comparison with a minimum, and one is a fault known only by its symptom. The agents could search, run and test from the start. The grader compares 653 command outputs and the new contract with a reference solution. The agents did not see it.

| Measure, mean of two runs | Nave, Sonnet | Python, Sonnet | Nave, Haiku | Python, Haiku |
| --- | --- | --- | --- | --- |
| Runs that pass all checks | 2 of 2 | 2 of 2 | 2 of 2 | 2 of 2 |
| Tokens for the work | 80,529 | 61,777 | 94,181 | 90,403 |
| Output tokens | 13,539 | 11,745 | 35,625 | 36,118 |
| Characters read from commands | 154,971 | 118,991 | 134,084 | 128,536 |
| Requests to the model | 13.5 | 9 | 34 | 24 |
| Runs that used an edit context | 0 of 2 | none available | 1 of 2 | none available |
| Time of each run | 386 s, 673 s | 100 s, 590 s | 233 s, 281 s | 151 s, 280 s |
| Time without waiting for commands | 77 s | 68 s | 157 s | 152 s |

- All eight versions are correct, so the trial does not separate the languages on success.
- Nave needed 1.3 times the tokens of Python with Sonnet, and about the same with Haiku. In the smaller backend trial it was 1.4 and 2 times. The tasks differ, so this is not proof that Nave gains with size.
- The prompt named edit contexts, but only one run used them, and it searched with `grep` as well. The others found the same lines with `grep`. The trial therefore shows no benefit from edit contexts. It does show that models do not choose them by themselves when the same lines can be found by searching for a name.
- Python texts are 23 percent smaller for the same program, so each search and each file costs less. The Nave agents also read the 10 KB guide.
- The total times cannot be compared. Most of them is waiting for the agents' own tests, and some agents waited with long pauses for commands in the background. The time without commands subtracts all waiting.

The trial found two weaknesses in Nave, which were [corrected afterwards](#after-the-trial).

- **Loading JSON is slow for long lists.** `json.Find` walks through a list from its start for every path such as `orders.200.day`. Loading the 107 KB example takes 0.33 s, compared with 0.10 s for the whole Python program. With four times as many orders it takes 4.45 s, and Python still 0.10 s. The time grows with the square of the length.
- **`nave run` compiles every time.** One command takes 0.42 s, of which about 0.1 s is compiling. All four Nave agents tested every command this way, which took about one to three minutes, and three of them named it as a cost.

Before the trial, trying the tools on this program led to two corrections. `nave context FILE` printed 127 KB and now prints one line per unit without the standard library, in 27 KB. `--unit LineTotal` now finds a unit by its name alone when one file declares it. The edit context of that unit has 5 KB with the 47 lines that call it, and `nave check` takes about 0.1 s for all files.

The limits are important. The program is generated from templates, so its files resemble each other more than those of a real project, and changes that suit scripted replacement are easier. The same author wrote the language, the program, the changes and the grader, and corrected the tools with these changes in mind. There are two runs per model, and both models come from one family. No Python type checker or language server was offered.

After `make`, run `python3 benchmarks/large_project/generate.py nave DIRECTORY` to write the program and apply a file from `runs` in that directory with `patch -p1`. Names ending in `-grouped` and `-units` are the second and third round. Then `python3 benchmarks/large_project/grade.py nave DIRECTORY` grades it. Use `python` instead of `nave` for the other language. See the [recorded results](large_project/results.json).

#### After the trial

Parsing now notes the index of each value in its array, so a path such as `orders.200.day` is found by a binary search. `nave run` [keeps the built program](../docs/compiler.md#stored-programs) and uses it again when nothing changed. These are medians on the same machine, for a command that only loads the data unless stated.

| Measure | Before | After | Python |
| --- | --- | --- | --- |
| Load 260 orders, 107 KB | 0.33 s | 0.02 s | 0.11 s |
| Load 520 orders | 1.16 s | 0.04 s | 0.11 s |
| Load 1,040 orders, 363 KB | 4.45 s | 0.08 s | 0.11 s |
| Load 10,400 orders, 3.4 MB | not measured | 0.97 s | 0.19 s |
| `nave run` with one report, first time | 0.42 s | 0.12 s | 0.11 s |
| `nave run` with one report, again | 0.42 s | 0.03 s | 0.11 s |
| All 99 reports, one command each | 46.1 s | 3.6 s | 12.0 s |
| 100,000 small documents, three values each | 0.44 s | 0.45 s | not measured |

Loading now grows in step with the size. It is still about five times as slow as Python for the largest file, where the time goes into reading the text and not into lookups, and Python uses a parser written in C. Python is ahead there but not for small files, because its start takes most of the 0.11 s. The token counts and times in the table of the trial are those of the versions before.

#### Later rounds, with shorter edit contexts

In the first round only one of four Nave agents used an edit context. They searched for several names at once and then opened the files around the matches. `nave context FILE NAME...` now [answers that in one command](../docs/ai-context.md#edit-context): it takes several units, records and fields, and shows uses that are alike in several files once. For one unit and two fields that the changes affect, the lines take 5.2 KB, and the whole units around them 13.4 KB. The text searches of the agents for such names returned 15 to 21 KB each, without the units.

Four fresh agents then repeated the changes, with one sentence of the prompt adapted. After four problems that this round showed were corrected, four more did so again. In the last round, units of up to 8,000 bytes are shown without an option, a wrong name no longer hides the others, `status` is enough for `Order.status`, and a record with many uses only counts them. The runs in Python were not repeated.

| Measure, mean of two runs | Nave, first | Nave, lines | Nave, units | Python |
| --- | --- | --- | --- | --- |
| Runs that pass all checks, both models | 4 of 4 | 4 of 4 | 4 of 4 | 4 of 4 |
| Runs that used edit contexts, both models | 1 of 4 | 4 of 4 | 4 of 4 | none available |
| Tokens for the work, Sonnet | 80,529 | 71,327 | 69,009 | 61,777 |
| Tokens for the work, Haiku | 94,181 | 91,779 | 99,904 | 90,403 |
| Output tokens, Sonnet | 13,539 | 12,430 | 12,352 | 11,745 |
| Output tokens, Haiku | 35,625 | 36,685 | 39,669 | 36,118 |
| Time of each run, Sonnet | 386 s, 673 s | 90 s, 130 s | 103 s, 112 s | 100 s, 590 s |
| Time of each run, Haiku | 233 s, 281 s | 176 s, 180 s | 178 s, 211 s | 151 s, 280 s |
| Time without waiting for commands, Sonnet | 77 s | 69 s | 71 s | 68 s |
| Time without waiting for commands, Haiku | 157 s | 160 s | 170 s | 152 s |

- All eight new runs used edit contexts, mostly in one or two calls at the start. The command that takes several names is probably the reason, as the earlier prompt also named edit contexts.
- Sonnet needed 11 and 14 percent fewer tokens than in the first round. It still needed 1.1 times as many as in Python. The single runs range from 62,903 to 79,751, so part of this can be chance.
- Haiku did not gain. Its tokens were 3 percent lower in one round and 6 percent higher in the other.
- Showing whole units did not stop the agents from opening files. In all rounds they read about 90,000 to 155,000 characters with text tools, and edit contexts were 4,000 to 22,000. They were used in addition to text searches and not in their place. One agent wrote that it mostly used `grep`.
- The shorter waiting times also come from the faster `nave run` described above, and from agents that did not wait for commands in the background. They are not an effect of edit contexts alone.

Four more agents repeated the changes after Nave had got `nave edit`, which their prompt named. All four passed all checks, and none of them used it. They changed many alike files with one script instead. Their tokens for the work were 69,200 with Sonnet and 100,019 with Haiku, the same as in the round before. Edits by name did not help here, because a declaration has to be written once for each file. The changed programs of these four runs were lost in a restart after grading, so only their figures are in the results.

These rounds repeat the changes for which the tool was improved, so they favor Nave. In this generated program many units are alike, which makes the grouping more useful than it would be in most projects. Other changes and programs were not tried.

### Decimal text

Decimals were written with 17 digits, so 33.1 appeared as `33.100000000000001` in results, texts and JSON. They now have the fewest digits that read back as the same number. Each program below turns one million Decimals into texts. The figures are medians of 15 interleaved runs on one machine, including process startup.

| Values | Direct before | Direct now | C before | C now |
| --- | --- | --- | --- | --- |
| Whole numbers | 211 ms | 51 ms | 187 ms | 35 ms |
| Two places | 315 ms | 175 ms | 292 ms | 155 ms |
| All digits needed, such as `i / 7.0` | 297 ms | 811 ms | 274 ms | 777 ms |

Values that need 16 or 17 digits take about 2.7 times as long, because shorter texts are tried first. Checking the example backend took 14.3 ms, compared with 14.4 ms before, and checking the 119 files of the large project 58.9 ms, compared with 57.6 ms. The compiler file grew by 7 percent, and the AI guide from 10.9 to 11.1 KB. Whether reporting all mistakes at once and the new hints save tokens has not been measured with models.

### Maps

`python3 benchmarks/maps.py` compares maps with Python 3.14 dictionaries. The figures are medians of 15 interleaved runs on one machine, including process startup, which is about 1 ms for Nave and 10 ms for Python.

| Task | Direct | C | Python |
| --- | --- | --- | --- |
| Count 1,000,000 words, 50,000 distinct | 71 ms | 63 ms | 413 ms |
| Add 1,000,000 Int keys and read them | 50 ms | 45 ms | 309 ms |
| Find 20,000 names among 2,000 | 2.9 ms | 2.7 ms | 15 ms |
| The same with a list of records | 70 ms | 56 ms | not measured |
| Change one map of 10,000 entries 1,000 times, each time from the original | 62 ms | 39 ms | 46 ms |

The last task is the weak case. Each change of an older map copies it. When maps were added, the first two tasks took 278 and 322 ms on the direct backend, and the last one 241 ms. Counting words used 14 MB, and 15 MB in Python. Whether maps save tokens or mistakes has not been measured with models.

### Speed of common tasks

`python3 benchmarks/speed.py` compares sixteen small programs in Nave and other languages, and checks that all give the same answer. This section has Nave, C and Python 3.14, and the next one [six languages](#other-languages). Words choose tasks by title, as in `python3 benchmarks/speed.py maps JSON`. The figures are medians of 11 interleaved runs on one AMD Ryzen 7 5800H, in milliseconds, without the time that an empty program takes. That is 0.6 ms for Nave, 1.0 ms for C and 13 ms for Python. They are in [speed-results.json](speed-results.json).

| Task | Nave before | Nave | Nave by C | C | Python | Python / Nave |
| --- | --- | --- | --- | --- | --- | --- |
| Calls: recursive Fibonacci of 32 | 15 | 11 | 4 | 4 | 225 | 19.9× |
| Numbers: 10 million steps of a loop | 349 | 25 | 28 | 28 | 1315 | 52.2× |
| Decimals: a point moving 5 million steps | 197 | 20 | 19 | 19 | 498 | 24.4× |
| Primes: test the numbers to 300,000 | 41 | 21 | 22 | 21 | 530 | 25.2× |
| Lists: multiply two 160 by 160 matrices | 77 | 10 | 9 | 4 | 176 | 18.1× |
| Records: make and add up 1 million | 73 | 27 | 23 | 21 | 602 | 22.0× |
| Sorting: 300,000 numbers | 183 | 9 | 9 | 40 | 125 | 14.1× |
| Text: make, join and split 1 million words | 239 | 53 | 48 | 124 | 227 | 4.3× |
| Maps: count 1 million words | 238 | 79 | 66 | 95 | 332 | 4.2× |
| Maps: fill and read 1 million numbers | 357 | 43 | 35 | 145 | 203 | 4.7× |
| JSON: write 200,000 records | 127 | 45 | 39 | 73 | 218 | 4.8× |
| JSON: read 50,000 records | 187 | 27 | 27 | 42 | 149 | 5.5× |
| While: halve or triple, up to 300,000 | – | 69 | 33 | 34 | 1865 | 27.1× |

"Nave" is the direct backend, "Nave by C" the C backend with `cc -O2`, and "C" a separate program from [speed_c](speed_c). "Nave before" is the direct backend before the [new code generator](../docs/compiler.md#optimizations), a median of three runs. The last row was measured later, when `while` was added. A run of all tasks at that time gave figures within 25 percent of the others.

- Calls, loops, numbers, lists, records and sorting take between a fourteenth and a fiftieth of the time in Python.
- Texts, maps and JSON take between a quarter and a sixth. Python does these in its own C code, so most of its time there is not spent in the interpreter. A further large gain is unlikely.
- Against C, the direct backend is about equal on loops, decimals and primes, and 1.3 times as slow on records. It is 2 to 3 times as slow on recursive calls, matrices and the `while` task, where the C compiler inlines, uses vector instructions or saves a few instructions in a very short loop.
- Nave is faster than these C programs on sorting, texts, maps and JSON. They are written in the usual way, with `qsort`, `snprintf`, `malloc` and a simple hash table. A C program that is tuned as the Nave runtime is would be at least as fast.

Programs are not larger in proportion: Fibonacci went from 4.8 to 4.9 KB, a small program with texts from 38 to 59 KB. In four of the five tasks measured for memory, Nave used 36 to 87 percent of what Python did, and about as much for counting words. The cost is in the compiler. Building the example backend takes 27 ms instead of 21 ms, while checking it stays at 26 ms. The compiler file grew from 1.15 to 1.47 MB.

These are small programs on one machine, chosen to cover common work. They do not show how an application with files, networks or databases compares.

### Other languages

`python3 benchmarks/speed.py` runs sixteen tasks in every language that is installed, and checks that the answers agree. These are medians of 5 interleaved runs on a machine with 16 processors, in milliseconds, without the start of an empty program. The versions are GCC 15.2 with `-O2`, Go 1.26, Rust 1.93 with `opt-level=3`, Java 25 and Python 3.14. The results are in [language-results.json](language-results.json), and the programs in the `speed_` folders.

| Time in milliseconds | Nave | Nave by C | C | C++ | Go | Rust | Java | Python |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Calls: recursive Fibonacci of 32 | 9.2 | 3.8 | 3.1 | 2.8 | 9.1 | 4.7 | 7.0 | 232 |
| Numbers: 10 million steps of a loop | 25 | 26 | 26 | 26 | 26 | 29 | 38 | 1,351 |
| Decimals: a point moving 5 million steps | 20 | 19 | 19 | 19 | 19 | 19 | 40 | 516 |
| Primes: test the numbers to 300,000 | 20 | 22 | 22 | 22 | 22 | 19 | 27 | 535 |
| Lists: multiply two 160 by 160 matrices | 7.8 | 6.7 | 2.2 | 2.6 | 6.9 | 3.9 | 38 | 178 |
| Records: make and add up 1 million | 18 | 11 | 15 | 27 | 52 | 16 | 62 | 498 |
| Sorting: 300,000 numbers | 5.7 | 4.8 | 35 | 19 | 25 | 8.5 | 106 | 110 |
| Text: make, join and split 1 million words | 43 | 40 | 114 | 128 | 110 | 106 | 184 | 217 |
| Maps: count 1 million words | 77 | 65 | 88 | 80 | 92 | 100 | 117 | 333 |
| Maps: fill and read 1 million numbers | 40 | 31 | 139 | 69 | 180 | 143 | 132 | 195 |
| JSON: write 200,000 records | 41 | 36 | 69 | – | 94 | – | – | 206 |
| JSON: read 50,000 records | 22 | 22 | 39 | – | 69 | – | – | 148 |
| While: halve or triple, up to 300,000 | 72 | 34 | 34 | 33 | 54 | 28 | 60 | 2,031 |
| Trees: build and count 40 trees of 131,071 | 166 | 99 | 214 | 101 | 231 | 172 | 144 | 2,823 |
| Short: make and drop 3 million texts | 136 | 132 | 214 | 171 | 182 | 284 | 109 | 511 |
| Hold: keep 5 million numbers | 26 | 25 | 28 | 67 | 80 | 28 | 213 | 446 |
| The fourteen tasks without JSON | 666 | 521 | 955 | 767 | 1,089 | 962 | 1,277 | 9,975 |

C++, Rust and Java have no JSON in their standard libraries, so those fields are empty.

The next table shows the most memory that each program had in use at once, in megabytes, including the language's own start.

| Memory in megabytes | Nave | Nave by C | C | C++ | Go | Rust | Java | Python |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| An empty program | 0.4 | 1.7 | 1.4 | 3.8 | 2.1 | 2.1 | 41 | 9.6 |
| Calls: recursive Fibonacci of 32 | 0.4 | 1.7 | 1.7 | 3.7 | 2.0 | 2.0 | 41 | 9.3 |
| Numbers: 10 million steps of a loop | 1.7 | 1.7 | 1.7 | 3.7 | 2.2 | 1.9 | 42 | 9.4 |
| Decimals: a point moving 5 million steps | 1.8 | 1.7 | 1.8 | 3.9 | 2.3 | 2.1 | 44 | 9.8 |
| Primes: test the numbers to 300,000 | 1.6 | 1.7 | 1.6 | 3.8 | 2.1 | 2.1 | 42 | 9.4 |
| Lists: multiply two 160 by 160 matrices | 5.4 | 3.4 | 2.0 | 4.3 | 3.4 | 2.6 | 44 | 9.9 |
| Records: make and add up 1 million | 46 | 50 | 25 | 27 | 51 | 25 | 97 | 143 |
| Sorting: 300,000 numbers | 14 | 14 | 5.8 | 7.5 | 8.9 | 6.8 | 61 | 25 |
| Text: make, join and split 1 million words | 44 | 46 | 83 | 104 | 53 | 60 | 180 | 122 |
| Maps: count 1 million words | 14 | 14 | 5.5 | 7.1 | 8.2 | 6.3 | 99 | 14 |
| Maps: fill and read 1 million numbers | 98 | 98 | 73 | 45 | 45 | 53 | 158 | 112 |
| JSON: write 200,000 records | 62 | 60 | 30 | – | 60 | – | – | 93 |
| JSON: read 50,000 records | 26 | 26 | 26 | – | 14 | – | – | 35 |
| While: halve or triple, up to 300,000 | 0.4 | 1.6 | 1.6 | 3.7 | 2.0 | 1.9 | 42 | 9.7 |
| Trees: build and count 40 trees of 131,071 | 47 | 34 | 7.6 | 7.7 | 13 | 5.9 | 186 | 29 |
| Short: make and drop 3 million texts | 7.7 | 7.8 | 1.5 | 3.6 | 7.7 | 2.0 | 120 | 9.6 |
| Hold: keep 5 million numbers | 106 | 106 | 40 | 68 | 97 | 40 | 262 | 201 |
| The fourteen tasks without JSON | 388 | 381 | 251 | 293 | 297 | 212 | 1,417 | 713 |

| Programs | Nave | Nave by C | C | C++ | Go | Rust | Java | Python |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Start of an empty program, ms | 0.5 | 0.8 | 0.7 | 1.4 | 1.7 | 0.9 | 19 | 11 |
| Build of an empty program, ms | 1.9 | 292 | 33 | 244 | 136 | 172 | 346 | – |
| Build of a task, median, ms | 3.6 | 838 | 49 | 314 | 125 | 212 | 402 | – |

| Source of the fourteen tasks | Nave | C | C++ | Go | Rust | Java | Python |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Bytes | 5,482 | 8,285 | 5,721 | 3,970 | 4,119 | 5,801 | 3,312 |

Speed:

- Nave has the shortest time in all, ahead of C++, C and Rust. This comes from sorting, texts, maps and JSON, for which its runtime is tuned. The others use their usual library types, and a faster map or sort exists for most of them.
- On numbers, decimals and primes, all compiled languages but Java take about the same time.
- Nave is slower on calls, matrices and the `while` task, where it takes 2.6 to 3.5 times as long as the fastest. C++ and Java also build trees faster.
- Python takes 15 times as long in all, and Java twice as long. Java's times include the time that it needs to compile the busy parts while they run, so a program that runs for longer would show Java in a better light.
- Nave builds a task in 4 ms, compared with 49 ms for C and 125 to 400 ms for the others. Each program was changed before its build, so that no language could reuse one.

Memory:

- An empty Nave program needs the least, 0.4 MB.
- With much data, Nave needs more than C, C++, Go and Rust. Over the fourteen tasks it takes 1.5 times as much as C and 1.8 times as much as Rust, but about half as much as Python and a quarter of Java.
- The largest differences are in the trees, with 47 MB compared with 6 to 13, in keeping 5 million numbers, with 106 MB compared with 40 for C and Rust, and in the map of a million numbers. Nave frees values from time to time and not at once, and a list that grows is copied into a place of twice the size.
- Values that are dropped do not add up: 3 million short texts needed 8 MB.

Source:

- Nave does not have the shortest source. Python needs 40 percent fewer bytes, Go 28 percent and Rust 25 percent. C++ and Java need about as many, and C half as many again, because it has no lists, maps or joined texts.

These are small programs that one AI model wrote, so a specialist in each language could improve them. They say nothing about large programs, threads or how well an AI edits each language. Bytes are not tokens. `--tokens` counts those of a model with tiktoken, which downloads a table on first use, and has not been run yet.

### The compiler in Nave

The first part of the [compiler in Nave](../docs/compiler.md#the-compiler-in-nave) reads programs and prints their trees. These are medians of 21 interleaved runs on the same machine, including process startup.

| Program | Parser in Nave | `nave check` in C++ |
| --- | --- | --- |
| Example backend with the library | 8 ms, 10 MB | 16 ms, 9 MB |
| 119 files with the library, 12,684 lines | 31 ms, 20 MB | 66 ms, 17 MB |

The two do not do the same work. `nave check` also checks all types, and the parser prints a tree of 2,547 and 7,598 lines. The figures show that the new parser is fast enough, not that it is faster. It has 2,800 lines or 89 KB of source, builds in 53 ms and is a program of 202 KB.

It read 246 programs in the repository as the C++ parser did. 34,076 statements were compared. For another 19,875, the C++ compiler had no tree to compare with, because older trial programs import files that are no longer there. Of the last 8,000 programs with random damage, all but 2 gave the same trees and messages. In those 2, other words stood inside a type or the name of an import. The comparison also found a crash of the C++ compiler, which is fixed.

The second part finds names and checks types, so it does the same work as `nave check`, except for corrections. These are also medians of 21 interleaved runs, both on correct programs.

| Program | Checker in Nave | `nave check` in C++ |
| --- | --- | --- |
| Example backend with the library | 11 ms, 11 MB | 16 ms, 11 MB |
| The compiler in Nave, 23 files with 6,885 lines, and the library | 36 ms, 23 MB | 48 ms, 13 MB |

An earlier run on the same machine with other work gave 19 and 26 ms, and 95 and 80 ms, so the two are about equally fast. The checker needs more memory for the larger program. It builds in 112 ms and is a program of 444 KB. Both compilers found the same 711 mistakes in 671 programs, and the same ones in 10,500 programs with random damage.

### Error messages

`python3 benchmarks/error_messages.py` makes the same six mistakes in a small program in Nave, C and Python, and measures what each prints. `-v` shows the texts. The results are in [error-messages-results.json](error-messages-results.json).

| Mistake | Nave | GCC 15 | Python 3.14 |
| --- | --- | --- | --- |
| Misspelled field | 154 bytes, right line | 278 bytes | 475 bytes |
| Misspelled name | 60 bytes, right line | 310 bytes | 419 bytes |
| Missing argument | 131 bytes | 347 bytes | 334 bytes |
| Text for a number | 106 bytes | 336 bytes | 467 bytes |
| Number joined to a text | 151 bytes, right line | – | 315 bytes |
| Changed a fixed value | 75 bytes, right line | 183 bytes | – |

Over the five mistakes that both languages have, Nave prints 36 percent of the bytes of GCC and 30 percent of those of Python. In four of the six it also prints the whole right line, which the others never do. GCC and Python name the right word for a misspelled field or name. Nave finds all six before the program runs, Python when it reaches the line. Bytes are not tokens. The messages of Rust, TypeScript and Go, which are often praised, have not been compared.

A check with two mistakes in the example backend takes 27 ms, compared with 14 ms for the earlier messages, because the corrected program is checked again. A check without mistakes took 16 ms and 15 ms before, which is within the noise.

#### Programs written without a guide

Claude Haiku wrote ten small programs knowing one short example of Nave, three times with other tasks. `nave check --fix` then corrected them without a model. The first two sets were used to improve the corrections, so only the [third](error_trial) shows what to expect.

| Set | Right as written | Right after `--fix` |
| --- | --- | --- |
| First, after improving on it | 1 of 10 | 7 of 10 |
| Second, after improving on it | not counted | 7 of 10 |
| Third, not seen before | 1 of 10 | 2 of 10 |

In the third set, 7 of 32 mistakes were corrected. Three programs used `while`, which Nave did not have. Others used `List` without the type of its elements, `{"pen": 10}` for a map, `in` as a test, and units that Nave has under another name.

Nave then got `while`, corrections for maps in braces and for `in`, and others that this set suggested. 6 of its 10 programs are now right after `--fix`. The set is therefore no longer unseen, and the last row stays the fair estimate.

#### Repair trial

Eight new agents then repaired the third set with the AI guide at hand, four with the earlier messages and four with the new ones. All of them got all ten programs right.

| Model | Messages | Tokens | Written tokens | Time |
| --- | --- | --- | --- | --- |
| Haiku | Earlier | 61,516 and 62,152 | 9,257 and 9,377 | 48 and 48 s |
| Haiku | New | 62,255 and 61,709 | 9,074 and 8,240 | 40 and 46 s |
| Sonnet | Earlier | 53,768 and 52,881 | 2,413 and 1,981 | 23 and 14 s |
| Sonnet | New | 54,787 and 52,428 | 2,595 and 2,187 | 18 and 16 s |

The new messages saved no tokens that this trial can show. Most tokens went into the guide and the programs, the agents rewrote whole files, and only one used `--fix`. Haiku was a little faster, but two runs each are too few to tell. So the messages are shorter and hold the correction, but a benefit for models has not been shown. Larger programs with few mistakes, where the messages are a larger share, have not been tried.

### Generic units

With [generic units](../docs/language.md#generic-units), seven pairs of units in `std/collections.nave` became one unit each, and the library shrank from 5,461 to 4,695 bytes although it got `SortBy`. Checking the example backend takes 19.1 ms, compared with 19.5 ms before, as medians of 60 interleaved runs, which is no difference that can be told from chance. The compiler makes a copy for each type, so the code that runs is that of a unit written for the type. The AI guide grew by 367 bytes. Whether agents need fewer tokens with generic units has not been measured.

The units with names such as `ContainsText` are gone, and the compiler suggests the new name. Most stored programs in `backend_trial/runs` use the old names, so grade them with the compiler and library of the commit that added them.

### Code placement

On one AMD Ryzen 7 5800H, shifting otherwise identical native code by nine different offsets changed the median time of recursive `fib(31)` and a self-tail-call loop by about 2 ms, or 15 to 20 percent. With each unit aligned to 64 bytes, the spread fell to 0.44 ms and 0.28 ms. Alignment to 16 or 32 bytes was less consistent. These are medians of 58 interleaved runs of two small workloads on one machine, including process startup. Treat small timing differences between compiler versions with caution.

## Initial AI editing sample

The [agent candidate](v05/agent-candidate) was generated during this development session from the three v0.3 starter tasks. It passed all three cases in the [recorded evaluation](v05/agent-results.json). The agent had access to task prompts and expected outputs. This is a small, non-blind sample with no comparison language or independent model evaluation.

Reproduce the functional checks with `python3 -m benchmarks.v03_benchmark evaluate benchmarks/v05/agent-candidate`. Measure context tokens, edit success and elapsed time on larger, held-out tasks across multiple models before drawing conclusions about AI comprehension.
