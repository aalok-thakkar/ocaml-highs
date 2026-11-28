# Contributing to highs

## Project layout

```
src/
├── config/discover.ml     pkg-config probe
├── config/dune
├── dune
├── highs.ml + .mli        pure records + solve
└── highs_stubs.c          direct calls into highs_c_api.h

test/                       alcotest suite (real HiGHS backend)
examples/                   lp.ml, knapsack.ml
docs/design.md              lifetime, marshalling, status mapping notes
opam/conf-highs/opam        conf package submitted to opam-repository
```

## Build

```sh
brew install highs                              # or: apt install libhighs-dev
opam install . --deps-only --with-test
dune build
dune runtest
dune exec examples/knapsack.exe
```

If HiGHS is not in a standard pkg-config location, add its
`lib/pkgconfig` directory to `PKG_CONFIG_PATH`, or set both:

```sh
export HIGHS_CFLAGS="-I/path/to/include/highs"
export HIGHS_LIBS="-L/path/to/lib -lhighs"
```

## API guardrails

The public API is functional. New features should keep that.

- Model-building functions are pure OCaml. They return a `constr`,
  `var`, or `model` value; they never touch HiGHS.
- The only function that talks to HiGHS is `solve` (and `write`, which
  builds a temporary handle just for `Highs_writeModel`).
- Do not expose the internal `Ffi.handle` type. It is intentionally
  private.

If you find yourself wanting a "builder that mutates in place",
consider whether the same shape can be expressed as
`{ model with constraints = Array.append ... }`.

## Adding a new HiGHS entry point

For any new binding:

1. **`src/highs_stubs.c`**: add a `CAMLprim value caml_highs_...`
   function that calls the HiGHS C API. Use `check_status` on any
   `HighsInt` return code, or `check_status_with_key` if the operation
   has an offending key or path worth surfacing in the error message.
2. **`src/highs.ml`**: declare an `external` inside the private `Ffi`
   module. Extend the public `solve` (or add a new pure function) so
   the FFI stays hidden.
3. **`src/highs.mli`**: document the new public function or record
   field.

If the HiGHS call takes an OCaml `int array` and needs `HighsInt*`, use
`alloc_hi_buf`. Remember to `caml_stat_free` the buffer.

## Testing

Every new feature gets at least one alcotest case in
`test/test_highs.ml`. Group by area:

- `constructors` for pure OCaml constructors
- `lp` / `mip` for solve behavior
- `status` for status outcomes
- `options` for option handling
- `file_io` for read/write
- `input` for model validation
- `counters` for iteration and node counts

## HiGHS version compatibility

The minimum supported HiGHS is 1.10. It appears in three places that
must agree: `min_version` in `src/config/discover.ml`, the
`--atleast-version` check in `opam/conf-highs/opam`, and the Linux CI
job that builds HiGHS from source. A binding that needs a newer entry
point raises the minimum in all three and in the CHANGELOG.

To test against a specific HiGHS release:

```sh
git clone --depth 1 --branch v1.10.0 https://github.com/ERGO-Code/HiGHS.git
cmake -S HiGHS -B HiGHS/build -DCMAKE_INSTALL_PREFIX=$PWD/highs-1.10 -DBUILD_SHARED_LIBS=ON
cmake --build HiGHS/build -j8 && cmake --install HiGHS/build
PKG_CONFIG_PATH=$PWD/highs-1.10/lib/pkgconfig dune runtest --build-dir=_build-1.10
```

## Commit style

[Conventional Commits](https://www.conventionalcommits.org/):
```
feat: bind Highs_passHessian for QP
fix(stubs): include option key in Solver_error message
docs: clarify functional-core / imperative-shell boundary
test: cover Warning status separately from Ok
```
