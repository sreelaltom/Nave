// Runtime routines emitted by the x86-64 backend. Values occupy one 64-bit slot.
// Text is a NUL-terminated UTF-8 pointer, records are field slots, lists have a length slot.
    void lib_wrapper(const string &name) {
        label("runtime:" + name);
        b({0x55,0x48,0x89,0xe5,0x48,0x83,0xe4,0xf0});
        external(name);
        b({0xc9,0xc3});
    }
    void runtime_alloc() {
        label("runtime:alloc");
        b({0x48,0x83,0xc7,8}); call("runtime:malloc");
        b({0x48,0x85,0xc0}); condition(0x84,"runtime:oom");
        b({0x48,0x8b,0x0d}); relative("global:arena");
        b({0x48,0x89,0x08,0x48,0x89,0x05}); relative("global:arena");
        b({0x48,0x83,0xc0,8,0xc3});

        label("runtime:cleanup");
        b({0x48,0x8b,0x1d}); relative("global:arena");
        string loop = fresh(), done = fresh();
        label(loop); b({0x48,0x85,0xdb}); condition(0x84,done);
        b({0x48,0x89,0xdf,0x48,0x8b,0x1b}); call("runtime:free"); jump(loop);
        label(done);
        b({0x31,0xc0,0x48,0x89,0x05}); relative("global:arena"); b({0xc3});

        label("runtime:oom");
        b({0xbf,1,0,0,0,0xb8,60,0,0,0,0x0f,0x05});
    }
    void runtime_concat() {
        label("runtime:concat");
        b({0x55,0x48,0x89,0xe5,0x48,0x83,0xec,32});
        b({0x48,0x8b,0x7d,24}); call("runtime:strlen"); store(-8);
        b({0x48,0x8b,0x7d,16}); call("runtime:strlen"); store(-16);
        b({0x48,0x89,0xc7}); load(-8);
        b({0x48,0x01,0xc7,0x48,0xff,0xc7}); call("runtime:alloc"); store(-24);
        b({0x48,0x89,0xc7,0x48,0x8b,0x75,24,0x48,0x8b,0x55,0xf8}); call("runtime:memcpy");
        load(-24); b({0x48,0x03,0x45,0xf8,0x48,0x89,0xc7,0x48,0x8b,0x75,16});
        b({0x48,0x8b,0x55,0xf0,0x48,0xff,0xc2}); call("runtime:memcpy");
        load(-24); b({0xc9,0xc3});

        label("runtime:text-size");
        string loop = fresh(), skip = fresh(), done = fresh();
        b({0x31,0xc0}); label(loop);
        b({0x0f,0xb6,0x0f,0x84,0xc9}); condition(0x84,done);
        b({0x81,0xe1,0xc0,0,0,0,0x81,0xf9,0x80,0,0,0}); condition(0x84,skip);
        b({0x48,0xff,0xc0});
        label(skip); b({0x48,0xff,0xc7}); jump(loop);
        label(done); b({0xc3});

        label("runtime:bounds"); // RSI points to the diagnostic and RDX is its length.
        b({0xb8,1,0,0,0,0xbf,2,0,0,0,0x0f,0x05}); exit_code(1);
    }
    void print_literal(const string &s) {
        text_address(s); call("runtime:print:Text");
    }
    void collect_print_type(const string &t, const Program &p, std::set<string> &types) {
        if (!types.insert(t).second) return;
        if (list_type(t)) collect_print_type(element_type(t),p,types);
        else if (p.records.count(t))
            for (const auto &field : p.records.at(t).fields) collect_print_type(field.second,p,types);
    }
    void print_type(const string &t, const Program &p) {
        label("runtime:print:" + t);
        if (t == "Int" || t == "Decimal" || t == "Text") {
            if (t == "Decimal") b({0x66,0x48,0x0f,0x6e,0xc0});
            else b({0x48,0x89,0xc6}); // second printf argument
            text_address(t == "Int" ? "%lld" : t == "Decimal" ? "%.17g" : "%s");
            b({0x48,0x89,0xc7,0xb8}); number(t == "Decimal" ? 1 : 0,4);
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
        b({0x55,0x48,0x89,0xe5,0x48,0x83,0xec,16}); store(-8);
        if (list_type(t)) {
            print_literal("[");
            b({0x31,0xc0}); store(-16);
            string loop = fresh(), no_comma = fresh(), end = fresh();
            label(loop); load(-16); b({0x48,0x89,0xc1}); load(-8);
            b({0x48,0x3b,0x08}); condition(0x8d,end);
            b({0x48,0x85,0xc9}); condition(0x84,no_comma);
            print_literal(", "); label(no_comma);
            load(-16); b({0x48,0x89,0xc1}); load(-8);
            b({0x48,0x8b,0x44,0xc8,0x08}); call("runtime:print:" + element_type(t));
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
    void runtime_join_text() {
        label("runtime:join-text");
        b({0x55,0x48,0x89,0xe5,0x48,0x83,0xec,80});
        // list, separator, separator length, index, total length, output,
        // cursor, current text and current length occupy consecutive slots.
        b({0x48,0x89,0x7d,0xf8,0x48,0x89,0x75,0xf0,0x48,0x89,0xf7});
        call("runtime:strlen"); store(-24);
        b({0x31,0xc0}); store(-32); store(-40);
        string measure = fresh(), measured = fresh(), no_sep = fresh();
        auto index_test = [&](const string &done) {
            load(-32); b({0x48,0x89,0xc1}); load(-8);
            b({0x48,0x3b,0x08}); condition(0x8d,done);
        };
        auto element = [&]() {
            load(-32); b({0x48,0x89,0xc1}); load(-8);
            b({0x48,0x8b,0x7c,0xc8,0x08});
        };
        auto increment = [&]() { b({0x48,0xff,0x45,0xe0}); };
        label(measure); index_test(measured);
        load(-32); b({0x48,0x85,0xc0}); condition(0x84,no_sep);
        load(-40); b({0x48,0x03,0x45,0xe8}); store(-40);
        label(no_sep); element(); call("runtime:strlen");
        b({0x48,0x03,0x45,0xd8}); store(-40);
        increment(); jump(measure);
        label(measured);
        load(-40); b({0x48,0xff,0xc0,0x48,0x89,0xc7});
        call("runtime:alloc"); store(-48); store(-56);
        b({0x31,0xc0}); store(-32);
        string copy = fresh(), done = fresh(), copy_item = fresh();
        label(copy); index_test(done);
        load(-32); b({0x48,0x85,0xc0}); condition(0x84,copy_item);
        load(-56); b({0x48,0x89,0xc7,0x48,0x8b,0x75,0xf0,0x48,0x8b,0x55,0xe8});
        call("runtime:memcpy");
        b({0x48,0x03,0x45,0xe8}); store(-56);
        label(copy_item); element();
        b({0x48,0x89,0x7d,0xc0}); call("runtime:strlen"); store(-72);
        load(-56); b({0x48,0x89,0xc7,0x48,0x8b,0x75,0xc0,0x48,0x8b,0x55,0xb8});
        call("runtime:memcpy"); b({0x48,0x03,0x45,0xb8}); store(-56);
        increment(); jump(copy);
        label(done); load(-56); b({0xc6,0x00,0x00}); load(-48); b({0xc9,0xc3});
    }
    void emit_runtime(const string &root_type, const Program &p) {
        for (const string name : {"malloc","free","strlen","memcpy","strcmp","printf"})
            lib_wrapper(name);
        runtime_alloc(); runtime_concat(); runtime_join_text();
        std::set<string> types = {"Text"};
        collect_print_type(root_type,p,types);
        for (const auto &t : types) print_type(t,p);
    }
