// Direct Linux x86-64 ELF backend for Int and Bool units.
// Included after the frontend definitions in main.cpp.
#include <cstdint>
#include <limits>

struct NativeUnsupported : Error { using Error::Error; };

struct X64 {
    vector<uint8_t> bytes;
    std::map<string,size_t> labels;
    struct Fixup { size_t at; string label; };
    vector<Fixup> fixups;
    size_t counter = 0;

    void b(std::initializer_list<uint8_t> data) { bytes.insert(bytes.end(),data); }
    void number(uint64_t n, int width) {
        for (int i = 0; i < width; ++i) bytes.push_back(static_cast<uint8_t>(n >> (8*i)));
    }
    void patch(size_t at, uint32_t n) {
        for (int i = 0; i < 4; ++i) bytes.at(at+i) = static_cast<uint8_t>(n >> (8*i));
    }
    void label(const string &name) {
        if (!labels.emplace(name,bytes.size()).second) throw Error("duplicate native label");
    }
    string fresh() { return "local:" + std::to_string(counter++); }
    void relative(const string &name) {
        fixups.push_back({bytes.size(),name});
        number(0,4);
    }
    void call(const string &name) { b({0xe8}); relative(name); }
    void jump(const string &name) { b({0xe9}); relative(name); }
    void condition(uint8_t cc, const string &name) { b({0x0f,cc}); relative(name); }
    void resolve() {
        for (const auto &f : fixups) {
            auto it = labels.find(f.label);
            if (it == labels.end()) throw Error("missing native label " + f.label);
            int64_t delta = static_cast<int64_t>(it->second) - static_cast<int64_t>(f.at + 4);
            if (delta < INT32_MIN || delta > INT32_MAX) throw Error("native branch too far");
            patch(f.at,static_cast<uint32_t>(delta));
        }
    }
    void push() { b({0x50}); }
    void pop() { b({0x58}); }
    void imm(uint64_t n) { b({0x48,0xb8}); number(n,8); }
    void load(int32_t offset) { b({0x48,0x8b,0x85}); number(static_cast<uint32_t>(offset),4); }
    void store(int32_t offset) { b({0x48,0x89,0x85}); number(static_cast<uint32_t>(offset),4); }
    void exit_code(int code) {
        b({0xb8,60,0,0,0,0xbf}); number(code,4); b({0x0f,0x05});
    }
    void emit_ops(const vector<Op> &ops, const std::map<string,int32_t> &slots, const Program &p) {
        if (ops.empty()) throw NativeUnsupported("direct backend does not support Decimal expressions");
        for (const auto &op : ops) {
            if (op.kind == "const") { imm(std::stoull(op.arg)); push(); }
            else if (op.kind == "load") { load(slots.at(op.arg)); push(); }
            else if (op.kind == "call") {
                call("unit:" + op.arg);
                auto size = p.units.at(op.arg).inputs.size() * 8;
                if (size) { b({0x48,0x81,0xc4}); number(size,4); }
                push();
            } else if (op.kind == "neg" || op.kind == "pos" || op.kind == "not") {
                pop();
                if (op.kind == "neg") b({0x48,0xf7,0xd8});
                if (op.kind == "not") b({0x83,0xf0,0x01});
                push();
            } else {
                b({0x5b}); pop(); // right operand in RBX, left operand in RAX
                if (op.kind == "+") b({0x48,0x01,0xd8});
                else if (op.kind == "-") b({0x48,0x29,0xd8});
                else if (op.kind == "*") b({0x48,0x0f,0xaf,0xc3});
                else {
                    static const std::map<string,uint8_t> cc = {
                        {"==",0x94},{"!=",0x95},{"<",0x9c},{"<=",0x9e},{">",0x9f},{">=",0x9d}};
                    auto it = cc.find(op.kind);
                    if (it == cc.end()) throw Error("unknown native operation");
                    b({0x48,0x39,0xd8,0x0f,it->second,0xc0,0x0f,0xb6,0xc0});
                }
                push();
            }
        }
    }
    void block(const vector<Stmt> &body, std::map<string,int32_t> slots, Env env,
               Unit &u, Program &p, int32_t &locals) {
        for (const auto &s : body) {
            Value v = Expression(s.expr,s.line,env,u,p).evaluate();
            emit_ops(v.ir,slots,p);
            pop();
            if (s.kind == "let") {
                if (locals >= INT32_MAX - 8) throw Error("too many native locals");
                locals += 8;
                slots[s.name] = -locals;
                env[s.name] = v.type;
                store(-locals);
            } else if (s.kind == "return") b({0xc9,0xc3});
            else {
                string otherwise = fresh(), end = fresh();
                b({0x48,0x85,0xc0}); condition(0x84,otherwise);
                block(s.yes,slots,env,u,p,locals);
                jump(end);
                label(otherwise);
                block(s.no,slots,env,u,p,locals);
                label(end);
            }
        }
    }
    void function(Unit &u, Program &p) {
        label("unit:" + u.name);
        b({0x55,0x48,0x89,0xe5,0x48,0x81,0xec});
        size_t allocation = bytes.size(); number(0,4);
        std::map<string,int32_t> slots;
        Env env;
        for (size_t i = 0; i < u.inputs.size(); ++i) {
            const auto &arg = u.inputs[i];
            slots[arg.first] = static_cast<int32_t>(16 + 8*(u.inputs.size()-1-i));
            env[arg.first] = arg.second;
        }
        int32_t locals = 0;
        block(u.body,slots,env,u,p,locals);
        patch(allocation,static_cast<uint32_t>(locals));
    }
    void print_integer() {
        label("runtime:integer");
        // Convert the unsigned magnitude into a backwards stack buffer.
        b({0x45,0x31,0xc9,0x48,0x85,0xc0});
        string positive = fresh(), digits = fresh(), sign_done = fresh();
        condition(0x89,positive); // jns
        b({0x48,0xf7,0xd8,0x41,0xb9,1,0,0,0});
        label(positive);
        b({0x48,0x83,0xec,40,0x48,0x8d,0x74,0x24,39,0xc6,0x06,10,0x4c,0x8d,0x56,1});
        label(digits);
        b({0x31,0xd2,0xb9,10,0,0,0,0x48,0xf7,0xf1,0x80,0xc2,48,0x48,0xff,0xce,0x88,0x16,0x48,0x85,0xc0});
        condition(0x85,digits);
        b({0x45,0x85,0xc9}); condition(0x84,sign_done);
        b({0x48,0xff,0xce,0xc6,0x06,45});
        label(sign_done);
        b({0x4c,0x89,0xd2,0x48,0x29,0xf2,0xb8,1,0,0,0,0xbf,1,0,0,0,0x0f,0x05,0x48,0x83,0xc4,40,0xc3});
    }
    void write_bool(const string &label_name, int size) {
        b({0x48,0x8d,0x35}); relative(label_name); // lea rsi, [rip + data]
        b({0xba}); number(size,4);
        b({0xb8,1,0,0,0,0xbf,1,0,0,0,0x0f,0x05});
    }
    void parse_integer() {
        label("runtime:parse-int");
        string plus = fresh(), first = fresh(), loop = fresh(), done = fresh(), positive = fresh();
        // RSI points to the argument. R8 marks the sign and R9 holds the magnitude limit.
        b({0x31,0xc0,0x45,0x31,0xc0,0x49,0xb9}); number(INT64_MAX,8);
        b({0x80,0x3e,0x2d}); condition(0x85,plus);
        b({0x41,0xb8,1,0,0,0,0x49,0xff,0xc1,0x48,0xff,0xc6}); jump(first);
        label(plus);
        b({0x80,0x3e,0x2b}); condition(0x85,first);
        b({0x48,0xff,0xc6});
        label(first);
        b({0x80,0x3e,0}); condition(0x84,"runtime:bad-args");
        b({0x41,0xba,10,0,0,0});
        label(loop);
        b({0x0f,0xb6,0x0e,0x85,0xc9}); condition(0x84,done);
        b({0x83,0xe9,48,0x83,0xf9,9}); condition(0x87,"runtime:bad-args");
        b({0x49,0xf7,0xe2,0x48,0x85,0xd2}); condition(0x85,"runtime:bad-args");
        b({0x48,0x01,0xc8}); condition(0x82,"runtime:bad-args");
        b({0x4c,0x39,0xc8}); condition(0x87,"runtime:bad-args");
        b({0x48,0xff,0xc6}); jump(loop);
        label(done);
        b({0x45,0x85,0xc0}); condition(0x84,positive);
        b({0x48,0xf7,0xd8});
        label(positive); b({0xc3});
    }
    void parse_boolean() {
        label("runtime:parse-bool");
        string is_false = fresh();
        // Compare one byte at a time, stopping at the first mismatch.
        b({0x80,0x3e,'t'}); condition(0x85,is_false);
        const string yes = "rue";
        for (size_t i = 0; i < yes.size(); ++i) {
            b({0x80,0x7e,static_cast<uint8_t>(i+1),static_cast<uint8_t>(yes[i])});
            condition(0x85,"runtime:bad-args");
        }
        b({0x80,0x7e,4,0}); condition(0x85,"runtime:bad-args");
        b({0xb8,1,0,0,0,0xc3});
        label(is_false);
        const string no = "false";
        for (size_t i = 0; i < no.size(); ++i) {
            b({0x80,0x7e,static_cast<uint8_t>(i),static_cast<uint8_t>(no[i])});
            condition(0x85,"runtime:bad-args");
        }
        b({0x80,0x7e,5,0}); condition(0x85,"runtime:bad-args");
        b({0x31,0xc0,0xc3});
    }
    void program(Program &p, const string &entry) {
        const Unit &root = p.units.at(entry);
        vector<string> reachable = {entry};
        std::set<string> seen = {entry};
        for (size_t i = 0; i < reachable.size(); ++i) {
            const Unit &u = p.units.at(reachable[i]);
            if (u.output == "Decimal") throw NativeUnsupported("direct backend does not support Decimal");
            for (const auto &input : u.inputs)
                if (input.second == "Decimal") throw NativeUnsupported("direct backend does not support Decimal");
            for (const auto &dep : u.deps)
                if (seen.insert(dep).second) reachable.push_back(dep);
        }
        // Save the initial stack pointer for argv while pushing entry arguments.
        b({0x49,0x89,0xe4,0x48,0xb8}); number(root.inputs.size()+1,8);
        b({0x49,0x39,0x04,0x24}); condition(0x85,"runtime:bad-args");
        bool need_int_parser = false, need_bool_parser = false;
        for (size_t i = 0; i < root.inputs.size(); ++i) {
            b({0x49,0x8b,0xb4,0x24}); number(16 + 8*i,4); // mov rsi, [r12 + argv offset]
            if (root.inputs[i].second == "Int") { call("runtime:parse-int"); need_int_parser = true; }
            else { call("runtime:parse-bool"); need_bool_parser = true; }
            push();
        }
        call("unit:" + entry);
        if (!root.inputs.empty()) { b({0x48,0x81,0xc4}); number(8*root.inputs.size(),4); }
        if (root.output == "Int") call("runtime:integer");
        else {
            string is_false = fresh(), done = fresh();
            b({0x48,0x85,0xc0}); condition(0x84,is_false);
            write_bool("data:true",5); jump(done);
            label(is_false); write_bool("data:false",6);
            label(done);
        }
        exit_code(0);
        label("runtime:bad-args"); exit_code(2);
        for (const auto &name : reachable) function(p.units.at(name),p);
        if (need_int_parser) parse_integer();
        if (need_bool_parser) parse_boolean();
        if (root.output == "Int") print_integer();
        else {
            label("data:true"); b({'t','r','u','e',10});
            label("data:false"); b({'f','a','l','s','e',10});
        }
        resolve();
    }
    void write_elf(const fs::path &output) const {
        vector<uint8_t> elf;
        auto n = [&](uint64_t value, int width) {
            for (int i = 0; i < width; ++i) elf.push_back(static_cast<uint8_t>(value >> (8*i)));
        };
        elf.insert(elf.end(),{0x7f,'E','L','F',2,1,1,0,0,0,0,0,0,0,0,0});
        n(2,2); n(62,2); n(1,4); n(0x401000,8); n(64,8); n(0,8);
        n(0,4); n(64,2); n(56,2); n(1,2); n(0,2); n(0,2); n(0,2);
        uint64_t total = 4096 + bytes.size();
        n(1,4); n(5,4); n(0,8); n(0x400000,8); n(0x400000,8);
        n(total,8); n(total,8); n(4096,8);
        elf.resize(4096,0);
        elf.insert(elf.end(),bytes.begin(),bytes.end());
        std::ofstream file(output,std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char *>(elf.data()),static_cast<std::streamsize>(elf.size()));
        file.close();
        if (!file) throw Error("cannot write native executable");
        fs::permissions(output,fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec,
                        fs::perm_options::add);
    }
};

void build_direct(Program &p, const string &entry, const fs::path &output) {
#if defined(__linux__) && defined(__x86_64__)
    X64 backend;
    backend.program(p,entry);
    backend.write_elf(output);
#else
    (void)p; (void)entry; (void)output;
    throw NativeUnsupported("direct backend currently requires Linux x86-64");
#endif
}
