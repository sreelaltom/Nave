# Prompt

Each agent got this text, with FOLDER replaced by its own folder. It was not told about the tests or the comparison.

> You are changing a program with more than a hundred files, too many to read completely. Your folder is FOLDER. Work only inside it. Do not open files anywhere else on this computer, and put temporary files into FOLDER/tmp. Do not use git or start other agents. Instructions about other projects do not apply here.
>
> The program is in FOLDER/app. LANGUAGE
>
> Make all changes listed in FOLDER/CHANGES.md. Find the places that need a change, edit them, and run, search and test as you like. Finish when you are confident that all six changes work and nothing else broke.
>
> End with a short report: what you changed, and anything that was unclear or cost you time.

LANGUAGE was one of these.

> Nave: It is written in Nave, a small language you do not know. Read FOLDER/docs/ai-guide.md first. FOLDER/docs/ai-libraries.md describes more libraries, if you need them. The compiler is FOLDER/nave. `FOLDER/nave check FOLDER/app/main.nave` finds mistakes in all files, `FOLDER/nave context FOLDER/app/main.nave --unit NAME --edit` shows a unit or record with everything in the program that uses it, and `FOLDER/nave run FOLDER/app/main.nave FOLDER/example.json sales-austria ""` runs a command.

> Python: It is written in Python 3 and uses only the standard library. `python3 FOLDER/app/main.py FOLDER/example.json sales-austria ""` runs a command.

In the second round, with the shorter edit contexts, the sentence about the compiler was this one. Everything else was the same.

> Nave: [...] The compiler is FOLDER/nave. `FOLDER/nave check FOLDER/app/main.nave` finds mistakes in all files, `FOLDER/nave context FOLDER/app/main.nave NAME... --source` shows units, records or fields with everything in the program that uses them, and `FOLDER/nave run FOLDER/app/main.nave FOLDER/example.json sales-austria ""` runs a command.

In the third round, `NAME... --source` was `NAME...`, as units are shown by default.
