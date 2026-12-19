pkg  := "priwo"

alias d := docs
alias t := test
alias c := clean
alias i := install
alias l := lint
alias u := uninstall

# List available commands.
default:
  @just --choose

# Clean up.
@clean:
    echo "Cleaning..."
    rm -rf tmp
    rm -rf dist
    rm -rf .eggs
    rm -rf .coverage
    rm -rf .mypy_cache
    rm -rf docs/build/*
    rm -rf .pytest_cache
    fd -I -e pyc -x rm -rf
    fd -I __pycache__ -x rm -rf

# Install.
@install: && clean
    echo "Installing..."
    pip install -e . --no-build-isolation -Ceditable.rebuild=true -Cbuild-dir=build -v

# Uninstall.
@uninstall: && clean
    echo "Uninstalling {{pkg}}..."
    pip uninstall {{pkg}}
    rm -rf build/
    rm -rf src/{{pkg}}.egg-info
    rm -rf src/{{pkg}}/_version.py

# Run the Python tests.
@test: && clean
  pytest -vv tests

# Build and run the C++ unit tests (GoogleTest).
@ctest:
  cmake -S . -B build/cpp -G Ninja -DPRIWO_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
  cmake --build build/cpp
  ctest --test-dir build/cpp --output-on-failure

# Check Google style: clang-format, cpplint, clang-tidy, ruff.
lint: ctest
  find cpp \( -name '*.cpp' -o -name '*.hpp' \) -print0 | xargs -0 clang-format --dry-run -Werror
  find cpp \( -name '*.cpp' -o -name '*.hpp' \) -print0 | xargs -0 cpplint --quiet
  clang-tidy -p build/cpp --quiet cpp/priwo/*/*.cpp
  clang-tidy -p build --quiet cpp/bindings/*.cpp
  ruff check src tests
  ruff format --check src tests

# Format C++ and Python sources in place.
@fmt:
  find cpp \( -name '*.cpp' -o -name '*.hpp' \) -print0 | xargs -0 clang-format -i
  ruff format src tests

# Build docs.
@docs:
    echo "Building docs for {{pkg}}..."
    sphinx-autobuild docs/source docs/build
