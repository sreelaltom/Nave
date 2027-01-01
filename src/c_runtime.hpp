// C backend runtime and dependency-ordered type declarations.
string c_runtime() {
    return R"NAVE(
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

typedef struct n_allocation { struct n_allocation *next; } n_allocation;
static n_allocation *n_allocations = NULL;
static void *n_alloc(size_t size) {
    n_allocation *a = (n_allocation *)malloc(sizeof(n_allocation) + size);
    if (!a) { fputs("nave: allocation failed\n", stderr); exit(1); }
    a->next = n_allocations;
    n_allocations = a;
    return a + 1;
}
static void n_cleanup(void) {
    while (n_allocations) {
        n_allocation *next = n_allocations->next;
        free(n_allocations);
        n_allocations = next;
    }
}
static long long n_text_size(const char *text) {
    long long count = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        if ((*p & 0xc0) != 0x80) ++count;
    return count;
}
static const char *n_concat(const char *a, const char *b) {
    size_t x = strlen(a), y = strlen(b);
    char *s = (char *)n_alloc(x + y + 1);
    memcpy(s,a,x);
    memcpy(s+x,b,y+1);
    return s;
}
static void n_print_p_Int(long long x) { printf("%lld",x); }
static void n_print_p_Decimal(double x) { printf("%.17g",x); }
static void n_print_p_Bool(int x) { fputs(x ? "true" : "false",stdout); }
static void n_print_p_Text(const char *x) { fputs(x,stdout); }
)NAVE";
}
struct TypeEmitter {
    Program &p;
    std::set<string> active, done;
    string code;

    void emit(const string &t) {
        if (primitive(t) || done.count(t)) return;
        if (!active.insert(t).second) throw Error("recursive value types are not supported: " + t);
        if (list_type(t)) {
            string elem = element_type(t);
            emit(elem);
            string name = ctype(t), tag = mangle(t), e = "n_elem_" + tag;
            code += "typedef " + ctype(elem) + " " + e + ";\n";
            code += "typedef struct { long long len; " + e + " *data; } " + name + ";\n";
            code += "static " + name + " n_make_" + tag + "(long long len, const " + e + " *items) {\n";
            code += "    " + name + " r; r.len = len; r.data = NULL;\n";
            code += "    if (len) { r.data = (" + e + " *)n_alloc((size_t)len * sizeof(" + e + ")); ";
            code += "memcpy(r.data, items, (size_t)len * sizeof(" + e + ")); } return r;\n}\n";
            code += "static " + e + " n_idx_" + tag + "(" + name + " x, long long i, const char *location) {\n";
            code += "    if (i < 0 || i >= x.len) { fprintf(stderr, \"nave:%s: list index out of bounds\\n\", location); exit(1); }\n";
            code += "    return x.data[i];\n}\n";
            if (t == "List[Text]") {
                code += "static const char *n_join_text(" + name + " x, const char *sep) {\n";
                code += "    size_t n = 0, s = strlen(sep);\n";
                code += "    for (long long i=0; i<x.len; ++i) n += strlen(x.data[i]) + (i ? s : 0);\n";
                code += "    char *out = (char *)n_alloc(n+1), *p = out;\n";
                code += "    for (long long i=0; i<x.len; ++i) {\n";
                code += "        if (i) { memcpy(p,sep,s); p += s; }\n";
                code += "        size_t len = strlen(x.data[i]); memcpy(p,x.data[i],len); p += len;\n";
                code += "    } *p = 0; return out;\n}\n";
            }
            code += "static void n_print_" + tag + "(" + name + " x) {\n";
            code += "    putchar('['); for (long long i=0; i<x.len; ++i) { if (i) fputs(\", \",stdout); ";
            code += "n_print_" + mangle(elem) + "(x.data[i]); } putchar(']');\n}\n";
        } else {
            const Record &r = p.records.at(t);
            for (const auto &field : r.fields) emit(field.second);
            code += "typedef struct {\n";
            for (const auto &field : r.fields)
                code += "    " + ctype(field.second) + " f_" + field.first + ";\n";
            code += "} " + ctype(t) + ";\n";
            code += "static void n_print_" + mangle(t) + "(" + ctype(t) + " x) {\n    putchar('{');\n";
            for (size_t i = 0; i < r.fields.size(); ++i) {
                const auto &field = r.fields[i];
                code += "    fputs(" + c_text((i ? ", " : "") + field.first + ": ") + ",stdout); ";
                code += "n_print_" + mangle(field.second) + "(x.f_" + field.first + ");\n";
            }
            code += "    putchar('}');\n}\n";
        }
        active.erase(t);
        done.insert(t);
    }
    string emit_all() {
        // Validate and declare all records, including unused ones.
        for (const auto &record : p.records) emit(record.first);
        for (const auto &type : p.used_types) emit(type);
        return c_runtime() + code;
    }
};
