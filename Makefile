CXX ?= c++
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra -pedantic

PREFIX ?= /usr/local

.PHONY: all test clean install uninstall
all: build/nave

build/nave: src/main.cpp src/corrections.hpp src/edit.hpp src/tests.hpp src/native_x64.hpp src/native_units.hpp src/c_runtime.hpp src/native_runtime.hpp src/modules.hpp src/heap.hpp src/operations.hpp src/network.hpp src/crypto.hpp src/database.hpp src/syntax.hpp build/operations.inc
	$(CXX) $(CXXFLAGS) $< -o $@

build/operations.inc: src/heap.hpp src/operations.hpp src/network.hpp src/crypto.hpp src/database.hpp src/build_operations.sh
	mkdir -p build
	sh src/build_operations.sh "$(CXX)" $@

# Tests start from nothing. tests/run_cache.sh covers stored programs.
test: export NAVE_CACHE =
test: build/nave
	sh tests/native.sh
	sh tests/constant_folding.sh
	sh tests/tail_calls.sh
	sh tests/native_optimizations.sh
	sh tests/stack_overflow.sh
	sh tests/arguments.sh
	sh tests/operations.sh
	sh tests/conditions.sh
	sh tests/failures.sh
	sh tests/conversions.sh
	sh tests/run_cache.sh
	sh tests/edit_context.sh
	sh tests/diagnostics.sh
	sh tests/named_fields.sh
	sh tests/v03.sh
	sh tests/direct_runtime.sh
	sh tests/modules.sh
	sh tests/library_path.sh
	sh tests/trees.sh
	sh tests/maps.sh
	sh tests/edit.sh
	sh tests/test_command.sh
	sh tests/while_loops.sh
	sh tests/generics.sh
	sh tests/std_core.sh
	sh tests/std_text.sh
	sh tests/std_math_collections.sh
	python3 -m unittest tests.test_accounts tests.test_backend_guide tests.test_capabilities tests.test_corrections tests.test_fast_paths tests.test_libraries tests.test_maps tests.test_memory tests.test_mysql tests.test_network tests.test_postgres tests.test_random_loops tests.test_random_programs tests.test_sqlite
	python3 tests/nave_parser.py
	python3 tests/nave_checker.py
	sh tests/docs.sh
	sh tests/doc_examples.sh

# The compiler finds the library in lib/nave/std next to its own bin directory.
install: build/nave
	install -d "$(DESTDIR)$(PREFIX)/bin" "$(DESTDIR)$(PREFIX)/lib/nave/std"
	install -m 755 build/nave "$(DESTDIR)$(PREFIX)/bin/nave"
	install -m 644 std/*.nave "$(DESTDIR)$(PREFIX)/lib/nave/std"

uninstall:
	rm -f "$(DESTDIR)$(PREFIX)/bin/nave"
	rm -rf "$(DESTDIR)$(PREFIX)/lib/nave"

clean:
	rm -rf build
