# Prompt

Each agent got this text, with FOLDER replaced by its own folder. It was not told about the tests or the comparison.

> You are changing a small web backend. Your folder is FOLDER. Work only inside it. Do not open files anywhere else on this computer, apart from temporary files you create inside FOLDER/tmp, and do not use git. Instructions about other projects do not apply here.
>
> The program is in FOLDER/app/backend. LANGUAGE
>
> Make all changes listed in FOLDER/CHANGES.md. Work in two steps.
>
> Step 1. Write all the changes without running, compiling or checking anything. Only read and edit files. When you believe that everything is complete and correct, copy the program with `cp -r FOLDER/app/backend FOLDER/first`. Do not change FOLDER/first afterwards.
>
> Step 2. Now run, check and test the program as you like, and correct what is wrong in FOLDER/app/backend. Stop every server you start, by its process id. Finish when you are confident that all eight changes work and nothing else broke.
>
> End with a short report: what you corrected in step 2, and anything that was unclear or cost you time.

LANGUAGE was one of these.

> Nave: It is written in Nave, a small language you do not know. Read FOLDER/docs/ai-guide.md and FOLDER/docs/ai-libraries.md first. The standard library source is in FOLDER/std. In step 2 the compiler is FOLDER/nave, for example `FOLDER/nave check FOLDER/app/backend/main.nave` and `FOLDER/nave build FOLDER/app/backend/main.nave -o FOLDER/tmp/server`.

> Python: It is written in Python 3 and uses only the standard library. In step 2 start it with `python3 FOLDER/app/backend/main.py`.

In the sixth round the prompt had no two steps. The agents could compile, edit and test from the start, and the text about Nave was this.

> It is written in Nave, a small language you do not know. Read FOLDER/docs/ai-guide.md and FOLDER/docs/ai-libraries.md first. The standard library source is in FOLDER/std. The compiler is FOLDER/nave. `FOLDER/nave edit FOLDER/app/backend/main.nave` changes units by name and checks the whole program, `FOLDER/nave test FOLDER/app/backend/main.nave` runs tests, and `FOLDER/nave build FOLDER/app/backend/main.nave -o FOLDER/tmp/server` builds the server.
