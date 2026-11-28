/* OCaml C stubs over HiGHS's public C API. The single opaque handle is a
 * void* wrapped in a custom block whose finalizer calls Highs_destroy.
 * HighsStatus Error return codes raise Highs.Solver_error, with the
 * offending option key or file path folded into the message when useful. */
#define CAML_NAME_SPACE
#include <caml/mlvalues.h>
#include <caml/alloc.h>
#include <caml/custom.h>
#include <caml/memory.h>
#include <caml/fail.h>
#include <caml/callback.h>

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#include "interfaces/highs_c_api.h"

/* -- Error raising --------------------------------------------------- */

static const value* solver_error_exn = NULL;

static void raise_solver_error(const char* msg) {
    if (solver_error_exn == NULL)
        solver_error_exn = caml_named_value("Highs.Solver_error");
    if (solver_error_exn == NULL) caml_failwith(msg);
    caml_raise_with_string(*solver_error_exn, msg);
}

static void check_status(HighsInt rc, const char* op) {
    if (rc == kHighsStatusError) raise_solver_error(op);
}

static void check_status_with_key(HighsInt rc, const char* op, const char* key) {
    if (rc != kHighsStatusError) return;
    char buf[256];
    snprintf(buf, sizeof(buf), "%s: %s", op, key ? key : "(null)");
    raise_solver_error(buf);
}

/* -- Handle custom block --------------------------------------------- */

static void hs_finalize(value v) {
    void* h = *((void**)Data_custom_val(v));
    if (h) Highs_destroy(h);
}

static struct custom_operations hs_ops = {
    "highs.handle",
    hs_finalize,
    custom_compare_default,
    custom_hash_default,
    custom_serialize_default,
    custom_deserialize_default,
    custom_compare_ext_default,
    custom_fixed_length_default
};

static value hs_alloc(void* h) {
    value v = caml_alloc_custom(&hs_ops, sizeof(void*), 0, 1);
    *((void**)Data_custom_val(v)) = h;
    return v;
}

static inline void* hs_get(value v) {
    return *((void**)Data_custom_val(v));
}

/* HighsInt is int or int64_t depending on how HiGHS was built. When
 * receiving an OCaml int array we allocate a converted buffer. */
static HighsInt* alloc_hi_buf(value v, int* out_n) {
    mlsize_t n = Wosize_val(v);
    *out_n = (int)n;
    if (n == 0) return NULL;
    HighsInt* buf = (HighsInt*)caml_stat_alloc(n * sizeof(HighsInt));
    for (mlsize_t i = 0; i < n; ++i) buf[i] = (HighsInt)Long_val(Field(v, i));
    return buf;
}

/* Float arrays are copied through Double_array_field and
 * Store_double_array_field, which work whether or not the compiler uses
 * flat float arrays. */
static double* alloc_double_buf(value v) {
    mlsize_t n = caml_array_length(v);
    if (n == 0) return NULL;
    double* buf = (double*)caml_stat_alloc(n * sizeof(double));
    for (mlsize_t i = 0; i < n; ++i) buf[i] = Double_array_field(v, i);
    return buf;
}

static void fill_nan(double* buf, mlsize_t n) {
    for (mlsize_t i = 0; i < n; ++i) buf[i] = NAN;
}

static value copy_double_buf(const double* buf, mlsize_t n) {
    CAMLparam0();
    CAMLlocal1(v);
    v = caml_alloc_float_array(n);
    for (mlsize_t i = 0; i < n; ++i) Store_double_array_field(v, i, buf[i]);
    CAMLreturn(v);
}

/* -- Version --------------------------------------------------------- */

CAMLprim value caml_highs_version       (value u) { (void)u; return caml_copy_string(Highs_version()); }
CAMLprim value caml_highs_version_major (value u) { (void)u; return Val_int((int)Highs_versionMajor()); }
CAMLprim value caml_highs_version_minor (value u) { (void)u; return Val_int((int)Highs_versionMinor()); }
CAMLprim value caml_highs_version_patch (value u) { (void)u; return Val_int((int)Highs_versionPatch()); }
CAMLprim value caml_highs_githash       (value u) { (void)u; return caml_copy_string(Highs_githash()); }

/* -- Lifecycle ------------------------------------------------------- */

CAMLprim value caml_highs_create(value unit) {
    CAMLparam1(unit);
    void* h = Highs_create();
    if (h == NULL) raise_solver_error("Highs.create: allocation failed");
    CAMLreturn(hs_alloc(h));
}

/* Free the HiGHS instance now instead of waiting for the GC. The finalizer
 * sees NULL afterwards and does nothing. */
CAMLprim value caml_highs_destroy(value v) {
    CAMLparam1(v);
    void* h = hs_get(v);
    if (h) {
        Highs_destroy(h);
        *((void**)Data_custom_val(v)) = NULL;
    }
    CAMLreturn(Val_unit);
}

/* -- Run ------------------------------------------------------------- */

CAMLprim value caml_highs_run(value v) {
    CAMLparam1(v);
    HighsInt rc = Highs_run(hs_get(v));
    CAMLreturn(Val_int((int)rc));
}

CAMLprim value caml_highs_get_model_status(value v) {
    CAMLparam1(v);
    CAMLreturn(Val_int((int)Highs_getModelStatus(hs_get(v))));
}

CAMLprim value caml_highs_get_objective_value(value v) {
    CAMLparam1(v);
    CAMLreturn(caml_copy_double(Highs_getObjectiveValue(hs_get(v))));
}

/* -- Bulk model loading --------------------------------------------- */

CAMLprim value caml_highs_pass_lp_bytecode(value* argv, int argn);

CAMLprim value caml_highs_pass_lp_native(
    value v_h, value v_sense, value v_offset,
    value v_cost, value v_col_l, value v_col_u,
    value v_row_l, value v_row_u,
    value v_a_start, value v_a_index, value v_a_value,
    value v_a_format)
{
    CAMLparam5(v_h, v_sense, v_offset, v_cost, v_col_l);
    CAMLxparam5(v_col_u, v_row_l, v_row_u, v_a_start, v_a_index);
    CAMLxparam2(v_a_value, v_a_format);

    int num_col = (int)caml_array_length(v_cost);
    int num_row = (int)caml_array_length(v_row_l);
    int a_start_n, a_index_n;
    HighsInt* a_start = alloc_hi_buf(v_a_start, &a_start_n);
    HighsInt* a_index = alloc_hi_buf(v_a_index, &a_index_n);
    (void)a_start_n;
    double* cost    = alloc_double_buf(v_cost);
    double* col_l   = alloc_double_buf(v_col_l);
    double* col_u   = alloc_double_buf(v_col_u);
    double* row_l   = alloc_double_buf(v_row_l);
    double* row_u   = alloc_double_buf(v_row_u);
    double* a_value = alloc_double_buf(v_a_value);

    HighsInt rc = Highs_passLp(
        hs_get(v_h),
        (HighsInt)num_col, (HighsInt)num_row, (HighsInt)a_index_n,
        (HighsInt)Int_val(v_a_format),
        (HighsInt)Int_val(v_sense),
        Double_val(v_offset),
        cost, col_l, col_u, row_l, row_u,
        a_start, a_index, a_value);

    caml_stat_free(a_start);
    caml_stat_free(a_index);
    caml_stat_free(cost);  caml_stat_free(col_l); caml_stat_free(col_u);
    caml_stat_free(row_l); caml_stat_free(row_u); caml_stat_free(a_value);
    check_status(rc, "Highs.pass_lp");
    CAMLreturn(Val_unit);
}

CAMLprim value caml_highs_pass_lp_bytecode(value* argv, int argn) {
    (void)argn;
    return caml_highs_pass_lp_native(
        argv[0], argv[1], argv[2], argv[3], argv[4],
        argv[5], argv[6], argv[7], argv[8], argv[9],
        argv[10], argv[11]);
}

CAMLprim value caml_highs_pass_mip_bytecode(value* argv, int argn);

CAMLprim value caml_highs_pass_mip_native(
    value v_h, value v_sense, value v_offset,
    value v_cost, value v_col_l, value v_col_u,
    value v_row_l, value v_row_u,
    value v_a_start, value v_a_index, value v_a_value,
    value v_a_format, value v_integ)
{
    CAMLparam5(v_h, v_sense, v_offset, v_cost, v_col_l);
    CAMLxparam5(v_col_u, v_row_l, v_row_u, v_a_start, v_a_index);
    CAMLxparam3(v_a_value, v_a_format, v_integ);

    int num_col = (int)caml_array_length(v_cost);
    int num_row = (int)caml_array_length(v_row_l);
    int a_start_n, a_index_n, integ_n;
    HighsInt* a_start = alloc_hi_buf(v_a_start, &a_start_n);
    HighsInt* a_index = alloc_hi_buf(v_a_index, &a_index_n);
    HighsInt* integ   = alloc_hi_buf(v_integ,   &integ_n);
    (void)a_start_n; (void)integ_n;
    double* cost    = alloc_double_buf(v_cost);
    double* col_l   = alloc_double_buf(v_col_l);
    double* col_u   = alloc_double_buf(v_col_u);
    double* row_l   = alloc_double_buf(v_row_l);
    double* row_u   = alloc_double_buf(v_row_u);
    double* a_value = alloc_double_buf(v_a_value);

    HighsInt rc = Highs_passMip(
        hs_get(v_h),
        (HighsInt)num_col, (HighsInt)num_row, (HighsInt)a_index_n,
        (HighsInt)Int_val(v_a_format),
        (HighsInt)Int_val(v_sense),
        Double_val(v_offset),
        cost, col_l, col_u, row_l, row_u,
        a_start, a_index, a_value,
        integ);

    caml_stat_free(a_start);
    caml_stat_free(a_index);
    caml_stat_free(integ);
    caml_stat_free(cost);  caml_stat_free(col_l); caml_stat_free(col_u);
    caml_stat_free(row_l); caml_stat_free(row_u); caml_stat_free(a_value);
    check_status(rc, "Highs.pass_mip");
    CAMLreturn(Val_unit);
}

CAMLprim value caml_highs_pass_mip_bytecode(value* argv, int argn) {
    (void)argn;
    return caml_highs_pass_mip_native(
        argv[0], argv[1], argv[2], argv[3], argv[4],
        argv[5], argv[6], argv[7], argv[8], argv[9],
        argv[10], argv[11], argv[12]);
}

/* -- Options -------------------------------------------------------- */

CAMLprim value caml_highs_set_bool_option(value v_h, value v_key, value v_val) {
    CAMLparam3(v_h, v_key, v_val);
    const char* key = String_val(v_key);
    check_status_with_key(
        Highs_setBoolOptionValue(hs_get(v_h), key, (HighsInt)Bool_val(v_val)),
        "set option (bool)", key);
    CAMLreturn(Val_unit);
}
CAMLprim value caml_highs_set_int_option(value v_h, value v_key, value v_val) {
    CAMLparam3(v_h, v_key, v_val);
    const char* key = String_val(v_key);
    check_status_with_key(
        Highs_setIntOptionValue(hs_get(v_h), key, (HighsInt)Long_val(v_val)),
        "set option (int)", key);
    CAMLreturn(Val_unit);
}
CAMLprim value caml_highs_set_double_option(value v_h, value v_key, value v_val) {
    CAMLparam3(v_h, v_key, v_val);
    const char* key = String_val(v_key);
    check_status_with_key(
        Highs_setDoubleOptionValue(hs_get(v_h), key, Double_val(v_val)),
        "set option (double)", key);
    CAMLreturn(Val_unit);
}
CAMLprim value caml_highs_set_string_option(value v_h, value v_key, value v_val) {
    CAMLparam3(v_h, v_key, v_val);
    const char* key = String_val(v_key);
    check_status_with_key(
        Highs_setStringOptionValue(hs_get(v_h), key, String_val(v_val)),
        "set option (string)", key);
    CAMLreturn(Val_unit);
}

/* -- Solution -------------------------------------------------------- */

CAMLprim value caml_highs_get_solution(value v_h) {
    CAMLparam1(v_h);
    CAMLlocal5(tuple, v_cv, v_cd, v_rv, v_rd);
    void* h = hs_get(v_h);
    mlsize_t nc = (mlsize_t)Highs_getNumCol(h);
    mlsize_t nr = (mlsize_t)Highs_getNumRow(h);
    /* One buffer, four slices: col values, col duals, row values, row duals. */
    double* buf = (double*)caml_stat_alloc((2 * nc + 2 * nr + 1) * sizeof(double));
    /* HiGHS 1.15 and earlier fill the arrays with zeros when there is no
     * solution; 1.16 returns an error. Either way, report NaN for the part
     * (primal or dual) HiGHS says it has no solution for. */
    HighsInt primal = kHighsSolutionStatusNone, dual = kHighsSolutionStatusNone;
    if (Highs_getSolution(h, buf, buf + nc, buf + 2 * nc, buf + 2 * nc + nr)
        != kHighsStatusError) {
        Highs_getIntInfoValue(h, "primal_solution_status", &primal);
        Highs_getIntInfoValue(h, "dual_solution_status", &dual);
    }
    if (primal == kHighsSolutionStatusNone) {
        fill_nan(buf, nc);                  /* column values */
        fill_nan(buf + 2 * nc, nr);         /* row values */
    }
    if (dual == kHighsSolutionStatusNone) {
        fill_nan(buf + nc, nc);             /* column duals */
        fill_nan(buf + 2 * nc + nr, nr);    /* row duals */
    }
    v_cv = copy_double_buf(buf, nc);
    v_cd = copy_double_buf(buf + nc, nc);
    v_rv = copy_double_buf(buf + 2 * nc, nr);
    v_rd = copy_double_buf(buf + 2 * nc + nr, nr);
    caml_stat_free(buf);
    tuple = caml_alloc(4, 0);
    Store_field(tuple, 0, v_cv);
    Store_field(tuple, 1, v_cd);
    Store_field(tuple, 2, v_rv);
    Store_field(tuple, 3, v_rd);
    CAMLreturn(tuple);
}

/* -- Names ---------------------------------------------------------- */

/* Empty names are skipped; HiGHS then generates names when writing. */
CAMLprim value caml_highs_pass_names(value v_h, value v_model,
                                     value v_cols, value v_rows) {
    CAMLparam4(v_h, v_model, v_cols, v_rows);
    void* h = hs_get(v_h);
    if (caml_string_length(v_model) > 0)
        check_status(Highs_passModelName(h, String_val(v_model)),
                     "Highs.pass_names (model)");
    for (mlsize_t i = 0; i < Wosize_val(v_cols); ++i) {
        value n = Field(v_cols, i);
        if (caml_string_length(n) > 0)
            check_status_with_key(Highs_passColName(h, (HighsInt)i, String_val(n)),
                                  "Highs.pass_names (variable)", String_val(n));
    }
    for (mlsize_t i = 0; i < Wosize_val(v_rows); ++i) {
        value n = Field(v_rows, i);
        if (caml_string_length(n) > 0)
            check_status_with_key(Highs_passRowName(h, (HighsInt)i, String_val(n)),
                                  "Highs.pass_names (constraint)", String_val(n));
    }
    CAMLreturn(Val_unit);
}

/* -- Info values ---------------------------------------------------- */

CAMLprim value caml_highs_get_int_info(value v_h, value v_key) {
    CAMLparam2(v_h, v_key);
    HighsInt out = 0;
    check_status(
        Highs_getIntInfoValue(hs_get(v_h), String_val(v_key), &out),
        "Highs.int_info");
    CAMLreturn(caml_copy_int64((int64_t)out));
}

CAMLprim value caml_highs_get_int64_info(value v_h, value v_key) {
    CAMLparam2(v_h, v_key);
    int64_t out = 0;
    check_status(
        Highs_getInt64InfoValue(hs_get(v_h), String_val(v_key), &out),
        "Highs.int64_info");
    CAMLreturn(caml_copy_int64(out));
}

/* -- File I/O ------------------------------------------------------- */

CAMLprim value caml_highs_write_model(value v_h, value v_path) {
    CAMLparam2(v_h, v_path);
    const char* path = String_val(v_path);
    check_status_with_key(Highs_writeModel(hs_get(v_h), path),
                          "write model", path);
    CAMLreturn(Val_unit);
}
