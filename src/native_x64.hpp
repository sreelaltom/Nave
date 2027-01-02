// Direct Linux x86-64 ELF backend for Nave units.
// Included after the frontend definitions in main.cpp.
#include <cstdint>
#include <limits>
#if __has_include("../build/operations.inc")
#include "../build/operations.inc"
#endif

struct NativeUnsupported : Error { using Error::Error; };

struct X64 {
    vector<uint8_t> bytes;
    std::map<string,size_t> labels;
    struct Fixup { size_t at; string label; };
    vector<Fixup> fixups;
    size_t counter = 0;
    size_t last_push = static_cast<size_t>(-1);
    bool dynamic = false, complex = false, operations_used = false;
    int operation_version = 0;
    vector<std::pair<string,External>> externals; // Unit names and their code.
    std::map<string,string> literals;

    void b(std::initializer_list<uint8_t> data) { bytes.insert(bytes.end(),data); }
    void number(uint64_t n, int width) {
        for (int i = 0; i < width; ++i) bytes.push_back(static_cast<uint8_t>(n >> (8*i)));
    }
    void patch(size_t at, uint32_t n) {
        for (int i = 0; i < 4; ++i) bytes.at(at+i) = static_cast<uint8_t>(n >> (8*i));
    }
    void label(const string &name) {
        last_push = static_cast<size_t>(-1);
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
    void push() { last_push = bytes.size(); b({0x50}); }
    void pop() {
        if (last_push != static_cast<size_t>(-1) && last_push + 1 == bytes.size()) bytes.pop_back();
        else b({0x58});
        last_push = static_cast<size_t>(-1);
    }
    void imm(uint64_t n) { b({0x48,0xb8}); number(n,8); }
    void load(int32_t offset) { b({0x48,0x8b,0x85}); number(static_cast<uint32_t>(offset),4); }
    void store(int32_t offset) { b({0x48,0x89,0x85}); number(static_cast<uint32_t>(offset),4); }
    void exit_code(int code) {
        b({0xb8,60,0,0,0,0xbf}); number(code,4); b({0x0f,0x05});
    }
    void address(const string &label_name) { b({0x48,0x8d,0x05}); relative(label_name); }
    void text_address(const string &text) {
        auto it = literals.find(text);
        if (it == literals.end()) it = literals.emplace(text,fresh()).first;
        address(it->second);
    }
    void emit_literals() {
        for (const auto &item : literals) {
            label(item.second);
            bytes.insert(bytes.end(),item.first.begin(),item.first.end());
            number(0,1);
        }
    }
    void adjust_stack(size_t size) {
        if (size) { b({0x48,0x81,0xc4}); number(size,4); }
    }
    void runtime_error(int line, const string &message) {
        string text = "nave:" + source_location(line) + ": " + message + "\n";
        text_address(text);
        b({0x48,0x89,0xc6,0xba}); number(text.size(),4);
        jump("runtime:fail");
    }
    void allocate(size_t size) {
        b({0x48,0xbf}); number(size,8);
        call("runtime:alloc");
    }
    // A list points to [length, data]. Two slots before data hold the used and
    // allocated element counts of a buffer that appended lists can share.
    void aggregate(size_t count, bool list) {
        const size_t header = list ? 4 : 0;
        allocate((count + header) * 8);
        if (list) {
            b({0x48,0xb9}); number(count,8);
            b({0x48,0x89,0x08,0x48,0x89,0x48,16,0x48,0x89,0x48,24});
            b({0x48,0x8d,0x48,32,0x48,0x89,0x48,8});
        }
        for (size_t i=0; i<count; ++i) {
            b({0x48,0x8b,0x8c,0x24}); number(8*(count-1-i),4);
            b({0x48,0x89,0x88}); number(8*(i+header),4);
        }
        adjust_stack(8*count);
        push();
    }
    // Fold only typed integer/Boolean IR. Unsigned arithmetic preserves Int's
    // specified wraparound behavior without signed overflow in the compiler.
    static vector<Op> fold_constants(const vector<Op> &input) {
        vector<Op> out;
        for (const auto &op : input) {
            if (out.size() >= 1 && out.back().kind == "const" &&
                (op.kind == "neg" || op.kind == "pos" || op.kind == "not")) {
                uint64_t a = std::stoull(out.back().arg);
                uint64_t result = op.kind == "neg" ? uint64_t(0) - a :
                                  op.kind == "not" ? !a : a;
                out.back().arg = std::to_string(result);
                continue;
            }
            if (out.size() >= 2 && out.back().kind == "const" &&
                out[out.size()-2].kind == "const") {
                uint64_t bval = std::stoull(out.back().arg);
                uint64_t aval = std::stoull(out[out.size()-2].arg);
                int64_t a, b;
                std::memcpy(&a,&aval,sizeof(a));
                std::memcpy(&b,&bval,sizeof(b));
                uint64_t result = 0;
                bool folded = true;
                if (op.kind == "+") result = aval + bval;
                else if (op.kind == "-") result = aval - bval;
                else if (op.kind == "*") result = aval * bval;
                else if (op.kind == "==") result = a == b;
                else if (op.kind == "!=") result = a != b;
                else if (op.kind == "<") result = a < b;
                else if (op.kind == "<=") result = a <= b;
                else if (op.kind == ">") result = a > b;
                else if (op.kind == ">=") result = a >= b;
                else folded = false;
                if (folded) {
                    out.pop_back();
                    out.back().arg = std::to_string(result);
                    continue;
                }
            }
            out.push_back(op);
        }
        return out;
    }
    void emit_ops(const vector<Op> &input, const std::map<string,int32_t> &slots, Program &p) {
        const auto ops = fold_constants(input);
        vector<string> joins;
        if (ops.empty()) throw NativeUnsupported("direct backend does not support Text, records or lists");
        for (size_t i=0; i<ops.size(); ++i) {
            const auto &op = ops[i];
            // Fold a local value and a small integer literal into one instruction.
            if (op.kind == "load" && i+2 < ops.size() && ops[i+1].kind == "const") {
                const string &operation = ops[i+2].kind;
                static const std::map<string,uint8_t> cc = {
                    {"==",0x94},{"!=",0x95},{"<",0x9c},{"<=",0x9e},{">",0x9f},{">=",0x9d}};
                bool arithmetic = operation == "+" || operation == "-" || operation == "*";
                if (arithmetic || cc.count(operation)) {
                    uint64_t immediate = std::stoull(ops[i+1].arg);
                    if (immediate <= INT32_MAX) {
                        load(slots.at(op.arg));
                        if (operation == "+") b({0x48,0x05});
                        else if (operation == "-") b({0x48,0x2d});
                        else if (operation == "*" && immediate == 0) {
                            b({0x31,0xc0}); push(); i += 2; continue;
                        }
                        else if (operation == "*" && (immediate & (immediate-1)) == 0) {
                            unsigned shift = 0;
                            while ((uint64_t(1) << shift) != immediate) ++shift;
                            if (shift) b({0x48,0xc1,0xe0,static_cast<uint8_t>(shift)});
                            push(); i += 2; continue;
                        }
                        else if (operation == "*") b({0x48,0x69,0xc0});
                        else b({0x48,0x3d});
                        number(immediate,4);
                        if (!arithmetic) b({0x0f,cc.at(operation),0xc0,0x0f,0xb6,0xc0});
                        push(); i += 2; continue;
                    }
                }
            }
            // Keep scalar operands in registers and use the second local
            // directly from memory, avoiding two stack temporaries.
            if (op.kind == "load" && i+2 < ops.size() && ops[i+1].kind == "load") {
                const string &operation = ops[i+2].kind;
                static const std::map<string,uint8_t> cc = {
                    {"==",0x94},{"!=",0x95},{"<",0x9c},{"<=",0x9e},{">",0x9f},{">=",0x9d}};
                bool arithmetic = operation == "+" || operation == "-" || operation == "*";
                if (arithmetic || cc.count(operation)) {
                    load(slots.at(op.arg));
                    if (operation == "+") b({0x48,0x03,0x85});
                    else if (operation == "-") b({0x48,0x2b,0x85});
                    else if (operation == "*") b({0x48,0x0f,0xaf,0x85});
                    else b({0x48,0x3b,0x85});
                    number(static_cast<uint32_t>(slots.at(ops[i+1].arg)),4);
                    if (!arithmetic) b({0x0f,cc.at(operation),0xc0,0x0f,0xb6,0xc0});
                    push(); i += 2; continue;
                }
            }
            if (op.kind == "const" || op.kind == "float") { imm(std::stoull(op.arg)); push(); }
            else if (op.kind == "load") { load(slots.at(op.arg)); push(); }
            else if (op.kind == "text") { text_address(op.arg); push(); }
            else if (op.kind == "and" || op.kind == "or") {
                // Keep the left value as the result when it decides the outcome.
                joins.push_back(fresh());
                pop(); b({0x50,0x48,0x85,0xc0});
                condition(op.kind == "and" ? 0x84 : 0x85,joins.back());
                b({0x59});
            } else if (op.kind == "end-logic") {
                label(joins.back()); joins.pop_back();
            }
            else if (op.kind == "list" || op.kind == "record") aggregate(op.count,op.kind == "list");
            else if (op.kind == "old-field") {
                // The copied record lies below the count fields pushed so far.
                b({0x48,0x8b,0x84,0x24}); number(op.count*8,4);
                b({0x48,0x8b,0x80}); number(std::stoull(op.arg)*8,4); push();
            } else if (op.kind == "drop-old") {
                pop(); b({0x59}); push();
            }
            else if (op.kind == "field") {
                auto sep = op.arg.find(':');
                const auto &fields = p.records.at(op.arg.substr(0,sep)).fields;
                string field = op.arg.substr(sep+1);
                size_t index = 0;
                while (index < fields.size() && fields[index].first != field) ++index;
                if (index == fields.size()) throw Error("unknown native field");
                pop(); b({0x48,0x8b,0x80}); number(index*8,4); push();
            } else if (op.kind == "index") {
                b({0x59}); pop(); // index in RCX, list in RAX
                string bad = fresh(), valid = fresh();
                b({0x48,0x85,0xc9}); condition(0x88,bad);
                b({0x48,0x3b,0x08}); condition(0x8c,valid);
                label(bad);
                runtime_error(static_cast<int>(op.count),"list index out of bounds");
                label(valid);
                b({0x48,0x8b,0x40,0x08,0x48,0x8b,0x04,0xc8}); push();
            } else if (op.kind == "idiv" || op.kind == "imod") {
                b({0x59}); pop(); // divisor in RCX, dividend in RAX
                string valid = fresh(), normal = fresh(), done = fresh();
                b({0x48,0x85,0xc9}); condition(0x85,valid);
                runtime_error(static_cast<int>(op.count),"division by zero");
                // Dividing the minimum Int by -1 would trap, so wrap instead.
                label(valid); b({0x48,0x83,0xf9,0xff}); condition(0x85,normal);
                if (op.kind == "idiv") b({0x48,0xf7,0xd8});
                else b({0x31,0xc0});
                jump(done);
                label(normal); b({0x48,0x99,0x48,0xf7,0xf9});
                if (op.kind == "imod") b({0x48,0x89,0xd0});
                label(done); push();
            } else if (op.kind == "to-int") {
                pop();
                string valid = fresh();
                // CVTTSD2SI returns the minimum Int for NaN and out-of-range input.
                b({0x48,0x89,0xc1,0x66,0x48,0x0f,0x6e,0xc0,0xf2,0x48,0x0f,0x2c,0xc0});
                b({0x48,0xba}); number(uint64_t(1) << 63,8);
                b({0x48,0x39,0xd0}); condition(0x85,valid);
                b({0x48,0xba}); number(0xc3e0000000000000ull,8); // -2^63 as a Decimal
                b({0x48,0x39,0xd1}); condition(0x84,valid);
                runtime_error(static_cast<int>(op.count),"Decimal outside Int range");
                label(valid); push();
            } else if (op.kind == "to-text" && op.arg == "Bool") {
                pop();
                string no = fresh(), done = fresh();
                b({0x48,0x85,0xc0}); condition(0x84,no);
                text_address("true"); jump(done);
                label(no); text_address("false");
                label(done); push();
            } else if (op.kind == "to-text") {
                if (op.arg == "Int") { b({0x5f}); call("runtime:int_text"); }
                else { b({0x48,0x89,0xe7}); call("runtime:decimal_text"); adjust_stack(8); }
                push();
            } else if (op.kind == "to-fixed") {
                b({0x59}); // decimal places
                string valid = fresh();
                b({0x48,0x83,0xf9,100}); condition(0x86,valid);
                runtime_error(static_cast<int>(op.count),"decimal places must be 0 to 100");
                label(valid);
                b({0x48,0x89,0xe7,0x48,0x89,0xce}); call("runtime:places_text"); adjust_stack(8); push();
            } else if (op.kind == "append" || op.kind == "append-number" || op.kind == "split-text") {
                b({0x5e,0x5f});
                call(op.kind == "append" ? "runtime:append" : op.kind == "split-text" ? "runtime:split_text" : "runtime:append_number");
                push();
            } else if (op.kind == "size") {
                if (op.arg == "Text") { b({0x5f}); call("runtime:text-size"); }
                else { pop(); b({0x48,0x8b,0x00}); }
                push();
            } else if (op.kind == "concat") {
                b({0x5e,0x5f}); call("runtime:concat"); push();
            } else if (op.kind == "map-new") {
                call("runtime:map_new"); push();
            } else if (op.kind == "map-keys") {
                b({0x5f,0xbe}); number(std::stoull(op.arg),4); call("runtime:map_keys"); push();
            } else if (op.kind == "map-put") {
                b({0x59,0x5e,0x5f,0x48,0x89,0xca,0xb9}); number(std::stoull(op.arg),4); // value in RDX, kind in RCX
                call("runtime:map_put"); push();
            } else if (op.kind == "map-remove" || op.kind == "map-has") {
                b({0x5e,0x5f,0xba}); number(std::stoull(op.arg),4);
                call(op.kind == "map-has" ? "runtime:map_find" : "runtime:map_remove");
                if (op.kind == "map-has") b({0x48,0x85,0xc0,0x0f,0x95,0xc0,0x0f,0xb6,0xc0});
                push();
            } else if (op.kind == "map-at") {
                text_address(source_location(static_cast<int>(op.count))); b({0x48,0x89,0xc1});
                b({0x5e,0x5f,0xba}); number(std::stoull(op.arg),4);
                call("runtime:map_at"); push();
            } else if (op.kind == "map-get") {
                // The fallback stays on the stack during the search.
                b({0x48,0x8b,0x7c,0x24,16,0x48,0x8b,0x74,0x24,8,0xba}); number(std::stoull(op.arg),4);
                call("runtime:map_find");
                string missing = fresh();
                b({0x59,0x5a,0x5a,0x48,0x85,0xc0,0x48,0x0f,0x44,0xc1}); condition(0x84,missing); // the fallback if nothing was found
                b({0x48,0x8b,0x00}); label(missing); push();
            } else if (op.kind == "join-text") {
                b({0x5e,0x5f}); call("runtime:join_text"); push();
            } else if (op.kind.size() > 4 && op.kind.rfind("text",0) == 0 && string("=!<>").find(op.kind[4]) != string::npos) {
                // The set instruction for the sign of the result of strcmp.
                static const std::map<string,uint8_t> set = {{"==",0x94},{"!=",0x95},{"<",0x9c},{"<=",0x9e},{">",0x9f},{">=",0x9d}};
                b({0x5e,0x5f}); call("runtime:strcmp");
                b({0x85,0xc0,0x0f,set.at(op.kind.substr(4)),0xc0,0x0f,0xb6,0xc0}); push();
            }
            else if (op.kind == "call") {
                Unit &target = p.units.at(op.arg);
                if (target.body.size() == 1 && target.body[0].kind == "return" &&
                    (target.output == "Int" || target.output == "Bool")) {
                    Env parameters;
                    for (const auto &arg : target.inputs) parameters[arg.first] = arg.second;
                    // Expression only reads the declared parameters. Restrict
                    // inlining to scalar, side-effect-free operations.
                    auto value = Expression(target.body[0].expr,target.body[0].line,
                        parameters,target,p).evaluate();
                    static const std::set<string> pure = {
                        "const","load","+","-","*","==","!=","<","<=",">",">=","neg","pos","not","and","or","end-logic"};
                    bool eligible = !value.ir.empty() && value.ir.size() <= 16 &&
                        value.type == target.output;
                    for (const auto &part : value.ir) if (!pure.count(part.kind)) eligible = false;
                    if (eligible) {
                        std::map<string,int32_t> args;
                        for (size_t j=0; j<target.inputs.size(); ++j)
                            args[target.inputs[j].first] = static_cast<int32_t>(8 + 8*(target.inputs.size()-1-j));
                        b({0x55,0x48,0x89,0xe5});
                        emit_ops(value.ir,args,p);
                        pop();
                        b({0x5d});
                        adjust_stack(8*target.inputs.size());
                        push();
                        continue;
                    }
                }
                call("unit:" + op.arg);
                auto size = p.units.at(op.arg).inputs.size() * 8;
                if (size) { b({0x48,0x81,0xc4}); number(size,4); }
                push();
            } else if (op.kind == "itof" || op.kind == "fneg") {
                pop();
                if (op.kind == "itof") b({0xf2,0x48,0x0f,0x2a,0xc0,0x66,0x48,0x0f,0x7e,0xc0});
                else { b({0x48,0xb9}); number(uint64_t(1) << 63,8); b({0x48,0x31,0xc8}); }
                push();
            } else if (op.kind.size() > 1 && op.kind[0] == 'f') {
                b({0x5b}); pop();
                b({0x66,0x48,0x0f,0x6e,0xc0,0x66,0x48,0x0f,0x6e,0xcb});
                string f = op.kind.substr(1);
                if (f == "+" || f == "-" || f == "*" || f == "/") {
                    uint8_t instruction = f == "+" ? 0x58 : f == "-" ? 0x5c : f == "/" ? 0x5e : 0x59;
                    b({0xf2,0x0f,instruction,0xc1,0x66,0x48,0x0f,0x7e,0xc0});
                } else {
                    static const std::map<string,uint8_t> cc = {
                        {"==",0x94},{"!=",0x95},{"<",0x92},{"<=",0x96},{">",0x97},{">=",0x93}};
                    auto it = cc.find(f);
                    if (it == cc.end()) throw Error("unknown floating operation");
                    b({0x66,0x0f,0x2e,0xc1,0x0f,it->second,0xc0});
                    if (f == "==" || f == "<" || f == "<=") b({0x0f,0x9b,0xc2,0x20,0xd0});
                    if (f == "!=") b({0x0f,0x9a,0xc2,0x08,0xd0});
                    b({0x0f,0xb6,0xc0});
                }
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
    int32_t slot(int32_t &locals) {
        if (locals >= INT32_MAX - 8) throw Error("too many native locals");
        locals += 8;
        return -locals;
    }
    static bool mentions(const vector<Stmt> &body, size_t start, const string &name) {
        for (size_t i=start; i<body.size(); ++i) {
            const auto &s = body[i];
            for (size_t j=0; j<s.expr.size();) {
                if (!ident_start(s.expr[j])) { ++j; continue; }
                size_t begin = j++;
                while (j<s.expr.size() && ident_char(s.expr[j])) ++j;
                if (s.expr.substr(begin,j-begin) == name) return true;
            }
            if (s.name == name || mentions(s.yes,0,name) || mentions(s.no,0,name)) return true;
        }
        return false;
    }
    void block(const vector<Stmt> &body, std::map<string,int32_t> slots, Env env,
               Unit &u, Program &p, int32_t &locals) {
        for (size_t statement=0; statement<body.size(); ++statement) {
            const auto &s = body[statement];
            Value v = Expression(s.expr,s.line,env,u,p).statement(s);
            if (s.kind == "let" && !v.ir.empty() && !mentions(body,statement+1,s.name)) {
                static const std::set<string> pure = {
                    "const","load","+","-","*","==","!=","<","<=",">",">=","neg","pos","not","and","or","end-logic"};
                bool removable = true;
                for (const auto &part : v.ir) if (!pure.count(part.kind)) removable = false;
                if (removable) continue;
            }
            if (s.kind == "if") {
                auto condition_ir = fold_constants(v.ir);
                if (condition_ir.size() == 1 && condition_ir[0].kind == "const") {
                    // The frontend has already checked both branches.
                    block(condition_ir[0].arg == "0" ? s.no : s.yes,slots,env,u,p,locals);
                    continue;
                }
            }
            if (s.kind == "return") v.ir = convert_ir(v,u.output);
            if (s.kind == "set") v.ir = convert_ir(v,env.at(s.name));
            if (s.kind == "return" && !v.ir.empty() &&
                v.ir.back().kind == "call" && v.ir.back().arg == u.name) {
                v.ir.pop_back();
                if (!v.ir.empty()) emit_ops(v.ir,slots,p);
                // Arguments have all been evaluated before replacing any input.
                for (size_t i=u.inputs.size(); i>0; --i) {
                    pop();
                    store(slots.at(u.inputs[i-1].first));
                }
                jump("tail:" + u.name);
                continue;
            }
            emit_ops(v.ir,slots,p);
            pop();
            if (s.kind == "let" || s.kind == "var") {
                int32_t offset = slot(locals);
                slots[s.name] = offset;
                env[s.name] = v.type;
                store(offset);
            } else if (s.kind == "set") store(slots.at(s.name));
            else if (s.kind == "return") b({0xc9,0xc3});
            else if (s.kind == "do") continue;
            else if (s.kind == "for") {
                int32_t data = slot(locals), length = slot(locals);
                int32_t index = slot(locals), item = slot(locals);
                b({0x48,0x8b,0x48,0x08,0x48,0x8b,0x00}); store(length);
                b({0x48,0x89,0xc8}); store(data);
                b({0x31,0xc0}); store(index);
                string loop = fresh(), end = fresh();
                label(loop);
                load(index); b({0x48,0x3b,0x85}); number(static_cast<uint32_t>(length),4);
                condition(0x8d,end);
                b({0x48,0x89,0xc1}); load(data);
                b({0x48,0x8b,0x04,0xc8}); store(item);
                auto inner_slots = slots;
                auto inner_env = env;
                inner_slots[s.name] = item;
                inner_env[s.name] = element_type(v.type);
                block(s.yes,inner_slots,inner_env,u,p,locals);
                b({0x48,0xff,0x85}); number(static_cast<uint32_t>(index),4);
                jump(loop); label(end);
            } else {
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
        // Start each unit on a cache line, so speed does not depend on the size
        // of preceding code. The code segment itself is page aligned.
        while (bytes.size() % 64) b({0xcc});
        label("unit:" + u.name);
        b({0x55,0x48,0x89,0xe5,0x48,0x81,0xec});
        size_t allocation = bytes.size(); number(0,4);
        label("tail:" + u.name);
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
    // Move the inputs of an external unit from the stack to the registers of the
    // C calling convention, call it and convert the result to a 64-bit slot.
    void external_unit(const Unit &u) {
        while (bytes.size() % 64) b({0xcc});
        label("unit:" + u.name);
        b({0x55,0x48,0x89,0xe5,0x48,0x83,0xe4,0xf0});
        static const uint8_t registers[6][3] = {
            {0x48,0x8b,0xbd},{0x48,0x8b,0xb5},{0x48,0x8b,0x95},{0x48,0x8b,0x8d},{0x4c,0x8b,0x85},{0x4c,0x8b,0x8d}};
        bool own = u.code.kind.empty();
        size_t integers = own ? 1 : 0, decimals = 0;
        for (size_t i=0; i<u.inputs.size(); ++i) {
            if (u.inputs[i].second == "Decimal") b({0xf2,0x0f,0x10,static_cast<uint8_t>(0x85 + 8*decimals++)});
            else { const uint8_t *r = registers[integers++]; b({r[0],r[1],r[2]}); }
            number(16 + 8*(u.inputs.size()-1-i),4);
        }
        if (own) { operations_address(); call("operation:" + u.code.symbol); }
        else { b({0xb8}); number(decimals,4); b({0xff,0x15}); relative("external:" + u.name); }
        const string &kind = u.code.kind;
        if (u.output == "Decimal") b({0x66,0x48,0x0f,0x7e,0xc0});
        else if (kind == "void") b({0xb8,1,0,0,0});
        else if (u.output == "Bool") b({0x85,0xc0,0x0f,0x95,0xc0,0x0f,0xb6,0xc0});
        else if (kind == "int") b({0x48,0x63,0xc0});
        else if (kind == "unsigned") b({0x89,0xc0});
        else if (kind == "text") { b({0x48,0x89,0xc6}); operations_address(); call("operation:adopt_text"); }
        b({0xc9,0xc3});
    }
    void operations_address() { b({0x48,0x8d,0x3d}); relative("global:operations"); }
    void emit_operations() {
#ifdef NAVE_OPERATIONS
        const OperationCode &code = operation_code[operation_version];
        while (bytes.size() % 64) b({0xcc});
        for (const auto &item : code.offsets) labels["operation:" + item.first] = bytes.size() + item.second;
        bytes.insert(bytes.end(),code.data,code.data + code.size);
#else
        throw NativeUnsupported("this compiler was built without the direct runtime, build it with make on Linux x86-64");
#endif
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
    // Messages and status match the C backend's entry point.
    void argument_error(const string &name, const string &message) {
        string data = fresh();
        label(name);
        b({0x48,0x8d,0x35}); relative(data);
        b({0xba}); number(message.size(),4);
        b({0xb8,1,0,0,0,0xbf,2,0,0,0,0x0f,0x05});
        exit_code(2);
        label(data);
        bytes.insert(bytes.end(),message.begin(),message.end());
    }
    void parse_integer() {
        label("runtime:parse-int");
        // Skip leading ASCII whitespace, as strtoll does in the C backend.
        string space = fresh(), skip = fresh(), begin = fresh();
        label(space);
        b({0x0f,0xb6,0x0e,0x83,0xf9,32}); condition(0x84,skip);
        b({0x83,0xe9,9,0x83,0xf9,4}); condition(0x87,begin);
        label(skip); b({0x48,0xff,0xc6}); jump(space);
        label(begin);
        string plus = fresh(), first = fresh(), loop = fresh(), done = fresh(), positive = fresh();
        // RSI points to the argument. R8 marks the sign and R9 holds the magnitude limit.
        b({0x31,0xc0,0x45,0x31,0xc0,0x49,0xb9}); number(INT64_MAX,8);
        b({0x80,0x3e,0x2d}); condition(0x85,plus);
        b({0x41,0xb8,1,0,0,0,0x49,0xff,0xc1,0x48,0xff,0xc6}); jump(first);
        label(plus);
        b({0x80,0x3e,0x2b}); condition(0x85,first);
        b({0x48,0xff,0xc6});
        label(first);
        b({0x80,0x3e,0}); condition(0x84,"runtime:bad-number");
        b({0x41,0xba,10,0,0,0});
        label(loop);
        b({0x0f,0xb6,0x0e,0x85,0xc9}); condition(0x84,done);
        b({0x83,0xe9,48,0x83,0xf9,9}); condition(0x87,"runtime:bad-number");
        b({0x49,0xf7,0xe2,0x48,0x85,0xd2}); condition(0x85,"runtime:bad-number");
        b({0x48,0x01,0xc8}); condition(0x82,"runtime:bad-number");
        b({0x4c,0x39,0xc8}); condition(0x87,"runtime:bad-number");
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
            condition(0x85,"runtime:bad-bool");
        }
        b({0x80,0x7e,4,0}); condition(0x85,"runtime:bad-bool");
        b({0xb8,1,0,0,0,0xc3});
        label(is_false);
        const string no = "false";
        for (size_t i = 0; i < no.size(); ++i) {
            b({0x80,0x7e,static_cast<uint8_t>(i),static_cast<uint8_t>(no[i])});
            condition(0x85,"runtime:bad-bool");
        }
        b({0x80,0x7e,5,0}); condition(0x85,"runtime:bad-bool");
        b({0x31,0xc0,0xc3});
    }
    void external(const string &name) { b({0xff,0x15}); relative("got:" + name); }
    void stack_store(size_t offset) { b({0x49,0x89,0x85}); number(offset,4); }
    void decimal_argument(size_t argv_offset, size_t scratch) {
        external("__errno_location");
        stack_store(scratch+8);
        b({0xc7,0x00,0,0,0,0});
        b({0x49,0x8b,0xbc,0x24}); number(argv_offset,4); // rdi = argv[i]
        b({0x49,0x8d,0xb5}); number(scratch,4); // rsi = &end
        external("strtod");
        b({0x66,0x48,0x0f,0x7e,0xc0}); // raw double bits in RAX
        b({0x49,0x8b,0x95}); number(scratch+8,4);
        b({0x83,0x3a,0}); condition(0x85,"runtime:bad-number");
        b({0x49,0x8b,0x8d}); number(scratch,4);
        b({0x49,0x8b,0x94,0x24}); number(argv_offset,4);
        b({0x48,0x39,0xd1}); condition(0x84,"runtime:bad-number");
        b({0x80,0x39,0}); condition(0x85,"runtime:bad-number");
    }
#include "native_runtime.hpp"
    // Report stack overflow through SIGSEGV, so calls need no depth check.
    // The alternate signal stack is reserved above all Nave frames.
    static constexpr uint32_t signal_stack_size = 65536;
    void install_overflow_handler() {
        b({0x48,0x81,0xec}); number(signal_stack_size,4);
        b({0x48,0x89,0xe0});
        // stack_t: base, flags, size. Syscall 131 is sigaltstack.
        b({0x68}); number(signal_stack_size,4);
        b({0x6a,0,0x50,0x48,0x89,0xe7,0x31,0xf6});
        b({0xb8}); number(131,4); b({0x0f,0x05});
        adjust_stack(24);
        // Kernel sigaction: handler, flags, restorer, mask. Syscall 13 is
        // rt_sigaction. Flags: RESETHAND | ONSTACK | RESTORER | SIGINFO.
        b({0x6a,0}); address("runtime:signal-return"); b({0x50});
        b({0xb8}); number(0x8c000004,4); b({0x50});
        address("runtime:overflow-handler"); b({0x50});
        b({0xbf,11,0,0,0,0x48,0x89,0xe6,0x31,0xd2,0x41,0xba,8,0,0,0});
        b({0xb8}); number(13,4); b({0x0f,0x05});
        adjust_stack(32);
    }
    void overflow_handler() {
        const string message = "nave: stack overflow\n";
        label("runtime:overflow-handler");
        // Accept faults from 64 KiB below to 1 MiB above the interrupted RSP.
        b({0x48,0x8b,0x46,16});                     // rax = siginfo.si_addr
        b({0x48,0x2b,0x82}); number(160,4);         // rax -= ucontext RSP
        b({0x48,0x05}); number(65536,4);
        b({0x48,0x3d}); number(65536 + (1 << 20),4);
        condition(0x83,"runtime:other-fault");
        b({0x48,0x8d,0x35}); relative("data:overflow");
        b({0xba}); number(message.size(),4);
        b({0xb8,1,0,0,0,0xbf,2,0,0,0,0x0f,0x05});
        exit_code(1);
        // RESETHAND restored the default action. Raise SIGSEGV again so other
        // faults still terminate the process normally after this returns.
        label("runtime:other-fault");
        b({0xb8,39,0,0,0,0x0f,0x05,0x89,0xc7,0xbe,11,0,0,0,0xb8,62,0,0,0,0x0f,0x05,0xc3});
        label("runtime:signal-return");
        b({0xb8,15,0,0,0,0x0f,0x05});
        label("data:overflow");
        bytes.insert(bytes.end(),message.begin(),message.end());
    }
    void program(Program &p, const string &entry) {
        const Unit &root = p.units.at(entry);
        vector<string> reachable = {entry};
        std::set<string> seen = {entry};
        for (size_t i = 0; i < reachable.size(); ++i) {
            const Unit &u = p.units.at(reachable[i]);
            if (u.external) {
                operations_used = true;
                operation_version |= operation_part(u);
                if (!u.code.kind.empty()) externals.emplace_back(u.name,u.code);
            }
            if (u.needs_runtime || u.output == "Text" || !primitive(u.output)) complex = true;
            for (const auto &input : u.inputs)
                if (input.second == "Text" || !primitive(input.second)) complex = true;
            for (const auto *deps : {&u.deps,&u.implied})
                for (const auto &dep : *deps)
                    if (seen.insert(dep).second) reachable.push_back(dep);
        }
        for (const auto &input : root.inputs)
            if (!primitive(input.second)) throw Error("entry arguments must be Int, Decimal, Bool or Text");
        if (root.output == "Decimal") complex = true; // Its digits come from an operation.
        dynamic = complex;
        for (const auto &arg : root.inputs) if (arg.second == "Decimal") dynamic = true;
        if (complex) operations_used = true;
        // Save the initial stack pointer for argv while pushing entry arguments.
        b({0x49,0x89,0xe4,0x48,0xb8}); number(root.inputs.size()+1,8);
        b({0x49,0x39,0x04,0x24}); condition(0x85,"runtime:bad-count");
        install_overflow_handler();
        bool need_int_parser = false, need_bool_parser = false;
        size_t allocation = 0;
        if (dynamic) {
            allocation = ((root.inputs.size()*8 + 16 + 15) / 16) * 16;
            b({0x48,0x81,0xec}); number(allocation,4);
            b({0x49,0x89,0xe5}); // r13 = aligned argument workspace
            if (complex) {
                b({0x4c,0x89,0xe6}); operations_address(); call("operation:start");
            }
        }
        for (size_t i = 0; i < root.inputs.size(); ++i) {
            const string &type = root.inputs[i].second;
            size_t offset = 16 + 8*i;
            if (type == "Decimal") decimal_argument(offset,root.inputs.size()*8);
            else if (type == "Text") { b({0x49,0x8b,0x84,0x24}); number(offset,4); }
            else {
                b({0x49,0x8b,0xb4,0x24}); number(offset,4);
                if (type == "Int") { call("runtime:parse-int"); need_int_parser = true; }
                else { call("runtime:parse-bool"); need_bool_parser = true; }
            }
            if (dynamic) stack_store(i*8);
            else push();
        }
        if (dynamic) {
            for (size_t i = 0; i < root.inputs.size(); ++i) {
                b({0x49,0x8b,0x85}); number(i*8,4); push();
            }
        }
        call("unit:" + entry);
        size_t cleanup = 8*root.inputs.size() + allocation;
        if (cleanup) { b({0x48,0x81,0xc4}); number(cleanup,4); }
        if (complex) {
            call("runtime:print:" + root.output);
            print_literal("\n");
            b({0x31,0xff}); external("exit");
        } else if (root.output == "Int") call("runtime:integer");
        else {
            string is_false = fresh(), done = fresh();
            b({0x48,0x85,0xc0}); condition(0x84,is_false);
            write_bool("data:true",5); jump(done);
            label(is_false); write_bool("data:false",6);
            label(done);
        }
        exit_code(0);
        argument_error("runtime:bad-count","wrong number of arguments\n");
        argument_error("runtime:bad-number","invalid number\n");
        argument_error("runtime:bad-bool","expected Bool\n");
        label("runtime:fail"); // RSI points to the diagnostic and RDX is its length.
        if (operations_used) {
            // Write out buffered output before leaving without exit().
            b({0x49,0x89,0xf4,0x49,0x89,0xd5,0x48,0x83,0xe4,0xf0,0x31,0xff,0xff,0x15}); relative("got:fflush");
            b({0x4c,0x89,0xe6,0x4c,0x89,0xea});
        }
        b({0xb8,1,0,0,0,0xbf,2,0,0,0,0x0f,0x05}); exit_code(1);
        overflow_handler();
        for (const auto &name : reachable) {
            Unit &u = p.units.at(name);
            if (u.external) external_unit(u);
            else function(u,p);
        }
        if (operations_used) emit_operations();
        if (need_int_parser) parse_integer();
        if (need_bool_parser) parse_boolean();
        if (!complex && root.output == "Int") print_integer();
        else if (root.output == "Bool") {
            label("data:true"); b({'t','r','u','e',10});
            label("data:false"); b({'f','a','l','s','e',10});
        }
        if (complex) emit_runtime(root.output,p);
        emit_literals();
    }
    void write_elf(const fs::path &output) {
        vector<uint8_t> elf;
        auto n = [&](uint64_t value, int width) {
            for (int i = 0; i < width; ++i) elf.push_back(static_cast<uint8_t>(value >> (8*i)));
        };
        const uint64_t base = 0x400000;
        uint64_t meta_offset = 0, meta_size = 0, dynamic_offset = 0, dynamic_size = 0;
        string interpreter = "/lib64/ld-linux-x86-64.so.2";
        if (dynamic) {
            if (!fs::exists(interpreter))
                throw NativeUnsupported("Decimal native backend requires the glibc x86-64 loader");
            meta_offset = (4096 + bytes.size() + 4095) & ~uint64_t(4095);
            bytes.resize(meta_offset - 4096,0);
            auto address = [&]() -> uint64_t { return base + 4096 + bytes.size(); };
            auto align = [&]() { while (bytes.size() % 8) number(0,1); };
            auto text = [&](const string &v) { bytes.insert(bytes.end(),v.begin(),v.end()); number(0,1); };
            uint64_t strtab = address();
            number(0,1);
            auto str_offset = [&]() { return address() - strtab; };
            vector<uint64_t> libraries = {str_offset()}; text("libc.so.6");
            std::set<string> named = {"libc.so.6"};
            for (const auto &item : externals)
                if (named.insert(item.second.library).second) { libraries.push_back(str_offset()); text(item.second.library); }
            vector<string> symbols = {"printf","strtod","exit","__errno_location","strcmp"};
            vector<string> slots;
            for (const auto &symbol : symbols) slots.push_back("got:" + symbol);
            const size_t table = symbols.size();
            if (operations_used)
                for (const auto &symbol : operation_symbols) {
                    symbols.push_back(symbol);
                    slots.push_back(symbol == "fflush" ? "got:fflush" : "");
                }
            for (const auto &item : externals) {
                symbols.push_back(item.second.symbol);
                slots.push_back("external:" + item.first);
            }
            vector<uint64_t> names;
            for (const auto &symbol : symbols) { names.push_back(str_offset()); text(symbol); }
            uint64_t strsize = address() - strtab;
            align();
            uint64_t symtab = address();
            for (int i=0; i<24; ++i) number(0,1);
            for (auto name : names) {
                number(name,4); number(0x10,1); number(0,1); number(0,2);
                number(0,8); number(0,8);
            }
            uint64_t hash = address();
            number(1,4); number(symbols.size()+1,4); number(1,4);
            number(0,4);
            for (size_t i=1; i<=symbols.size(); ++i) number(i == symbols.size() ? 0 : i+1,4);
            align();
            vector<uint64_t> got;
            for (size_t i=0; i<symbols.size(); ++i) {
                // The operations expect their symbols and state in one table.
                if (operations_used && i == table) label("global:operations");
                if (!slots[i].empty()) label(slots[i]);
                got.push_back(address()); number(0,8);
                if (operations_used && i + 1 == table + operation_symbols.size()) {
                    for (size_t n=0; n<operation_state_size; n+=8) number(0,8);
                }
            }
            uint64_t rela = address();
            for (size_t i=0; i<got.size(); ++i) {
                number(got[i],8); number(((i+1) << 32) | 6,8); number(0,8);
            }
            uint64_t relasz = address() - rela;
            dynamic_offset = address() - base;
            auto tag = [&](uint64_t key, uint64_t value) { number(key,8); number(value,8); };
            for (auto library : libraries) tag(1,library);
            tag(5,strtab); tag(10,strsize); tag(6,symtab); tag(11,24);
            tag(4,hash); tag(7,rela); tag(8,relasz); tag(9,24); tag(0,0);
            dynamic_size = address() - base - dynamic_offset;
            meta_size = address() - base - meta_offset;
        }
        resolve();
        elf.insert(elf.end(),{0x7f,'E','L','F',2,1,1,0,0,0,0,0,0,0,0,0});
        n(2,2); n(62,2); n(1,4); n(0x401000,8); n(64,8); n(0,8);
        n(0,4); n(64,2); n(56,2); n(dynamic ? 4 : 1,2); n(0,2); n(0,2); n(0,2);
        auto ph = [&](uint32_t type, uint32_t flags, uint64_t off, uint64_t size, uint64_t alignment) {
            n(type,4); n(flags,4); n(off,8); n(base+off,8); n(base+off,8);
            n(size,8); n(size,8); n(alignment,8);
        };
        if (dynamic) ph(3,4,0x200,interpreter.size()+1,1); // PT_INTERP
        ph(1,5,0,dynamic ? meta_offset : 4096 + bytes.size(),4096);
        if (dynamic) {
            ph(1,6,meta_offset,meta_size,4096);
            ph(2,6,dynamic_offset,dynamic_size,8);
        }
        elf.resize(4096,0);
        if (dynamic) std::copy(interpreter.begin(),interpreter.end(),elf.begin()+0x200);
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
