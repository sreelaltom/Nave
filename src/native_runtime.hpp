// Runtime routines emitted by the x86-64 backend. Values occupy one 64-bit slot.
// Text is a NUL-terminated UTF-8 pointer, records are field slots. Lists hold a length and a
// pointer into an element buffer, described at aggregate(). Allocation, text and list
// operations are in heap.hpp, which also searches the stack for values still in use.
    void lib_wrapper(const string &name) {
        label("runtime:" + name);
        b({0x55,0x48,0x89,0xe5,0x48,0x83,0xe4,0xf0});
        external(name);
        b({0xc9,0xc3});
    }
    // Call an entry point of heap.hpp with up to four arguments in RDI, RSI, RDX
    // and RCX. They move by one, as the operations come first.
    void operation_wrapper(const string &name) {
        label("runtime:" + name);
        b({0x55,0x48,0x89,0xe5,0x48,0x83,0xe4,0xf0,0x49,0x89,0xc8,0x48,0x89,0xd1,0x48,0x89,0xf2,0x48,0x89,0xfe});
        operations_address(); call("operation:" + name);
        b({0xc9,0xc3});
    }
    void runtime_text_size() {
        label("runtime:text-size");
        string loop = fresh(), skip = fresh(), done = fresh();
        b({0x31,0xc0}); label(loop);
        b({0x0f,0xb6,0x0f,0x84,0xc9}); condition(0x84,done);
        b({0x81,0xe1,0xc0,0,0,0,0x81,0xf9,0x80,0,0,0}); condition(0x84,skip);
        b({0x48,0xff,0xc0});
        label(skip); b({0x48,0xff,0xc7}); jump(loop);
        label(done); b({0xc3});
    }
    void print_literal(const string &s) {
        text_address(s); call("runtime:print:Text");
    }
    void collect_print_type(const string &t, const Program &p, std::set<string> &types) {
        if (!types.insert(t).second) return;
        if (list_type(t)) collect_print_type(element_type(t),p,types);
        else if (map_type(t)) { collect_print_type(key_type(t),p,types); collect_print_type(value_type(t),p,types); }
        else if (p.records.count(t))
            for (const auto &field : p.records.at(t).fields) collect_print_type(field.second,p,types);
    }
    void print_type(const string &t, const Program &p) {
        label("runtime:print:" + t);
        if (t == "Decimal") {
            b({0x50,0x48,0x89,0xe7}); call("runtime:decimal_text"); // the operation reads the number from the stack
            adjust_stack(8); call("runtime:print:Text"); b({0xc3});
            return;
        }
        if (t == "Int" || t == "Text") {
            b({0x48,0x89,0xc6}); // second printf argument
            text_address(t == "Int" ? "%lld" : "%s");
            b({0x48,0x89,0xc7,0xb8}); number(0,4);
            call("runtime:printf"); b({0xc3});
            return;
        }
        if (t == "Bool") {
            string no = fresh(), end = fresh();
            b({0x48,0x85,0xc0}); condition(0x84,no);
            text_address("true"); jump(end);
            label(no); text_address("false"); label(end);
            call("runtime:print:Text"); b({0xc3});
            return;
        }
        b({0x55,0x48,0x89,0xe5,0x48,0x83,0xec,32}); store(-8);
        if (map_type(t)) {
            // Print the lists of keys and values side by side.
            for (const char *part : {"map_values","map_keys"}) {
                b({0x48,0x8b,0x7d,0xf8,0xbe}); number(key_type(t) == "Text",4);
                call(string("runtime:") + part); store(string(part) == "map_keys" ? -24 : -32);
            }
            print_literal("{");
            b({0x31,0xc0}); store(-16);
            string loop = fresh(), no_comma = fresh(), end = fresh();
            label(loop); load(-16); b({0x48,0x89,0xc1}); load(-24);
            b({0x48,0x3b,0x08}); condition(0x8d,end);
            b({0x48,0x85,0xc9}); condition(0x84,no_comma);
            print_literal(", "); label(no_comma);
            for (int32_t list : {-24,-32}) {
                load(-16); b({0x48,0x89,0xc1}); load(list);
                b({0x48,0x8b,0x40,0x08,0x48,0x8b,0x04,0xc8}); call("runtime:print:" + (list == -24 ? key_type(t) : value_type(t)));
                if (list == -24) print_literal(": ");
            }
            load(-16); b({0x48,0xff,0xc0}); store(-16); jump(loop);
            label(end); print_literal("}");
            b({0xc9,0xc3});
            return;
        }
        if (list_type(t)) {
            print_literal("[");
            b({0x31,0xc0}); store(-16);
            string loop = fresh(), no_comma = fresh(), end = fresh();
            label(loop); load(-16); b({0x48,0x89,0xc1}); load(-8);
            b({0x48,0x3b,0x08}); condition(0x8d,end);
            b({0x48,0x85,0xc9}); condition(0x84,no_comma);
            print_literal(", "); label(no_comma);
            load(-16); b({0x48,0x89,0xc1}); load(-8);
            b({0x48,0x8b,0x40,0x08,0x48,0x8b,0x04,0xc8}); call("runtime:print:" + element_type(t));
            load(-16); b({0x48,0xff,0xc0}); store(-16); jump(loop);
            label(end); print_literal("]");
        } else {
            print_literal("{");
            const auto &fields = p.records.at(t).fields;
            for (size_t i=0; i<fields.size(); ++i) {
                print_literal((i ? ", " : "") + fields[i].first + ": ");
                load(-8); b({0x48,0x8b,0x80}); number(i*8,4);
                call("runtime:print:" + fields[i].second);
            }
            print_literal("}");
        }
        b({0xc9,0xc3});
    }
    void emit_runtime(const string &root_type, const Program &p) {
        for (const string name : {"strcmp","printf"}) lib_wrapper(name);
        for (const string name : {"alloc","concat","int_text","decimal_text","places_text","join_text","split_text","append","append_number",
                                  "map_new","map_put","map_remove","map_find","map_at","map_keys","map_values"})
            operation_wrapper(name);
        runtime_text_size();
        std::set<string> types = {"Text"};
        collect_print_type(root_type,p,types);
        for (const auto &t : types) print_type(t,p);
    }
