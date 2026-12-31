# Nave development workflow

For each requested change, create a feature branch from the current main branch before editing. Keep unrelated user changes intact.

Run the relevant tests, commit the changes with a descriptive message, merge the feature branch into main, and push main to origin. Use a merge commit for feature branches. Do not force-push or resolve merge conflicts by discarding changes. If a merge or push is blocked, report the exact blocker.

The standalone compiler lives in src/main.cpp, src/native_x64.hpp, src/native_runtime.hpp and src/c_runtime.hpp. Run make test to verify it. The Python implementation is retained as an optional reference.

Keep documentation in sync with implemented changes. Update the language reference and grammar in docs/, the compiler and AI context guides when relevant, and the README roadmap checkboxes after tests pass. Mark only completed work as checked.
