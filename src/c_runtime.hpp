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
static long long n_div(long long a, long long b, const char *location) {
    if (!b) { fprintf(stderr, "nave:%s: division by zero\n", location); exit(1); }
    return b == -1 ? -a : a / b;
}
static long long n_mod(long long a, long long b, const char *location) {
    if (!b) { fprintf(stderr, "nave:%s: division by zero\n", location); exit(1); }
    return b == -1 ? 0 : a % b;
}
static long long n_to_int(double x, const char *location) {
    if (!(x >= -9223372036854775808.0 && x < 9223372036854775808.0)) {
        fprintf(stderr, "nave:%s: Decimal outside Int range\n", location); exit(1);
    }
    return (long long)x;
}
static const char *n_copy_text(const char *text, size_t size) {
    char *s = (char *)n_alloc(size + 1);
    memcpy(s,text,size);
    s[size] = 0;
    return s;
}
static const char *n_text_Int(long long x) {
    char s[32]; int n = snprintf(s,sizeof(s),"%lld",x);
    return n_copy_text(s,(size_t)n);
}
static const char *n_text_Decimal(double x) {
    char s[32]; int n = snprintf(s,sizeof(s),"%.17g",x);
    return n_copy_text(s,(size_t)n);
}
static const char *n_text_Bool(int x) { return x ? "true" : "false"; }
static const char *n_text_fixed(double x, long long places, const char *location) {
    if (places < 0 || places > 100) {
        fprintf(stderr, "nave:%s: decimal places must be 0 to 100\n", location); exit(1);
    }
    char s[512]; int n = snprintf(s,sizeof(s),"%.*f",(int)places,x);
    return n_copy_text(s,(size_t)n);
}
// List elements follow this header. Appending to a list whose length equals
// used extends the shared buffer. Older lists keep their own shorter length.
typedef struct { long long used, capacity; } n_buffer;
static void *n_list_alloc(long long used, long long capacity, size_t element) {
    n_buffer *b = (n_buffer *)n_alloc(sizeof(n_buffer) + (size_t)capacity * element);
    b->used = used; b->capacity = capacity;
    return b + 1;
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
        if (!active.insert(t).second) {
            string record = t;
            while (list_type(record)) record = element_type(record);
            fail(p.records.at(record).line,"record " + record + " cannot contain itself");
        }
        if (list_type(t)) {
            string elem = element_type(t);
            emit(elem);
            string name = ctype(t), tag = mangle(t), e = "n_elem_" + tag;
            code += "typedef " + ctype(elem) + " " + e + ";\n";
            code += "typedef struct { long long len; " + e + " *data; } " + name + ";\n";
            code += "static " + name + " n_make_" + tag + "(long long len, const " + e + " *items) {\n";
            code += "    " + name + " r; r.len = len; r.data = NULL;\n";
            code += "    if (len) { r.data = (" + e + " *)n_list_alloc(len, len, sizeof(" + e + ")); ";
            code += "memcpy(r.data, items, (size_t)len * sizeof(" + e + ")); } return r;\n}\n";
            code += "static " + e + " n_idx_" + tag + "(" + name + " x, long long i, const char *location) {\n";
            code += "    if (i < 0 || i >= x.len) { fprintf(stderr, \"nave:%s: list index out of bounds\\n\", location); exit(1); }\n";
            code += "    return x.data[i];\n}\n";
            code += "static " + name + " n_append_" + tag + "(" + name + " x, " + e + " value) {\n";
            code += "    n_buffer *b = x.data ? (n_buffer *)(void *)x.data - 1 : NULL;\n";
            code += "    if (!b || b->used != x.len || b->used >= b->capacity) {\n";
            code += "        " + e + " *data = (" + e + " *)n_list_alloc(x.len, x.len < 2 ? 4 : x.len * 2, sizeof(" + e + "));\n";
            code += "        if (x.len) memcpy(data, x.data, (size_t)x.len * sizeof(" + e + "));\n";
            code += "        x.data = data; b = (n_buffer *)(void *)data - 1;\n    }\n";
            code += "    x.data[x.len++] = value; b->used = x.len; return x;\n}\n";
            if (t == "List[Text]") {
                code += "static " + name + " n_split_text(const char *text, const char *sep) {\n";
                code += "    " + name + " r; r.len = 0; r.data = NULL; size_t s = strlen(sep);\n";
                code += "    if (!s) { while (*text) {\n";
                code += "        size_t n = 1; while (((unsigned char)text[n] & 0xc0) == 0x80) ++n;\n";
                code += "        r = n_append_" + tag + "(r, n_copy_text(text,n)); text += n;\n    } return r; }\n";
                code += "    for (const char *hit; (hit = strstr(text,sep)); text = hit + s)\n";
                code += "        r = n_append_" + tag + "(r, n_copy_text(text,(size_t)(hit-text)));\n";
                code += "    return n_append_" + tag + "(r, text);\n}\n";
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
