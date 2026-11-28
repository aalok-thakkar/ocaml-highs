(lang dune 3.0)
(name highs)
(version 0.1.1)

(generate_opam_files true)
(implicit_transitive_deps false)

(source (github aalok-thakkar/ocaml-highs))
(license MIT)
(authors "Aalok Thakkar")
(maintainers "Aalok Thakkar <thakkar@ashoka.edu.in>")
(documentation "https://aalok-thakkar.github.io/ocaml-highs")

(package
 (name highs)
 (synopsis
   "OCaml bindings for the HiGHS linear and mixed-integer optimization solver")
 (description
   "Bindings to the C API of HiGHS (https://highs.dev), the open-source \
linear and mixed-integer programming solver. A model is an immutable OCaml \
value: variables (continuous, integer, binary, semi-continuous, \
semi-integer), linear constraints, and a linear objective. Highs.solve \
passes it to HiGHS and returns the status, objective, primal and dual values, \
and iteration counts. Solver options are typed, with an escape hatch for any \
HiGHS option by name. Models can be written to MPS or LP files.\n\
\n\
Quadratic objectives, callbacks and reading model files are not bound yet.\n\
\n\
Requires HiGHS 1.10 or later, found through pkg-config (see conf-highs).")
 (depends
  (ocaml (>= 4.14))
  (dune-configurator (>= 3.13))
  conf-highs
  (conf-pkg-config :build)
  (alcotest (and (>= 1.5) :with-test))
  (odoc :with-doc))
 (tags
  ("optimization"
   "solver"
   "linear-programming"
   "mixed-integer-programming"
   "operations-research"
   "milp"
   "lp"
   "highs")))
