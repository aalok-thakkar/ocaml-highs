# Design notes

## Three-layer stack

```
user code (pure OCaml)
   │
   │  builds a value of type [Highs.model]
   ▼
Highs.solve                            the only side-effect
   │  encodes model into HiGHS arrays
   ▼
highs_stubs.c                          OCaml C stubs
   │  direct calls to the HiGHS C API
   ▼
libhighs                               MIT-licensed C++ solver
```

Because HiGHS ships a documented C API (`interfaces/highs_c_api.h`),
this binding needs no intermediate `extern "C"` shim. Compare with
[ocaml-hexaly], where the underlying solver is C++-only and a fourth
layer bridges the C++ classes to a C ABI.

[ocaml-hexaly]: https://github.com/aalok-thakkar/ocaml-hexaly

## Functional core, imperative shell

HiGHS itself is stateful: a `Highs*` handle mutates as you add columns,
set options, and run. The OCaml binding hides all of that. From the
user's perspective:

- Everything you build with `var`, `continuous`, `integer`, `binary`,
  `eq`, `leq`, `geq`, `range`, `model`, `default_options` is a pure
  record.
- `solve : ?options:options -> model -> solution` allocates a handle,
  encodes the model, runs the solver, reads back the answer, and
  releases the handle before returning. `write` does the same up to
  `Highs_writeModel`. These are the only two functions with side
  effects.

The internal encoding function in `highs.ml` walks the constraints once
to compute the total number of non-zeros, then a second time to fill
the CSR arrays HiGHS expects (`a_start`, `a_index`, `a_value`). Both
passes run before HiGHS touches the data.

## Why an immutable model is the right default

- **Composable.** Two functions that each produce a `model` can be
  glued together with `{ m with constraints = Array.append ... }`
  without any risk of double-mutation.
- **Testable.** The encoder is a pure function from `model` to
  `(a_start, a_index, a_value)`. You can write property-based tests
  for it without a HiGHS handle.
- **Debuggable.** A `model` is a value you can print, compare, save to
  disk, or pass around freely.
- **Reproducible.** `solve m` is referentially transparent modulo
  solver options that affect randomness (`random_seed`).

The trade-off is peak memory: for a large model, the immutable
`vars` and `constraints` arrays live alongside HiGHS's own arrays during
`solve`. If you have a 10M-variable LP, that is real memory pressure.
For any model that fits comfortably in RAM twice, this design is
worth it.

## Handle lifetime

The HiGHS handle is a `void*` wrapped in an OCaml custom block. `solve`
and `write` call `Highs_destroy` through `Fun.protect ~finally`, so the
HiGHS instance (and its copy of the model) is freed when the call
returns or raises; the stub then stores `NULL` in the block. The
block's finalizer calls `Highs_destroy` only if the pointer is still
set, which cannot happen through the public API.

## HighsInt marshalling

HiGHS builds with either `int` or `int64_t` as `HighsInt` (compile-time
`HIGHSINT64` switch). Homebrew and Debian builds use `int`. Our C
stubs include `highs_c_api.h` so they see whichever type the local
HiGHS install was built with.

When we pass an OCaml `int array` to a HiGHS function that expects
`HighsInt*`, we allocate a converted buffer with `caml_stat_alloc` and
free it after the call. This is the price for supporting both build
flavors transparently.

## Float array marshalling

The stubs copy each `float array` into a C buffer with
`Double_array_field` before passing it to HiGHS, and build result arrays
with `caml_alloc_float_array` and `Store_double_array_field`. These
macros work whether or not the compiler uses flat float arrays (opam CI
tests both), so the stubs never cast an OCaml array to `double*`. The
copy is one pass over the data; HiGHS makes its own copy of the model
anyway.

## Status mapping

HiGHS has two enums: `HighsStatus` (Ok / Warning / Error) for
individual call outcomes, and `HighsModelStatus` for the outcome of a
solve. An `Error` from option setup, model loading or file writing
raises `Solver_error`. The return code of `Highs_run` is ignored: a
failed solve shows up in the model status, which maps to
`Highs.status`. Load, presolve, solve and postsolve errors map to
`Model_error`; an empty model maps to `Not_solved`. The rare values
(`ObjectiveBound`, `ObjectiveTarget`, `Unknown`, `SolutionLimit`,
`MemoryLimit`) map to `Other of string`.

When there is no solution, HiGHS 1.15 and earlier fill the arrays from
`Highs_getSolution` with zeros, and 1.16 returns an error. The stub reads
`primal_solution_status` and `dual_solution_status` and replaces the
primal or dual arrays with NaN when the status is "none", so every
version reports the same thing.

## Input checks

HiGHS rejects a matrix with an out-of-range or repeated index, but only
with a bare error code. `pass_model` checks every term first and raises
`Solver_error` naming the constraint and the index.

## Names

Variable, constraint and model names are passed with
`Highs_passColName`, `Highs_passRowName` and `Highs_passModelName`.
Empty names are skipped, and HiGHS makes up a name for each unnamed
variable or constraint when writing. If names are duplicated or contain
characters the file format does not allow (such as spaces), HiGHS
replaces every name of that kind with a generated one (`c0`, `r0`, ...).
Neither case is an error.

## Options: typed common, untyped extras

Common options have typed fields on the `options` record. Anything else
goes through `extra`, a `(string * option_value) list`. This is the
smallest total API surface that covers HiGHS's option catalog without
locking us into changes when HiGHS adds new options.

The C stub includes the offending option name in the raised
`Solver_error` message on failure, so a typo (`"threds"` instead of
`"threads"`) reports itself clearly.

## Build configuration

`src/config/discover.ml` asks pkg-config for `highs >= 1.10.0`, unless
both `HIGHS_CFLAGS` and `HIGHS_LIBS` are set. Packaged `highs.pc` files
are not always right: Debian 13's points at the packager's build
directory (`-I/usr/debian/tmp/usr/include/highs`). So the configurator
drops `-I`/`-L` flags for directories that do not exist, compiles and
links a test program that includes `interfaces/highs_c_api.h`, and if
that fails retries with `-I/usr/include/highs` and
`-I/usr/local/include/highs`. It adds an rpath for each remaining `-L`
directory so the library is found at run time without
`LD_LIBRARY_PATH`.

## Minimum HiGHS version

1.10. The test suite passes against 1.10.0, 1.11.0, 1.15.1 and 1.16.0, and CI
builds 1.10.0 from source on Linux. The configurator checks the version
through pkg-config, and so does the `conf-highs` opam package.

## What's not bound in 0.1

- **QP.** `Highs_passHessian` and friends. Straightforward extension.
- **Callbacks.** Would need a trampoline that acquires the OCaml
  runtime lock; see ocaml-hexaly for the pattern.
- **`read : string -> model`.** Reading an MPS/LP file into a pure
  `model` value requires walking HiGHS's `getCols` / `getRows` after
  `readModel`. Doable, not yet done. `write` works because writing is
  a straight-through call.
- **Basis I/O**, **cutpool exposure**, **presolve/postsolve details**.
