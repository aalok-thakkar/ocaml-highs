# highs

[![opam](https://img.shields.io/badge/opam-highs-blue)](https://ocaml.org/p/highs)
[![CI](https://img.shields.io/github/actions/workflow/status/aalok-thakkar/ocaml-highs/ci.yml?branch=main)](https://github.com/aalok-thakkar/ocaml-highs/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Documentation](https://img.shields.io/badge/docs-online-blue)](https://aalok-thakkar.github.io/ocaml-highs)

OCaml bindings for **[HiGHS](https://highs.dev)**, the open-source linear
and mixed-integer programming solver from the University of Edinburgh.

A model is an immutable OCaml value. `Highs.solve` hands it to HiGHS and
returns a solution record; nothing else in the API touches the solver.

```ocaml
open Highs

let m =
  model ~sense:Minimize
    ~vars:[|
      continuous ~name:"bread" ~cost:0.5 ();
      continuous ~name:"milk"  ~cost:0.3 ();
      continuous ~name:"meat"  ~cost:0.7 ();
    |]
    ~constraints:[|
      geq ~name:"protein" ~terms:[(4.0, 0); (8.0, 1); (20.0, 2)] ~rhs:50.0 ();
      geq ~name:"calcium" ~terms:[(2.0, 0); (12.0, 1); (3.0, 2)] ~rhs:30.0 ();
    |]
    ()

let () =
  let sol = solve m in
  match sol.status with
  | Optimal ->
    Printf.printf "cost = %.4f\n" sol.objective;
    Array.iteri (Printf.printf "  x[%d] = %f\n") sol.values
  | s -> Printf.printf "no optimum: %s\n" (status_to_string s)
```

## Features

- **Modeling.** Continuous, integer, binary, semi-continuous and
  semi-integer variables; equality, inequality and range constraints;
  linear objective with a constant offset; minimize or maximize.
- **Results.** Status, objective, primal and dual values for variables and
  constraints, simplex iteration and branch-and-bound node counts.
- **Options.** Typed fields for time limit, MIP gap, threads, logging,
  LP algorithm, presolve and parallelism, plus any other HiGHS option by
  name.
- **Files.** Write a model to LP or MPS format, with your variable and
  constraint names.
- **Errors.** Rejected options, bad variable indices and unwritable files
  raise `Solver_error` with a message naming the key, constraint or path.
  Infeasible and unbounded models are statuses, not exceptions.

See [Not yet bound](#not-yet-bound) for what is missing.

## Status

| Aspect          | State                                               |
| --------------- | --------------------------------------------------- |
| HiGHS versions  | 1.10 or later; tested with 1.10, 1.11, 1.15, 1.16   |
| Tests           | 22 alcotest cases                                   |
| Tested on       | macOS arm64 (local); Linux and macOS in CI          |
| OCaml           | 4.14 or later                                       |
| API stability   | 0.1.1, pre-1.0; expect additions                    |

## Installation

```sh
opam install highs
```

HiGHS itself must be installed on the system. opam installs it through
the `conf-highs` package where your system's package manager has a recent
enough version:

| System                       | Package               |
| ---------------------------- | --------------------- |
| macOS (Homebrew)             | `highs`               |
| macOS (MacPorts)             | `HiGHS`               |
| Debian 13+, Ubuntu 26.04+    | `libhighs-dev`        |
| Fedora                       | `coin-or-HiGHS-devel` |
| Arch                         | `highs`               |
| FreeBSD                      | `coin-or-highs`       |
| NixOS                        | `highs`               |

Elsewhere (Debian 12, Ubuntu 24.04 and older, Alpine, openSUSE), build
HiGHS from [source](https://github.com/ERGO-Code/HiGHS) with
`-DBUILD_SHARED_LIBS=ON` and put its `lib/pkgconfig` directory on
`PKG_CONFIG_PATH`.

The build finds HiGHS through pkg-config. To bypass pkg-config, set both
variables:

```sh
export HIGHS_CFLAGS="-I/path/to/include/highs"
export HIGHS_LIBS="-L/path/to/lib -lhighs"
```

## API tour

### Variables

```ocaml
val var        : ?name:string -> ?kind:var_kind -> ?lower:float -> ?upper:float -> ?cost:float -> unit -> var
val continuous : ?name:string -> ?lower:float -> ?upper:float -> ?cost:float -> unit -> var
val integer    : ?name:string -> ?lower:float -> ?upper:float -> ?cost:float -> unit -> var
val binary     : ?name:string -> ?cost:float -> unit -> var
```

`var_kind` is `Continuous | Integer | Binary | Semi_continuous |
Semi_integer`. Bounds default to `[0, infinity)`; use `neg_infinity` for
a free variable. `binary ()` is an integer variable with bounds `[0, 1]`.

### Constraints

A constraint is a list of terms plus bounds. A term `(c, i)` means
"`c` times variable `i`", where `i` is the variable's position in the
model's `vars` array. Each variable may appear at most once per
constraint.

```ocaml
val eq    : ?name:string -> terms:term list -> rhs:float -> unit -> constr
val leq   : ?name:string -> terms:term list -> rhs:float -> unit -> constr
val geq   : ?name:string -> terms:term list -> rhs:float -> unit -> constr
val range : ?name:string -> terms:term list -> lower:float -> upper:float -> unit -> constr
```

### Model

```ocaml
val model :
  ?name:string ->
  ?sense:sense ->                    (* Minimize | Maximize, default Minimize *)
  ?offset:float ->                   (* constant added to the objective *)
  vars:var array ->
  constraints:constr array ->
  unit -> model
```

Models are plain records, so `{ m with constraints = Array.append ... }`
builds a variant of an existing model.

### Options

```ocaml
type options = {
  time_limit : float option;         (* seconds *)
  mip_gap    : float option;         (* relative MIP gap tolerance *)
  threads    : int option;
  output     : bool;                 (* HiGHS's own log *)
  solver     : solver;               (* Simplex | Ipm | Pdlp | Auto *)
  presolve   : toggle;               (* On | Off | Auto *)
  parallel   : toggle;
  extra      : (string * option_value) list;  (* any HiGHS option by name *)
}
```

```ocaml
let opts = { default_options with
  time_limit = Some 60.0;
  mip_gap    = Some 1e-4;
  extra      = [ ("random_seed", Int 42);
                 ("primal_feasibility_tolerance", Float 1e-7) ];
}
```

An unknown option name raises `Solver_error` naming the key.

### Solve

```ocaml
val solve : ?options:options -> model -> solution

type solution = {
  status : status;
  objective : float;
  values : float array;              (* one per variable *)
  duals : float array;               (* reduced cost per variable *)
  row_values : float array;          (* one per constraint *)
  row_duals : float array;           (* one per constraint *)
  simplex_iterations : int64;
  mip_nodes : int64;                 (* -1 for a model without integer variables *)
}
```

`status` is `Optimal | Infeasible | Unbounded | Unbounded_or_infeasible |
Time_limit | Iteration_limit | Model_error | Interrupted | Not_solved |
Other of string`.

When HiGHS has no primal solution (an infeasible model, or a MIP stopped
before finding a feasible point), `values` and `row_values` are `nan`;
likewise the duals when there is no dual solution.

Each call creates a HiGHS instance and frees it before returning.

### Writing files

```ocaml
val write : model -> string -> unit   (* path must end in .lp or .mps *)
```

## Error handling

`Solver_error` is raised for problems with the input, never for the
outcome of a solve:

```ocaml
match Highs.solve m with
| { status = Highs.Optimal; objective; _ } ->
  Printf.printf "optimum %g\n" objective
| { status; _ } ->
  Printf.printf "no optimum: %s\n" (Highs.status_to_string status)
| exception Highs.Solver_error msg ->
  Printf.eprintf "bad model or option: %s\n" msg
```

It is raised when HiGHS rejects an option (unknown name or bad value),
when a term refers to a variable index outside the model or repeats a
variable within one constraint, and when `write` cannot write the file.
Infeasible, unbounded and time-limited solves come back as a `status`.

## Examples

- [`examples/lp.ml`](examples/lp.ml): diet LP with three foods,
  optimum 1.7917.
- [`examples/knapsack.ml`](examples/knapsack.ml): 10-item 0/1 knapsack
  MIP, optimum 309.

```sh
dune exec examples/lp.exe
dune exec examples/knapsack.exe
```

## Documentation

- [API reference (odoc)](https://aalok-thakkar.github.io/ocaml-highs)
- [Design notes](docs/design.md): handle lifetime, marshalling, status
  mapping, names, minimum HiGHS version.
- [Changelog](CHANGELOG.md)
- [Contributing guide](CONTRIBUTING.md)

## Not yet bound

- Quadratic objectives (`Highs_passHessian`).
- Callbacks.
- Reading LP/MPS files into a `model`.
- Basis input and output, warm starts.
- Cut pools and the presolved model.

## Contributing

See [`CONTRIBUTING.md`](CONTRIBUTING.md).

## License

MIT for these bindings. HiGHS is also MIT.
