# Nave development workflow

For each requested change, create a feature branch from the current main branch before editing. Keep unrelated user changes intact.

Run the relevant tests, commit the changes with a descriptive message, merge the feature branch into main, and push main to origin. Use a merge commit for feature branches. Do not force-push or resolve merge conflicts by discarding changes. If a merge or push is blocked, report the exact blocker.

The standalone compiler lives in src/main.cpp. Run make test to verify it. The Python implementation is retained as an optional reference.
