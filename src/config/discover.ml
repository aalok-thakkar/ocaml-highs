(* Build-time configuration for the highs library.
 *
 * HiGHS ships a pkg-config file (highs.pc), so we lean on that instead of
 * hand-rolled path detection. Runs on every platform where OCaml runs.
 *
 * Emits into ../ :
 *   c_flags.sexp          -I include dirs
 *   c_library_flags.sexp  -L lib dirs + -lhighs + rpath
 *
 * If HIGHS_CFLAGS or HIGHS_LIBS are set in the environment, they override
 * pkg-config's output. This is how CI or a custom build can point the
 * binding at a specific HiGHS install.
 *)

module C = Configurator.V1

let getenv k = try Some (Sys.getenv k) with Not_found -> None

let write_file file contents =
  let oc = open_out file in
  output_string oc contents;
  close_out oc

let sexp_list items = "(" ^ String.concat " " items ^ ")\n"

(* Add an rpath for each -L flag so we don't need DYLD_LIBRARY_PATH at
 * runtime on macOS or LD_LIBRARY_PATH on Linux. *)
let rpath_flags c libs =
  let sep = match C.ocaml_config_var c "system" with
    | Some "macosx" -> Some ","
    | Some s when String.length s >= 5 && String.sub s 0 5 = "linux" -> Some "="
    | _ -> None
  in
  match sep with
  | None -> []
  | Some sep ->
    libs
    |> List.filter_map (fun s ->
         if String.length s > 2 && String.sub s 0 2 = "-L"
         then Some ("-Wl,-rpath" ^ sep ^ String.sub s 2 (String.length s - 2))
         else None)

let min_version = "1.10.0"

let install_help = String.concat "\n" [
  "  Install HiGHS with your package manager:";
  "    macOS:          brew install highs";
  "    Debian/Ubuntu:  apt install libhighs-dev  (Debian 13+, Ubuntu 26.04+)";
  "    Fedora:         dnf install coin-or-HiGHS-devel";
  "    Arch:           pacman -S highs";
  "  or build it from https://github.com/ERGO-Code/HiGHS and add its";
  "  lib/pkgconfig directory to PKG_CONFIG_PATH.";
  "  To bypass pkg-config, set both HIGHS_CFLAGS and HIGHS_LIBS.";
]

(* Some packaged highs.pc files point at the packager's build tree; Debian
 * 13's gives -I/usr/debian/tmp/usr/include/highs. Drop -I and -L flags for
 * directories that do not exist. *)
let points_to_missing_dir flag =
  let n = String.length flag in
  n > 2
  && (String.sub flag 0 2 = "-I" || String.sub flag 0 2 = "-L")
  && not (Sys.file_exists (String.sub flag 2 (n - 2)))

let drop_missing_dirs flags = List.filter (fun f -> not (points_to_missing_dir f)) flags

let test_program = {|
#include "interfaces/highs_c_api.h"
int main(void) { return Highs_versionMajor() > 0 ? 0 : 1; }
|}

let compiles_and_links c cflags libs =
  C.c_test c test_program ~c_flags:cflags ~link_flags:libs

(* Where packaged HiGHS headers live when pkg-config's -I is wrong. *)
let fallback_include_dirs = [ "-I/usr/include/highs"; "-I/usr/local/include/highs" ]

let first_working_cflags c cflags libs =
  List.find_opt (fun extra -> compiles_and_links c (cflags @ [ extra ]) libs)
    fallback_include_dirs
  |> Option.map (fun extra -> cflags @ [ extra ])

let check_flags c cflags libs =
  if compiles_and_links c cflags libs then cflags
  else
    match first_working_cflags c cflags libs with
    | Some cflags -> cflags
    | None ->
      prerr_endline "ERROR: cannot compile and link a test program against HiGHS.";
      prerr_endline ("  cflags: " ^ String.concat " " cflags);
      prerr_endline ("  libs:   " ^ String.concat " " libs);
      prerr_endline install_help;
      exit 1

let split_ws s =
  String.split_on_char ' ' s |> List.filter (fun s -> s <> "")

let () =
  C.main ~name:"highs-discover" (fun c ->
    let cflags, libs =
      match getenv "HIGHS_CFLAGS", getenv "HIGHS_LIBS" with
      | Some cf, Some lb -> split_ws cf, split_ws lb
      | _ ->
        (match C.Pkg_config.get c with
         | None ->
           prerr_endline "ERROR: pkg-config not found on PATH.";
           prerr_endline install_help;
           exit 1
         | Some pc ->
           match C.Pkg_config.query_expr_err pc ~package:"highs"
                   ~expr:("highs >= " ^ min_version) with
           | Ok { cflags; libs } -> cflags, libs
           | Error msg ->
             prerr_endline
               ("ERROR: HiGHS " ^ min_version ^ " or later not found by pkg-config.");
             prerr_endline ("  pkg-config says: " ^ String.trim msg);
             prerr_endline install_help;
             exit 1)
    in
    let libs = drop_missing_dirs libs in
    let cflags = check_flags c (drop_missing_dirs cflags) libs in
    let rpaths = rpath_flags c libs in
    write_file "c_flags.sexp"         (sexp_list cflags);
    write_file "c_library_flags.sexp" (sexp_list (libs @ rpaths));
    prerr_endline
      (Printf.sprintf "configure: highs cflags=%s libs=%s"
         (String.concat " " cflags) (String.concat " " libs)))
