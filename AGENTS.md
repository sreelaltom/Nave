# Nave development workflow

For each requested change, create a feature branch from the current main branch before editing. Keep unrelated user changes intact.

Run the relevant tests, commit the changes with a descriptive message, merge the feature branch into main, and push main to origin. Use a merge commit for feature branches. Do not force-push or resolve merge conflicts by discarding changes. If a merge or push is blocked, report the exact blocker.

The standalone compiler lives in src/main.cpp, src/corrections.hpp, src/edit.hpp, src/tests.hpp, src/native_x64.hpp, src/native_units.hpp, src/native_runtime.hpp, src/c_runtime.hpp, src/modules.hpp, src/heap.hpp, src/operations.hpp, src/network.hpp, src/crypto.hpp, src/database.hpp and src/syntax.hpp, with src/build_operations.sh. The compiler in Nave is being written in compiler/ and must read every program as the C++ one does, which tests/nave_parser.py checks. Change both when the syntax changes. Run make test to verify them. The Python implementation is retained as an optional reference.

Keep documentation in sync with implemented changes. Update the language reference and grammar in docs/, the compiler and AI context guides when relevant, and the README roadmap checkboxes after tests pass. Mark only completed work as checked.

For each milestone, measure context size and token use on representative tasks, run compiler tests, and record build and runtime measurements where relevant. Keep benchmark limitations visible and avoid claiming unmeasured improvements. Track AI editing accuracy and independent evaluation as open work until evidence exists. Update docs and the README checklist with each tested change.
