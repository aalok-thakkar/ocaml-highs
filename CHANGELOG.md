# Changelog

All notable changes to `highs` will be documented in this file.
Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/);
this project uses [semantic versioning](https://semver.org/spec/v2.0.0.html).

## [0.1.1] - unreleased

First release on opam. Bug fixes and packaging; no changes to types or
signatures.

### Fixed
- `simplex_iterations` was always 0: it was read as an int64 info value,
  but HiGHS stores it as an int.
- Variable, constraint and model names were never passed to HiGHS, so
  `write` produced files with generated names (`c0`, `r0`, ...).
- `write` printed the HiGHS banner and warnings to stdout.
- `solve` and `write` now free the HiGHS instance before returning,
  including on exceptions, instead of leaving it to the GC.
- A term with an out-of-range or repeated variable index raised
  `Solver_error "Highs.pass_lp"`. The message now names the constraint
  and the index.
- HiGHS's memory-limit status maps to `Other "memory_limit"`.
- `solve` raised `Solver_error "Highs.solution"` on an infeasible model
  with HiGHS 1.16, which reports an error when there is no solution to
  return. With 1.15 and earlier the arrays came back as zeros. Now, on
  every version, primal (or dual) arrays are `nan` when HiGHS has no
  primal (or dual) solution.

### Changed
- Minimum HiGHS version lowered from 1.11 to 1.10, which adds Debian 13.
  Tested with 1.10, 1.11, 1.15 and 1.16. The build checks the version
  and lists install commands when HiGHS is missing or too old.
- The build test-compiles against the flags pkg-config reports, drops
  flags for directories that do not exist, and falls back to
  `/usr/include/highs`. Debian 13's `highs.pc` points at the packager's
  build directory, so the build failed there.
- System dependency moved to a `conf-highs` package with depexts for
  Homebrew, MacPorts, Debian/Ubuntu, Fedora, Arch, FreeBSD, NixOS and
  Gentoo. The old Homebrew depext never matched.
- Float arrays are copied with the runtime's `Double_array_field`
  macros instead of being cast to `double*`, so the bindings also work
  on compilers configured without flat float arrays.
- opam metadata: maintainer email, `dune-configurator >= 3.13`,
  `x-maintenance-intent`, description rewritten to match the API.
- CI builds against HiGHS 1.10 on Linux and publishes the API docs.

## [0.1.0] - 2026-09-23

First release. Functional binding to HiGHS 1.15 (also tested on 1.11).

### Added

- Pure model type built from immutable records: `var`, `term`,
  `constr`, `model`, and pure constructors (`continuous`, `integer`,
  `binary`, `eq`, `leq`, `geq`, `range`, `model`).
- `solve : ?options:options -> model -> solution` as the sole
  side-effecting entry point.
- `options` record with typed fields for `time_limit`, `mip_gap`,
  `threads`, `output`, `solver`, `presolve`, `parallel`, plus an
  `extra : (string * option_value) list` escape hatch for any HiGHS
  option keyed by name.
- `status` variant covering the useful `HighsModelStatus` values
  (`Optimal`, `Infeasible`, `Unbounded`, `Unbounded_or_infeasible`,
  `Time_limit`, `Iteration_limit`, `Model_error`, `Interrupted`,
  `Not_solved`), with `Other of string` for the rare ones.
- Solution record with primal + dual values per variable and per
  constraint, plus `simplex_iterations` and `mip_nodes` counters.
- `Solver_error of string` with the offending option name or file
  path included in the message.
- `write : model -> string -> unit` for MPS / LP file export.
- `Version` module.
- Portable build via `dune-configurator` + `pkg-config`, with
  `HIGHS_CFLAGS` / `HIGHS_LIBS` environment overrides.
- opam depexts for homebrew (`highs`), Debian (`libhighs-dev`), Arch
  (`highs`), and NixOS (`highs`).
- 19 alcotest cases across version, constructors, LP, MIP, status
  outcomes, options (including extras escape hatch and unknown-key
  error surfacing), file I/O, and a 200-solve GC stress loop.
- Two worked examples: diet LP (optimum 1.7917), 10-item knapsack
  MIP (optimum 309).

### Known limitations

- No quadratic programming (`Highs_passHessian` family).
- No callbacks.
- No `read : string -> model` (reading MPS/LP into a pure model).
  `write` works because it is a straight-through call.
- No cutpool, basis I/O, or presolve/postsolve pipeline exposure.
- Tested on HiGHS 1.11 and 1.15.
