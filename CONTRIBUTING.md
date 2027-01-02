# Contribute to Nave

Thank you for looking at Nave. It is a young prototype, so honest criticism, failed attempts and small fixes all help. You do not need to know compilers to take part.

## Ways to help

| You have | You can |
| --- | --- |
| Ten minutes | Follow [Getting started](docs/getting-started.md) and open an issue about everything that confused you |
| An hour | Write a small program and report what was missing, slow or hard |
| Another computer | Run the tests or the [benchmarks](benchmarks/README.md) there and share the results, also when they are worse than ours |
| Access to an AI model | Let it write or change Nave programs with the [AI guide](docs/ai-guide.md), and share what went wrong |
| More time | Take one of the first tasks below, or a step of the [roadmap](README.md#still-to-do) |

## First tasks

These need little knowledge of the rest.

1. Run `make test` on an ARM computer, on macOS or on another Linux distribution, and report what fails.
2. Test the [MySQL library](docs/standard-library.md#mysql) with a real MySQL 8 server. So far it was only tested with MariaDB.
3. Repeat `python3 benchmarks/speed.py` on your computer.
4. Color Nave programs in VS Code. The words are listed under [reserved names](docs/language.md#reserved-names).
5. Write an example program that is not in the [list](docs/README.md#examples).
6. Write a Redis library in Nave. [std/postgres.nave](std/postgres.nave) shows how a database library talks to its server.

Larger steps, such as a formatter, a debugger or generic records, need a plan first. Open an issue and describe your idea before you write much code. The type checker of the [compiler in Nave](docs/compiler.md#the-compiler-in-nave) and the steps under "Servers" in the roadmap are being worked on.

## Build and test

You need Linux on an x86-64 processor for all tests, and `git`, `g++`, `make`, `python3` and `openssl`. Fork the repository on GitHub, then run

```sh
git clone https://github.com/YOUR-NAME/Nave.git
cd Nave
make
./build/nave run examples/order.nave
make test
```

`make test` takes some minutes. These run only a part:

```sh
sh tests/std_text.sh
python3 -m unittest tests.test_sqlite
sh tests/docs.sh
```

The tests of PostgreSQL and MariaDB only run when these servers are installed. [Working on Nave](docs/compiler.md#working-on-nave) says which file to change for what.

## Send a change

1. Make a branch for one change.
2. Write a test that fails without your change. What a program does must be the same on both backends, `native` and `c`.
3. Update the documents that describe what you changed. The tests compare many of them with the source.
4. Run `make test`.
5. Open a pull request that says what changed and why, and what you did not test.

- State only what you measured. Say how, and mention what the numbers do not show.
- Do not check a box of the roadmap before the step is finished and tested.
- You may use AI tools. Say so in the pull request, read what they wrote, and send only what you understand and have run.
- Be friendly. Criticize the code, not the person.

[AGENTS.md](AGENTS.md) holds the rules for AI agents that work in this repository. Its steps for merging and pushing are for maintainers.

## Report a problem

[Open an issue](https://github.com/sreelaltom/Nave/issues) with the smallest program that shows it, the command, what it printed and `nave --version`.

For a security problem, please do not describe it in a public issue. Open one that only says that you found something and how to reach you.

## License

Nave has the [MIT license](LICENSE). By sending a change you agree that it may be used under this license.
