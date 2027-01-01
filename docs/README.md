# Nave documentation

New to Nave? Read the getting started guide first, then keep the two references open while you write programs. Use the AI context guide when working on a change with an AI agent.

- [Getting started](getting-started.md) builds a first program step by step.
- [Language reference](language.md) describes every feature, built-in operation and error message, with examples.
- [Standard library](standard-library.md) lists every library unit with an example and its result.
- [Grammar](grammar.md) describes the current line-oriented syntax and operator precedence.
- [Compiler guide](compiler.md) covers building, checking, running and selecting a backend.
- [AI guide](ai-guide.md) teaches Nave to an AI model in one short page.
- [AI context guide](ai-context.md) explains how to retrieve contracts, dependencies and source.
- [Project roadmap](../README.md#development-roadmap) tracks completed and planned work.

The test suite runs the examples in the first three documents and compares them with the results shown. `make test` fails when a library unit has no example.

These documents describe the current prototype. Proposed features belong in the roadmap until implemented and tested.
