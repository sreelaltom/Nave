# Nave documentation

New to Nave? Read the getting started guide first, then keep the two references open while you write programs. Use the AI context guide when working on a change with an AI agent.

- [Getting started](getting-started.md) builds a first program step by step.
- [Build a backend](backend.md) makes a server with users, a database and HTTPS, tests it and puts it on the internet.
- [Help](help.md) solves common problems and shows how to write what you know from other languages.
- [Language reference](language.md) describes every feature, built-in operation and error message, with examples.
- [Standard library](standard-library.md) lists every library unit with an example and its result.
- [Interoperability](interoperability.md) explains external units, runtime operations and what capabilities guarantee.
- [Grammar](grammar.md) describes the current line-oriented syntax and operator precedence.
- [Compiler guide](compiler.md) covers building, checking, running and selecting a backend.
- [AI guide](ai-guide.md) teaches Nave to an AI model in one short page.
- [AI library page](ai-libraries.md) adds the libraries for files, the console, servers, databases, accounts, time, JSON and exact numbers.
- [AI context guide](ai-context.md) explains how to retrieve contracts, dependencies and source.
- [Benchmarks](../benchmarks/README.md) compares speed, memory and the work of AI models with other languages.
- [Examples](#examples) lists the programs in the repository.
- [Contribute](../CONTRIBUTING.md) lists ways to help and how to send a change.
- [Project roadmap](../README.md#development-roadmap) tracks completed and planned work.

| You want to | Read |
| --- | --- |
| Install Nave and learn it | [Getting started](getting-started.md) |
| Look up syntax or an error message | [Language reference](language.md) |
| Find a ready-made unit | [Standard library](standard-library.md) |
| Write a server with a database and logins | [Build a backend](backend.md) |
| Call a C library | [Interoperability](interoperability.md#calling-a-c-library) |
| Look up a command, option or exit status | [Compiler guide](compiler.md#options) |
| Let an AI model write Nave | [AI guide](ai-guide.md) and [AI context guide](ai-context.md) |
| Change Nave itself | [Compiler guide](compiler.md#working-on-nave) |
| Know what Nave cannot do | [Limits](help.md#what-nave-cannot-do) |

## Examples

| Program | Shows |
| --- | --- |
| [order.nave](../examples/order.nave), [fibonacci.nave](../examples/fibonacci.nave) | Units, arguments and recursion |
| [collections.nave](../examples/collections.nave) | Lists and records |
| [modules](../examples/modules) | Several files |
| [std/core.nave](../examples/std/core.nave), [std/text.nave](../examples/std/text.nave) | Optional values, results and text |
| [std/report.nave](../examples/std/report.nave), [std/expenses.nave](../examples/std/expenses.nave) | Files, JSON, dates and exact amounts |
| [interop/zlib.nave](../examples/interop/zlib.nave) | Calling a C library |
| [backend](../examples/backend) | A JSON API with a database |
| [accounts](../examples/accounts) | Registration and logins |

## How these documents are checked

The test suite runs the examples in getting started, the language reference, the standard library and interoperability, and compares them with the results shown. It builds the server of the backend guide and sends it requests. It fails when a library unit, an option, an environment variable or an example is not documented, or when a link leads nowhere.

These documents describe the current prototype. Proposed features belong in the roadmap until implemented and tested.
