// C backend runtime and dependency-ordered type declarations.
string c_runtime() {
    return heap_source() + R"NAVE(
static inline long long n_bits(double value) { long long bits; memcpy(&bits, &value, sizeof(bits)); return bits; }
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
static const char *n_text_Int(long long x) { return n_int_text(&n_runtime,x); }
static const char *n_text_Decimal(double x) { return n_decimal_text(&n_runtime,x); }
static const char *n_text_Bool(int x) { return x ? "true" : "false"; }
static const char *n_text_fixed(double x, long long places, const char *location) {
    if (places < 0 || places > 100) {
        fprintf(stderr, "nave:%s: decimal places must be 0 to 100\n", location); exit(1);
    }
    return n_places_text(&n_runtime,x,(int)places);
}
static void n_print_p_Int(long long x) { printf("%lld",x); }
static void n_print_p_Decimal(double x) { char text[32]; n_decimal_digits(&n_runtime,x,text); fputs(text,stdout); }
static void n_print_p_Bool(int x) { fputs(x ? "true" : "false",stdout); }
static void n_print_p_Text(const char *x) { fputs(x,stdout); }
)NAVE";
}
struct TypeEmitter {
    Program &p;
    std::set<string> done = {}, placed = {};
    // Structures come before functions. Lists only point to their elements, so
    // that a record can hold a list of its own type.
    string names = "", lists = "", structures = "", functions = "";

    // Whether values of a type can refer to allocated memory.
    bool allocated(const string &t) const {
        if (primitive(t)) return t == "Text";
        if (list_type(t) || map_type(t)) return true;
        for (const auto &field : p.records.at(t).fields) if (allocated(field.second)) return true;
        return false;
    }
    // Write the structure of a record after those of the records it contains.
    void place(const string &t) {
        if (!p.records.count(t) || !placed.insert(t).second) return;
        const Record &r = p.records.at(t);
        for (const auto &field : r.fields) place(field.second);
        structures += "struct s_" + ctype(t) + " {\n";
        for (const auto &field : r.fields)
            structures += "    " + ctype(field.second) + " f_" + field.first + ";\n";
        structures += "};\n";
    }
    void emit(const string &t) {
        if (primitive(t) || done.count(t)) return;
        string &code = functions;
        done.insert(t);
        if (map_type(t)) {
            // Every map has the type n_map. These functions know the type of its values.
            emit(value_type(t));
            emit("List[" + key_type(t) + "]");
            const string tag = mangle(t), value = ctype(value_type(t)), kind = key_type(t) == "Text" ? "N_TEXT_KEYS" : allocated(value_type(t)) ? "0" : "N_PLAIN_ENTRIES";
            names += "static void n_print_" + tag + "(n_map x);\n";
            code += "static n_map n_put_" + tag + "(n_map m, long long key, " + value + " value) {\n";
            code += "    return n_map_change(&n_runtime, m, key, &value, sizeof(value), " + kind + ", 0);\n}\n";
            code += "static n_map n_own_put_" + tag + "(n_map *m, long long key, " + value + " value) {\n";
            code += "    return n_map_change(&n_runtime, *m, key, &value, sizeof(value), " + kind + ", 1);\n}\n";
            code += "static n_map n_remove_" + tag + "(n_map m, long long key) {\n";
            code += "    return n_map_change(&n_runtime, m, key, NULL, sizeof(" + value + "), " + kind + ", 0);\n}\n";
            code += "static n_map n_own_remove_" + tag + "(n_map *m, long long key) {\n";
            code += "    return n_map_change(&n_runtime, *m, key, NULL, sizeof(" + value + "), " + kind + ", 1);\n}\n";
            code += "static int n_has_" + tag + "(n_map m, long long key) { return n_map_find(&n_runtime, m, key, " + kind + ") != NULL; }\n";
            code += "static " + value + " n_get_" + tag + "(n_map m, long long key, " + value + " otherwise) {\n";
            code += "    const void *found = n_map_find(&n_runtime, m, key, " + kind + ");\n";
            code += "    return found ? *(const " + value + " *)found : otherwise;\n}\n";
            code += "static " + value + " n_at_" + tag + "(n_map m, long long key, const char *location) {\n";
            code += "    const void *found = n_map_find(&n_runtime, m, key, " + kind + ");\n";
            code += "    if (!found) n_map_missing(&n_runtime, key, " + kind + ", location);\n";
            code += "    return *(const " + value + " *)found;\n}\n";
            const string keys = ctype("List[" + key_type(t) + "]");
            code += "static " + keys + " n_keys_" + tag + "(n_map m) {\n";
            code += "    " + keys + " r; r.len = m.length; r.data = (void *)n_map_list(&n_runtime, m, " + kind + ", 0); return r;\n}\n";
            code += "static void n_print_" + tag + "(n_map x) {\n    int more = 0; putchar('{');\n";
            code += "    for (long long i = 0; i < x.version; ++i) {\n";
            code += "        long long entry = n_map_place(&x, i, " + kind + "); if (entry < 0) continue;\n";
            code += "        if (more++) fputs(\", \",stdout);\n";
            code += "        n_print_p_" + key_type(t) + "((" + ctype(key_type(t)) + ")n_map_entry_at(x.table, i)->key); fputs(\": \",stdout);\n";
            code += "        n_print_" + mangle(value_type(t)) + "(*(" + value + " *)(void *)n_map_value(x.table, entry));\n";
            code += "    }\n    putchar('}');\n}\n";
            return;
        }
        names += "typedef struct s_" + ctype(t) + " " + ctype(t) + ";\nstatic void n_print_" + mangle(t) + "(" + ctype(t) + " x);\n";
        if (list_type(t)) {
            string elem = element_type(t);
            emit(elem);
            string name = ctype(t), tag = mangle(t), e = "n_elem_" + tag, plain = allocated(elem) ? "0" : "1";
            names += "typedef " + ctype(elem) + " " + e + ";\n";
            lists += "struct s_" + name + " { long long len; " + e + " *data; };\n";
            code += "static " + name + " n_make_" + tag + "(long long len, const " + e + " *items) {\n";
            code += "    " + name + " r; r.len = len; r.data = NULL;\n";
            code += "    if (len) { r.data = (" + e + " *)n_list_alloc(&n_runtime, len, len, sizeof(" + e + "), " + plain + "); ";
            code += "memcpy(r.data, items, (size_t)len * sizeof(" + e + ")); } return r;\n}\n";
            code += "static " + e + " n_idx_" + tag + "(" + name + " x, long long i, const char *location) {\n";
            code += "    if (i < 0 || i >= x.len) { fprintf(stderr, \"nave:%s: list index out of bounds\\n\", location); exit(1); }\n";
            code += "    N_SEEN(x.data); return x.data[i];\n}\n";
            code += "static inline " + e + " n_at_" + tag + "(" + name + " x, long long i) { N_SEEN(x.data); return x.data[i]; }\n";
            code += "static " + name + " n_append_" + tag + "(" + name + " x, " + e + " value) {\n";
            code += "    N_SEEN(x.data);\n";
            code += "    n_buffer *b = x.data ? (n_buffer *)(void *)x.data - 1 : NULL;\n";
            code += "    if (!b || b->used != x.len || b->used >= b->capacity) {\n";
            code += "        " + e + " *data = (" + e + " *)n_list_alloc(&n_runtime, x.len, x.len < 2 ? 4 : x.len * 2, sizeof(" + e + "), " + plain + ");\n";
            code += "        if (x.len) memcpy(data, x.data, (size_t)x.len * sizeof(" + e + "));\n";
            code += "        x.data = data; b = (n_buffer *)(void *)data - 1;\n    }\n";
            code += "    x.data[x.len++] = value; b->used = x.len; return x;\n}\n";
            if (t == "List[Text]") {
                code += "static " + name + " n_split_text(const char *text, const char *sep) {\n";
                code += "    " + name + " r; r.data = n_split(&n_runtime, text, sep, &r.len); return r;\n}\n";
                code += "static const char *n_join_text(" + name + " x, const char *sep) {\n";
                code += "    return n_join(&n_runtime, x.data, x.len, sep);\n}\n";
            }
            code += "static void n_print_" + tag + "(" + name + " x) {\n";
            code += "    putchar('['); for (long long i=0; i<x.len; ++i) { if (i) fputs(\", \",stdout); ";
            code += "n_print_" + mangle(elem) + "(x.data[i]); } putchar(']');\n}\n";
        } else {
            const Record &r = p.records.at(t);
            for (const auto &field : r.fields) emit(field.second);
            code += "static void n_print_" + mangle(t) + "(" + ctype(t) + " x) {\n    putchar('{');\n";
            for (size_t i = 0; i < r.fields.size(); ++i) {
                const auto &field = r.fields[i];
                code += "    fputs(" + c_text((i ? ", " : "") + field.first + ": ") + ",stdout); ";
                code += "n_print_" + mangle(field.second) + "(x.f_" + field.first + ");\n";
            }
            code += "    putchar('}');\n}\n";
        }
    }
    string emit_all() {
        // Validate and declare all records, including unused ones.
        for (const auto &record : p.records) emit(record.first);
        for (const auto &type : p.used_types) emit(type);
        for (const auto &record : p.records) place(record.first);
        return c_runtime() + names + lists + structures + functions;
    }
};
