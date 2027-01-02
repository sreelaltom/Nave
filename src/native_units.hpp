// Code for units in the x86-64 backend, included in the body of X64.
//
// The operations of an expression become a tree, in which small units replace
// their calls. Values that are used most then get registers, by how long they
// are needed and how deep in loops. Other values have a place in the frame.
//
// Inputs arrive as in the C calling convention: whole numbers, truth values and
// addresses in six registers, Decimals in XMM registers and the rest on the
// stack. RAX and RDX never hold a value between two nodes of a tree. Every
// pointer that is still needed is in a register or the frame, where the
// collector looks for it.
    enum : int { RAX, RCX, RDX, RBX, RSP, RBP, RSI, RDI, R8, R9, R10, R11, R12, R13, R14, R15 };
    struct Node {
        string kind, arg;
        size_t count = 0;
        vector<Node> in = {};
        int var = -1, pos = 0;
        bool is(const char *name) const { return kind == name; }
    };
    struct Step {
        string kind;
        int line = 0, var = -1, cursor = -1, limit = -1, pos = 0, end = 0;
        Node value = {}, stop = {};
        vector<Step> yes = {}, no = {};
        vector<Step> before = {}; // Values that stay the same in a loop, for when it runs at all.
    };
    struct Local {
        bool decimal = false;
        double weight = 0;
        int uses = 0, first = -1, last = -1, place = -1; // place is a register number or -1.
        int32_t slot = 0;
    };
    // A value while its node is in use. Registers and slots that it owns are free afterwards.
    struct Place {
        enum Kind { none, number, decimal, text, gpr, xmm, slot, local } kind = none;
        uint64_t bits = 0;   // A constant.
        int at = 0;          // A register, a frame offset or the number of a local.
        string label = {};
        bool pinned = false, argument = false;
    };
    struct Held {
        X64 &x;
        Place p;
        Held(X64 &owner, Place place) : x(owner), p(std::move(place)) { x.live.push_back(&p); }
        Held(const Held &) = delete;
        Held &operator=(const Held &) = delete;
        ~Held() {
            x.release(p);
            auto at = std::find(x.live.rbegin(),x.live.rend(),&p);
            x.live.erase(std::next(at).base());
        }
        Place leave() { Place out = p; p = {}; out.pinned = out.argument = false; return out; }
    };
    struct Memory { int base; int32_t offset; int index = -1; string label = {}; };

    vector<Place *> live;
    vector<Local> locals;
    vector<int> passing;            // Locals in registers that calls overwrite.
    vector<int32_t> free_slots;
    vector<std::function<void()>> cold; // Code for rare cases, after the unit.
    vector<std::pair<int,double>> calls; // Position and weight.
    vector<std::pair<int,std::set<int>>> loops; // Start and the values from before it.
    std::map<string,Node> small;    // Bodies that replace calls.
    std::set<string> large, expanding;
    std::map<uint64_t,string> decimals;
    Unit *current = nullptr;
    uint32_t busy = 0, busy_xmm = 0, saved = 0;
    int32_t frame = 0;
    size_t outgoing = 0;
    int clock = 0;
    double weight = 1;

    // ----- Instructions
    void prefix(bool wide, int reg, int index, int base) {
        uint8_t byte = static_cast<uint8_t>(0x40 | wide << 3 | (reg > 7) << 2 | (index > 7) << 1 | (base > 7));
        if (byte != 0x40) b({byte});
    }
    void opcode(uint32_t op) {
        if (op > 0xffff) b({static_cast<uint8_t>(op >> 16)});
        if (op > 0xff) b({static_cast<uint8_t>(op >> 8)});
        b({static_cast<uint8_t>(op)});
    }
    void rr(uint32_t op, int reg, int rm, bool wide = true, int lead = 0) {
        if (lead) b({static_cast<uint8_t>(lead)});
        prefix(wide,reg,0,rm); opcode(op);
        b({static_cast<uint8_t>(0xc0 | (reg & 7) << 3 | (rm & 7))});
    }
    void rm(uint32_t op, int reg, const Memory &m, bool wide = true, int lead = 0) {
        if (lead) b({static_cast<uint8_t>(lead)});
        if (!m.label.empty()) {
            prefix(wide,reg,0,0); opcode(op);
            b({static_cast<uint8_t>((reg & 7) << 3 | 5)}); relative(m.label);
            return;
        }
        prefix(wide,reg,m.index < 0 ? 0 : m.index,m.base); opcode(op);
        bool near = m.offset >= -128 && m.offset <= 127, indexed = m.index >= 0 || (m.base & 7) == RSP;
        int mode = m.offset == 0 && (m.base & 7) != RBP ? 0 : near ? 0x40 : 0x80;
        b({static_cast<uint8_t>(mode | (reg & 7) << 3 | (indexed ? 4 : m.base & 7))});
        if (indexed) b({static_cast<uint8_t>((m.index < 0 ? 0x20 : 0xc0 | (m.index & 7) << 3) | (m.base & 7))});
        if (mode) number(static_cast<uint32_t>(m.offset),near ? 1 : 4);
    }
    // group is the operation: 0 add, 1 or, 4 and, 5 sub, 6 xor, 7 cmp.
    void with_number(int group, int reg, int32_t n) {
        bool near = n >= -128 && n <= 127;
        rr(near ? 0x83 : 0x81,group,reg); number(static_cast<uint32_t>(n),near ? 1 : 4);
    }
    // group: 4 shl, 5 shr, 7 sar.
    void shift(int group, int reg, unsigned bits) { if (bits) { rr(0xc1,group,reg); number(bits,1); } }
    void move(int to, int from) { if (to != from) rr(0x8b,to,from); }
    void move_number(int to, uint64_t n) {
        if (!n) rr(0x31,to,to,false);
        else if (n <= UINT32_MAX) { prefix(false,0,0,to); b({static_cast<uint8_t>(0xb8 | (to & 7))}); number(n,4); }
        else if (fits(n)) { rr(0xc7,0,to); number(n,4); }
        else { prefix(true,0,0,to); b({static_cast<uint8_t>(0xb8 | (to & 7))}); number(n,8); }
    }
    static bool fits(uint64_t n) { int64_t v = static_cast<int64_t>(n); return v >= INT32_MIN && v <= INT32_MAX; }
    void push_register(int r) { prefix(false,0,0,r); b({static_cast<uint8_t>(0x50 | (r & 7))}); }
    void move_xmm(int to, int from) { if (to != from) rr(0x0f28,to,from,false); }
    void load_xmm(int to, const Memory &m) { rm(0x0f10,to,m,false,0xf2); }
    void store_xmm(int from, const Memory &m) { rm(0x0f11,from,m,false,0xf2); }
    void to_xmm(int to, int from) { rr(0x0f6e,to,from,true,0x66); }
    void from_xmm(int to, int from) { rr(0x0f7e,from,to,true,0x66); }
    static Memory framed(int32_t offset) { return {RBP,offset}; }
    string decimal_label(uint64_t bits) {
        auto it = decimals.find(bits);
        if (it == decimals.end()) it = decimals.emplace(bits,fresh()).first;
        return it->second;
    }
    void emit_decimals() {
        while (bytes.size() % 8) number(0,1);
        for (const auto &item : decimals) { label(item.second); number(item.first,8); }
    }
    string text_label(const string &text) {
        auto it = literals.find(text);
        if (it == literals.end()) it = literals.emplace(text,fresh()).first;
        return it->second;
    }
    // Error messages and rare work stay out of the way of the usual path.
    string failure_at(size_t line, const string &message) {
        string name = fresh();
        cold.push_back([this,name,line,message] { label(name); runtime_error(static_cast<int>(line),message); });
        return name;
    }

    // ----- Trees
    static Node leaf(const string &kind, const string &arg = "") { return {kind,arg}; }
    static Node constant(uint64_t n) { return leaf("const",std::to_string(n)); }
    static bool simple(const Node &n) { return n.is("load") || n.is("const") || n.is("float") || n.is("text"); }
    int new_local(bool decimal) {
        locals.emplace_back();
        locals.back().decimal = decimal;
        return static_cast<int>(locals.size()) - 1;
    }
    static Node read(int var) { Node n = leaf("load"); n.var = var; return n; }
    static uint64_t bits_of(const Node &n) { return std::stoull(n.arg); }
    static double decimal_of(const Node &n) {
        uint64_t bits = bits_of(n);
        double value;
        std::memcpy(&value,&bits,sizeof(value));
        return value;
    }
    static bool comparison(const string &op) {
        return op == "==" || op == "!=" || op == "<" || op == "<=" || op == ">" || op == ">=";
    }
    // Fold whole numbers and truth values. Unsigned arithmetic wraps as Int does.
    static Node join(const Op &op, vector<Node> in) {
        const string &k = op.kind;
        if (in.size() == 1 && in[0].is("const")) {
            uint64_t a = bits_of(in[0]);
            if (k == "neg") return constant(uint64_t(0) - a);
            if (k == "pos") return constant(a);
            if (k == "not") return constant(!a);
            if (k == "itof") {
                double value = static_cast<double>(static_cast<int64_t>(a));
                uint64_t bits;
                std::memcpy(&bits,&value,sizeof(bits));
                return leaf("float",std::to_string(bits));
            }
        }
        if (k == "pos") return in[0];
        if (in.size() == 2 && in[0].is("const") && in[1].is("const")) {
            uint64_t x = bits_of(in[0]), y = bits_of(in[1]);
            int64_t a = static_cast<int64_t>(x), c = static_cast<int64_t>(y);
            if (k == "+") return constant(x + y);
            if (k == "-") return constant(x - y);
            if (k == "*") return constant(x * y);
            if (k == "==") return constant(a == c);
            if (k == "!=") return constant(a != c);
            if (k == "<") return constant(a < c);
            if (k == "<=") return constant(a <= c);
            if (k == ">") return constant(a > c);
            if (k == ">=") return constant(a >= c);
        }
        Node n{k,op.arg,op.count};
        n.in = std::move(in);
        return n;
    }
    // Join texts and other values in one step, without texts for the parts. The
    // argument has a digit for each part, which is its kind in heap.hpp.
    static void flatten(Node &n) {
        Node out = leaf("concat");
        for (size_t i=0; i<n.in.size(); ++i) {
            Node &part = n.in[i];
            char kind = n.arg.empty() ? '0' : n.arg[i];
            if (kind == '0' && part.is("concat")) {
                flatten(part);
                out.arg += part.arg;
                out.in.insert(out.in.end(),part.in.begin(),part.in.end());
                continue;
            }
            if (kind == '0' && part.is("to-text") && part.arg != "Bool") {
                kind = part.arg == "Int" ? '1' : '3';
                out.in.push_back(Node(part.in[0]));
            } else out.in.push_back(part);
            out.arg += kind;
        }
        n = out;
    }
    static size_t operands(const Op &op, const Program &p) {
        static const std::set<string> one = {"neg","pos","not","itof","fneg","to-int","to-text","size","map-keys","field"};
        static const std::set<string> three = {"map-put","map-put-own","map-get"};
        if (op.kind == "list" || op.kind == "record") return op.count;
        if (op.kind == "call") return p.units.at(op.arg).inputs.size();
        return one.count(op.kind) ? 1 : three.count(op.kind) ? 3 : 2;
    }
    Node tree(const vector<Op> &ops, const std::map<string,int> &names, Program &p) {
        if (ops.empty()) throw NativeUnsupported("direct backend does not support Text, records or lists");
        vector<Node> stack, left;
        for (const auto &op : ops) {
            const string &k = op.kind;
            if (k == "const" || k == "float" || k == "text" || k == "map-new") stack.push_back(leaf(k,op.arg));
            else if (k == "load") stack.push_back(read(names.at(op.arg)));
            else if (k == "and" || k == "or") { left.push_back(Node{k,""}); left.back().in.push_back(stack.back()); stack.pop_back(); }
            else if (k == "end-logic") {
                Node n = left.back(); left.pop_back();
                if (n.in[0].is("const")) {
                    if ((n.in[0].arg != "0") == n.is("or")) stack.back() = n.in[0];
                    continue;
                }
                n.in.push_back(stack.back()); stack.back() = n;
            } else if (k == "old-field") {
                // The copied record lies below the count fields given so far.
                Node &base = stack[stack.size() - 1 - op.count];
                if (!base.is("load") && !base.is("old")) {
                    Node old = leaf("old");
                    old.var = new_local(false);
                    old.in.push_back(base);
                    base = old;
                }
                Node field{"field","",std::stoull(op.arg)};
                field.in.push_back(read(base.var));
                stack.push_back(field);
            } else if (k == "drop-old") {
                Node body = stack.back(); stack.pop_back();
                Node base = stack.back(); stack.pop_back();
                if (base.is("old")) stack.push_back(bind(base.var,base.in[0],body));
                else stack.push_back(body);
            } else {
                size_t count = operands(op,p);
                vector<Node> in(stack.end() - static_cast<std::ptrdiff_t>(count),stack.end());
                stack.resize(stack.size() - count);
                if (k == "call" && !p.units.at(op.arg).external) {
                    Node body;
                    if (expand(op.arg,in,p,body)) { stack.push_back(body); continue; }
                }
                Node n = join(op,std::move(in));
                if (k == "call" && p.units.at(op.arg).external) {
                    const External &code = p.units.at(op.arg).code;
                    if (code.kind.empty() && code.symbol == "quote_json") { n.kind = "concat"; n.arg = "2"; }
                    if (code.kind.empty() && code.symbol == "json_decimal") { n.kind = "concat"; n.arg = "4"; }
                }
                if (k == "field") {
                    auto colon = op.arg.find(':');
                    const auto &fields = p.records.at(op.arg.substr(0,colon)).fields;
                    n.count = 0;
                    while (n.count < fields.size() && fields[n.count].first != op.arg.substr(colon+1)) ++n.count;
                    if (n.count == fields.size()) throw Error("unknown native field");
                }
                if (k == "concat") flatten(n);
                stack.push_back(n);
            }
        }
        return stack.back();
    }
    // Evaluate value, name it var and give the result of body.
    static Node bind(int var, const Node &value, const Node &body) {
        Node n = leaf("with");
        n.var = var;
        n.in = {value,body};
        return n;
    }
    static size_t nodes(const Node &n) {
        size_t count = 1;
        for (const auto &in : n.in) count += nodes(in);
        return count;
    }
    // A unit of only let, if and => as one expression. Names are numbers of locals,
    // where the first stand for the inputs.
    bool body_tree(const vector<Stmt> &body, size_t at, std::map<string,int> names, Env env, Unit &u, Program &p, Node &out) {
        if (at >= body.size() || at > 6) return false;
        const Stmt &s = body[at];
        if (s.kind != "let" && s.kind != "if" && s.kind != "return") return false;
        Value v = Expression(s.expr,s.line,env,u,p).statement(s);
        if (s.kind == "return") v.ir = convert_ir(v,u.output);
        if (v.ir.size() > 30) return false;
        for (const auto &op : v.ir) if (op.kind == "call" && op.arg == u.name) return false;
        Node value = tree(v.ir,names,p);
        if (s.kind == "return") { out = value; return true; }
        if (s.kind == "let") {
            names[s.name] = new_local(v.type == "Decimal");
            env[s.name] = v.type;
            Node rest;
            if (!body_tree(body,at+1,names,env,u,p,rest)) return false;
            out = bind(names[s.name],value,rest);
            return true;
        }
        Node yes, no;
        if (!body_tree(s.yes,0,names,env,u,p,yes)) return false;
        if (s.no.empty() ? !body_tree(body,at+1,names,env,u,p,no) : !body_tree(s.no,0,names,env,u,p,no)) return false;
        out = leaf("choose",u.output);
        out.in = {value,yes,no};
        return true;
    }
    static void substitute(Node &n, const std::map<int,Node> &values) {
        if (n.var >= 0) {
            auto it = values.find(n.var);
            if (it != values.end()) {
                if (n.is("load")) { n = it->second; return; }
                n.var = it->second.var;
            }
        }
        for (auto &in : n.in) substitute(in,values);
    }
    static void bound(const Node &n, vector<int> &vars) {
        if (n.is("with")) vars.push_back(n.var);
        for (const auto &in : n.in) bound(in,vars);
    }
    // Put the body of a small unit in place of a call.
    bool expand(const string &name, const vector<Node> &args, Program &p, Node &out) {
        Unit &target = p.units.at(name);
        if (large.count(name) || expanding.size() > 6 || !expanding.insert(name).second) return false;
        if (!small.count(name)) {
            // Locals of stored bodies get negative numbers, so that they belong to no unit.
            auto outer = locals;
            locals.clear();
            std::map<string,int> names;
            Env env;
            for (const auto &input : target.inputs) {
                names[input.first] = new_local(input.second == "Decimal");
                env[input.first] = input.second;
            }
            Node body;
            bool fine = body_tree(target.body,0,names,env,target,p,body) && nodes(body) <= 24;
            if (fine) {
                Node stored = leaf("body");
                stored.in.push_back(body);
                for (const auto &local : locals) stored.arg += local.decimal ? 'd' : 'i';
                small[name] = stored;
            } else large.insert(name);
            locals = outer;
        }
        expanding.erase(name);
        auto it = small.find(name);
        if (it == small.end()) return false;
        Node body = it->second.in[0];
        const string &types = it->second.arg;
        std::map<int,Node> values;
        vector<int> own;
        bound(body,own);
        for (int var : own) values[var] = read(new_local(types[static_cast<size_t>(var)] == 'd'));
        vector<std::pair<int,Node>> first;
        for (size_t i=0; i<args.size(); ++i) {
            if (simple(args[i])) { values[static_cast<int>(i)] = args[i]; continue; }
            int var = new_local(types[i] == 'd');
            values[static_cast<int>(i)] = read(var);
            first.emplace_back(var,args[i]);
        }
        substitute(body,values);
        refold(body);
        while (!first.empty()) { body = bind(first.back().first,first.back().second,body); first.pop_back(); }
        out = body;
        return true;
    }
    static void refold(Node &n) {
        for (auto &in : n.in) refold(in);
        if (n.is("concat")) { flatten(n); return; }
        if (n.is("choose") && n.in[0].is("const")) { Node part = n.in[n.in[0].arg == "0" ? 2 : 1]; n = part; }
        else if (!n.in.empty() && !n.is("with") && !n.is("choose") && !n.is("and") && !n.is("or")) {
            Node m = join({n.kind,n.arg,n.count},n.in);
            if (!m.is(n.kind.c_str())) n = m;
        }
    }

    // ----- Statements
    static void defined(const Node &n, std::set<int> &vars) {
        if (n.is("with")) vars.insert(n.var);
        for (const auto &in : n.in) defined(in,vars);
    }
    static void defined(const vector<Step> &body, std::set<int> &vars) {
        for (const auto &s : body) {
            for (int var : {s.var,s.cursor,s.limit}) vars.insert(var);
            defined(s.value,vars); defined(s.stop,vars);
            defined(s.before,vars); defined(s.yes,vars); defined(s.no,vars);
        }
    }
    static bool steady(const Node &n, const std::set<int> &changing) {
        if (n.is("load")) return !changing.count(n.var);
        if (!n.is("const") && !n.is("field") && !n.is("index")) return false;
        for (const auto &in : n.in) if (!steady(in,changing)) return false;
        return true;
    }
    // Take reads that always give the same value out of a loop, such as rows[i] in a
    // loop over columns. Only those that come before anything else that could fail
    // move, so that the first mistake stays the first. Returns whether to go on.
    bool hoist(Node &n, const std::set<int> &changing, vector<Step> &before) {
        if ((n.is("index") || n.is("field")) && steady(n,changing)) {
            Step step;
            step.kind = "let";
            step.var = new_local(false);
            step.value = n;
            before.push_back(step);
            n = read(step.var);
            return true;
        }
        const bool parts = n.is("and") || n.is("or") || n.is("choose");
        for (auto &in : n.in) {
            if (!hoist(in,changing,before)) return false;
            if (parts) return false;
        }
        return pure(n) || n.is("size");
    }
    vector<Step> steps(const vector<Stmt> &body, std::map<string,int> names, Env env, Unit &u, Program &p) {
        vector<Step> out;
        for (const auto &s : body) {
            Value v = Expression(s.expr,s.line,env,u,p).statement(s);
            Step step;
            step.kind = s.kind;
            step.line = s.line;
            if (s.kind == "return") v.ir = convert_ir(v,u.output);
            if (s.kind == "set") v.ir = convert_ir(v,env.at(s.name));
            if (s.kind == "return" && !v.ir.empty() && v.ir.back().kind == "call" && v.ir.back().arg == u.name) {
                // Start over with new inputs, which are the operands of this node.
                v.ir.back() = u.inputs.empty() ? Op{"const","0"} : Op{"record",u.name,u.inputs.size()};
                step.kind = "again";
            }
            step.value = tree(v.ir,names,p);
            if (s.kind == "if") {
                if (step.value.is("const")) {
                    // The frontend has already checked both branches.
                    for (auto &part : steps(step.value.arg == "0" ? s.no : s.yes,names,env,u,p)) out.push_back(part);
                    continue;
                }
                step.yes = steps(s.yes,names,env,u,p);
                step.no = steps(s.no,names,env,u,p);
            } else if (s.kind == "while") {
                if (step.value.is("const") && step.value.arg == "0") continue;
                step.yes = steps(s.yes,names,env,u,p);
            } else if (s.kind == "for") {
                string type = element_type(v.type);
                auto inner = names;
                Env inside = env;
                step.var = inner[s.name] = new_local(type == "Decimal");
                inside[s.name] = type;
                if (step.value.is("call") && p.units.at(step.value.arg).code.symbol == "range_int") {
                    // Count instead of making a list of the numbers.
                    step.kind = "count";
                    step.stop = step.value.in[1];
                    Node start = step.value.in[0];
                    step.value = start;
                } else step.cursor = new_local(false);
                step.limit = new_local(false);
                step.yes = steps(s.yes,inner,inside,u,p);
                if (!step.yes.empty()) {
                    std::set<int> changing = {step.var,step.cursor,step.limit};
                    defined(step.yes,changing);
                    Step &first = step.yes.front();
                    if (hoist(first.value,changing,step.before) && first.kind == "count") hoist(first.stop,changing,step.before);
                }
            } else if (s.kind == "let" || s.kind == "var") {
                step.var = names[s.name] = new_local(v.type == "Decimal");
                env[s.name] = v.type;
            } else if (s.kind == "set") step.var = names.at(s.name);
            out.push_back(std::move(step));
        }
        return out;
    }

    // ----- Where values are used, and what they can stay in
    void touch(int var, int pos, bool read) {
        Local &l = locals[static_cast<size_t>(var)];
        if (l.first < 0) l.first = pos;
        l.last = std::max(l.last,pos);
        l.weight += weight;
        l.uses += read;
        for (auto &loop : loops) if (l.first < loop.first) loop.second.insert(var);
    }
    static bool overwrites(const Node &n) {
        static const std::set<string> quiet = {"const","float","text","load","and","or","choose","with","list","record","field","index",
            "idiv","imod","to-int","append","append-number","append-own","append-number-own","itof","fneg","neg","pos","not","+","-","*","==","!=","<","<=",">",">=",
            "f+","f-","f*","f/","f==","f!=","f<","f<=","f>","f>="};
        if (n.is("size")) return n.arg == "Text";
        if (n.is("to-text")) return n.arg != "Bool";
        return !quiet.count(n.kind);
    }
    void visit(Node &n) {
        for (size_t i=0; i<n.in.size(); ++i) {
            visit(n.in[i]);
            if (n.is("with") && i == 0) touch(n.var,++clock,false);
        }
        n.pos = ++clock;
        // A value read from a local is used by the node above.
        for (const auto &in : n.in) if (in.is("load")) touch(in.var,n.pos,true);
        if (overwrites(n)) calls.emplace_back(n.pos,weight);
    }
    void visit(vector<Step> &body) {
        for (auto &s : body) {
            if (s.kind == "while") {
                // The condition stands after the statements, where each round ends.
                start_loop(10);
                visit(s.yes);
                visit(s.value);
                s.pos = ++clock;
                if (s.value.is("load")) touch(s.value.var,s.pos,true);
                end_loop(10);
                continue;
            }
            visit(s.value);
            if (s.kind == "count") visit(s.stop);
            s.pos = ++clock;
            if (s.value.is("load")) touch(s.value.var,s.pos,true);
            if (s.kind == "count" && s.stop.is("load")) touch(s.stop.var,s.pos,true);
            if (s.kind == "let" || s.kind == "var" || s.kind == "set") touch(s.var,s.pos,false);
            else if (s.kind == "if") { visit(s.yes); visit(s.no); }
            else if (s.kind == "for" || s.kind == "count") {
                if (s.cursor >= 0) touch(s.cursor,s.pos,false); else touch(s.var,s.pos,false);
                const bool limited = s.kind == "for" || !s.stop.is("const");
                if (limited) touch(s.limit,s.pos,false);
                visit(s.before);
                start_loop(10);
                if (s.cursor >= 0) { touch(s.cursor,++clock,true); touch(s.var,++clock,false); }
                visit(s.yes);
                s.end = ++clock;
                touch(s.cursor >= 0 ? s.cursor : s.var,s.end,true);
                if (limited) touch(s.limit,s.end,true);
                end_loop(10);
            }
        }
    }
    void start_loop(double factor) { loops.emplace_back(++clock,std::set<int>()); weight *= factor; }
    void end_loop(double factor) {
        ++clock;
        for (int var : loops.back().second) { Local &l = locals[static_cast<size_t>(var)]; l.last = std::max(l.last,clock); }
        loops.pop_back();
        weight /= factor;
    }
    void choose_registers() {
        vector<int> order;
        for (size_t i=0; i<locals.size(); ++i) if (locals[i].uses) order.push_back(static_cast<int>(i));
        std::stable_sort(order.begin(),order.end(),[&](int a, int c) { return locals[static_cast<size_t>(a)].weight > locals[static_cast<size_t>(c)].weight; });
        vector<double> sums(1,0);
        for (const auto &call : calls) sums.push_back(sums.back() + call.second);
        auto before = [&](int pos) { // Calls up to a position.
            return static_cast<size_t>(std::upper_bound(calls.begin(),calls.end(),pos,[](int value, const std::pair<int,double> &call) { return value < call.first; }) - calls.begin());
        };
        static const vector<int> passed = {R11,R10,R9}, kept = {RBX,R12,R13,R14,R15}, xmm = {8,9,10,11,12,13,14,15};
        vector<std::map<int,int>> used(32); // First and last position by register. XMM registers follow.
        auto open = [&](int r, const Local &l) {
            const auto &taken = used[static_cast<size_t>(r)];
            auto next = taken.lower_bound(l.first);
            if (next != taken.end() && next->first <= l.last) return false;
            return next == taken.begin() || std::prev(next)->second < l.first;
        };
        for (int var : order) {
            Local &l = locals[static_cast<size_t>(var)];
            double crossing = 2 * (sums[before(l.last - 1)] - sums[before(l.first)]), best = l.weight;
            int chosen = -1;
            for (int r : l.decimal ? xmm : passed)
                if (crossing < best && open(l.decimal ? r + 16 : r,l)) { best = crossing; chosen = r; break; }
            if (!l.decimal && (chosen < 0 || crossing > 0))
                for (int r : kept) {
                    double cost = saved >> r & 1 ? 0 : 2;
                    if (cost < best && open(r,l)) { best = cost; chosen = r; if (!cost) break; }
                }
            if (chosen < 0) continue;
            l.place = chosen;
            used[static_cast<size_t>(l.decimal ? chosen + 16 : chosen)][l.first] = l.last;
            if (!l.decimal && std::count(kept.begin(),kept.end(),chosen)) saved |= uint32_t(1) << chosen;
            else passing.push_back(var);
        }
    }

    // ----- Places
    int32_t new_slot() {
        if (!free_slots.empty()) { int32_t s = free_slots.back(); free_slots.pop_back(); return s; }
        if (frame >= INT32_MAX - 64) throw Error("too many native locals");
        frame += 8;
        return -frame;
    }
    Memory home(int var) {
        Local &l = locals[static_cast<size_t>(var)];
        if (!l.slot) { frame += 8; l.slot = -frame; }
        return framed(l.slot);
    }
    void release(Place &p) {
        if (p.kind == Place::gpr) busy &= ~(uint32_t(1) << p.at);
        else if (p.kind == Place::xmm) busy_xmm &= ~(uint32_t(1) << p.at);
        else if (p.kind == Place::slot) free_slots.push_back(p.at);
        p = {};
    }
    void spill(Place &p) {
        if (p.kind != Place::gpr && p.kind != Place::xmm) return;
        int32_t s = new_slot();
        bool argument = p.argument;
        if (p.kind == Place::gpr) rm(0x89,p.at,framed(s)); else store_xmm(p.at,framed(s));
        release(p);
        p.kind = Place::slot; p.at = s; p.argument = argument;
    }
    // Before code that may not run, as what it moves would only be known there.
    void spill_all() { for (Place *p : live) spill(*p); }
    int take() {
        static const int pool[] = {RCX,RSI,RDI,R8,R9,R10,R11};
        for (;;) {
            for (int r : pool) if (!(busy >> r & 1)) { busy |= uint32_t(1) << r; return r; }
            auto it = std::find_if(live.begin(),live.end(),[](Place *p) { return p->kind == Place::gpr && !p->pinned; });
            if (it == live.end()) throw Error("internal error: no free register");
            spill(**it);
        }
    }
    int take_xmm() {
        for (;;) {
            for (int r = 2; r < 8; ++r) if (!(busy_xmm >> r & 1)) { busy_xmm |= uint32_t(1) << r; return r; }
            auto it = std::find_if(live.begin(),live.end(),[](Place *p) { return p->kind == Place::xmm && !p->pinned; });
            if (it == live.end()) throw Error("internal error: no free register");
            spill(**it);
        }
    }
    static Place in_gpr(int r) { Place p; p.kind = Place::gpr; p.at = r; return p; }
    static Place in_xmm(int r) { Place p; p.kind = Place::xmm; p.at = r; return p; }
    static Place of_number(uint64_t n) { Place p; p.kind = Place::number; p.bits = n; return p; }
    // Where a value really is: locals are a register or a slot.
    Place actual(const Place &p) {
        if (p.kind != Place::local) return p;
        const Local &l = locals[static_cast<size_t>(p.at)];
        if (l.place >= 0) return l.decimal ? in_xmm(l.place) : in_gpr(l.place);
        Place out;
        out.kind = Place::slot; out.at = home(p.at).offset;
        return out;
    }
    void copy_to(int r, const Place &given) {
        Place p = actual(given);
        if (p.kind == Place::number || p.kind == Place::decimal) move_number(r,p.bits);
        else if (p.kind == Place::text) rm(0x8d,r,{0,0,-1,p.label});
        else if (p.kind == Place::gpr) move(r,p.at);
        else if (p.kind == Place::xmm) from_xmm(r,p.at);
        else rm(0x8b,r,framed(p.at));
    }
    void copy_to_xmm(int x, const Place &given) {
        Place p = actual(given);
        if (p.kind == Place::number || p.kind == Place::decimal) {
            if (p.bits) load_xmm(x,{0,0,-1,decimal_label(p.bits)}); else rr(0x0f57,x,x,false);
        } else if (p.kind == Place::gpr) to_xmm(x,p.at);
        else if (p.kind == Place::xmm) move_xmm(x,p.at);
        else if (p.kind == Place::slot) load_xmm(x,framed(p.at));
        else { copy_to(RAX,p); to_xmm(x,RAX); }
    }
    // The register of a value, which stays there while it is held.
    int reg(Held &h) {
        h.p.pinned = true;
        Place p = actual(h.p);
        if (p.kind == Place::gpr) return p.at;
        return own(h);
    }
    // The same for a register that may be changed.
    int own(Held &h) {
        if (h.p.kind != Place::gpr) {
            int r = take();
            copy_to(r,h.p);
            release(h.p);
            h.p = in_gpr(r);
        }
        h.p.pinned = true;
        return h.p.at;
    }
    int reg_xmm(Held &h) {
        h.p.pinned = true;
        Place p = actual(h.p);
        return p.kind == Place::xmm ? p.at : own_xmm(h);
    }
    int own_xmm(Held &h) {
        if (h.p.kind != Place::xmm) {
            int x = take_xmm();
            copy_to_xmm(x,h.p);
            release(h.p);
            h.p = in_xmm(x);
        }
        h.p.pinned = true;
        return h.p.at;
    }
    // op reg, value for add 0, or 1, and 4, sub 5, xor 6 and cmp 7.
    void combine(int group, int r, Held &h) {
        Place p = actual(h.p);
        if (p.kind == Place::number && fits(p.bits)) {
            if (group == 7 && !p.bits) rr(0x85,r,r);
            else with_number(group,r,static_cast<int32_t>(static_cast<int64_t>(p.bits)));
        } else if (p.kind == Place::slot) rm(static_cast<uint32_t>(group * 8 + 3),r,framed(p.at));
        else rr(static_cast<uint32_t>(group * 8 + 3),r,reg(h));
    }
    void combine_xmm(int op, int x, Held &h, int lead = 0xf2) {
        Place p = actual(h.p);
        uint32_t code = 0x0f00 | static_cast<uint32_t>(op);
        if (p.kind == Place::number || p.kind == Place::decimal) rm(code,x,{0,0,-1,decimal_label(p.bits)},false,lead);
        else if (p.kind == Place::slot) rm(code,x,framed(p.at),false,lead);
        else rr(code,x,reg_xmm(h),false,lead);
    }

    // ----- Calls
    struct Transfer { Place from; int to; bool xmm; };
    // Fill registers whose old contents may be needed for others.
    void transfer(vector<Transfer> moves) {
        for (auto &m : moves) m.from = actual(m.from);
        while (!moves.empty()) {
            size_t chosen = moves.size();
            for (size_t i=0; i<moves.size() && chosen == moves.size(); ++i) {
                bool needed = false;
                for (size_t j=0; j<moves.size(); ++j)
                    if (i != j && moves[j].from.at == moves[i].to && moves[j].from.kind == (moves[i].xmm ? Place::xmm : Place::gpr)) needed = true;
                if (!needed) chosen = i;
            }
            if (chosen == moves.size()) {
                // Only circles are left.
                copy_to(RAX,moves[0].from);
                moves[0].from = in_gpr(RAX);
                continue;
            }
            const Transfer &m = moves[chosen];
            if (m.xmm) copy_to_xmm(m.to,m.from); else copy_to(m.to,m.from);
            moves.erase(moves.begin() + static_cast<std::ptrdiff_t>(chosen));
        }
    }
    vector<int> crossing(int pos) const {
        vector<int> out;
        for (int var : passing) {
            const Local &l = locals[static_cast<size_t>(var)];
            if (l.first < pos && l.last > pos) out.push_back(var);
        }
        return out;
    }
    void keep(const vector<int> &vars, bool store) {
        for (int var : vars) {
            const Local l = locals[static_cast<size_t>(var)];
            Memory m = home(var);
            if (l.decimal) { if (store) store_xmm(l.place,m); else load_xmm(l.place,m); }
            else rm(store ? 0x89 : 0x8b,l.place,m);
        }
    }
    // Call code with arguments as in C, starting with the register after the first
    // skipped ones. The result stays in RAX or XMM0.
    void call_with(int pos, std::deque<Held> &args, const vector<bool> &is_decimal, size_t skipped, const std::function<void()> &target) {
        static const int order[] = {RDI,RSI,RDX,RCX,R8,R9};
        for (auto &a : args) a.p.argument = true;
        for (Place *p : live) if (!p->argument) spill(*p);
        auto across = crossing(pos);
        keep(across,true);
        vector<Transfer> moves;
        size_t whole = skipped, decimal = 0, stacked = 0;
        for (size_t i=0; i<args.size(); ++i) {
            if (is_decimal[i] && decimal < 8) moves.push_back({args[i].p,static_cast<int>(decimal++),true});
            else if (!is_decimal[i] && whole < 6) moves.push_back({args[i].p,order[whole++],false});
            else { copy_to(RAX,args[i].p); rm(0x89,RAX,{RSP,static_cast<int32_t>(8 * stacked++)}); }
        }
        outgoing = std::max(outgoing,8 * stacked);
        transfer(std::move(moves));
        target();
        args.clear();
        keep(across,false);
    }
    void operation(const string &name, int pos, std::deque<Held> &args) {
        call_with(pos,args,vector<bool>(args.size()),1,[&] { operations_address(); call("operation:" + name); });
    }
    Place result() { int r = take(); move(r,RAX); return in_gpr(r); }
    Place result_xmm() { int x = take_xmm(); move_xmm(x,0); return in_xmm(x); }
    Place call_unit(const Node &n, std::deque<Held> &args, const Unit &target) {
        vector<bool> is_decimal;
        for (const auto &input : target.inputs) is_decimal.push_back(input.second == "Decimal");
        bool own = target.external && target.code.kind.empty();
        call_with(n.pos,args,is_decimal,own ? 1 : 0,[&] {
            if (!target.external) call("unit:" + target.name);
            else if (own) { operations_address(); call("operation:" + target.code.symbol); }
            else {
                b({0xb8}); number(static_cast<uint64_t>(std::count(is_decimal.begin(),is_decimal.end(),true)),4);
                b({0xff,0x15}); relative("external:" + target.name);
                const string &kind = target.code.kind;
                if (kind == "void") b({0xb8,1,0,0,0});
                else if (target.output != "Decimal" && target.output == "Bool") b({0x85,0xc0,0x0f,0x95,0xc0,0x0f,0xb6,0xc0});
                else if (kind == "int") b({0x48,0x63,0xc0});
                else if (kind == "unsigned") b({0x89,0xc0});
                else if (kind == "text") { b({0x48,0x89,0xc6}); operations_address(); call("operation:adopt_text"); }
            }
            if (own && target.output == "Bool") b({0x85,0xc0,0x0f,0x95,0xc0,0x0f,0xb6,0xc0});
        });
        return target.output == "Decimal" ? result_xmm() : result();
    }
    // Take memory for a value from the free places of its size, in RAX.
    void allocate_inline(size_t size, bool plain) {
        string slow = fresh(), done = fresh();
        const Memory heap{0,0,-1,"global:heap"};
        if (size <= 256) {
            int32_t run = static_cast<int32_t>(((plain ? 40 : 0) + (size - 1) / 16) * 32);
            rm(0x8b,RDX,heap);
            rm(0x8b,RAX,{RDX,run});
            rm(0x3b,RAX,{RDX,run+8}); condition(0x83,slow);
            rm(0x81,0,{RDX,run}); number((size + 15) / 16 * 16,4);
        } else jump(slow);
        label(done);
        cold.push_back([=] {
            label(slow);
            b({0x68}); number(plain,4); b({0x68}); number(size,4);
            call("runtime:keep:alloc");
            with_number(0,RSP,16);
            jump(done);
        });
    }
    bool holds_numbers(const string &type, const Program &p) const {
        for (const auto &field : p.records.at(type).fields) if (!holds_number(field.second)) return false;
        return true;
    }
    static bool holds_number(const string &type) { return primitive(type) && type != "Text"; }
    void put_in(const Memory &m, Held &h) {
        Place p = actual(h.p);
        if (p.kind == Place::gpr) rm(0x89,p.at,m);
        else if (p.kind == Place::xmm) store_xmm(p.at,m);
        else if ((p.kind == Place::number || p.kind == Place::decimal) && fits(p.bits)) { rm(0xc7,0,m); number(p.bits,4); }
        else { copy_to(RDX,p); rm(0x89,RDX,m); }
    }
    Place make(const Node &n, std::deque<Held> &in) {
        // A list points to [length, data]. Two slots before data hold the used and
        // allocated element counts of a buffer that appended lists can share.
        const bool list = n.is("list");
        const size_t count = in.size(), header = list ? 4 : 0;
        // A list may get another buffer later, which the collector has to find.
        allocate_inline(std::max<size_t>((count + header) * 8,8),!list && holds_numbers(n.arg,*building));
        Held made(*this,result());
        int r = reg(made);
        auto at = [&](size_t i) { return Memory{r,static_cast<int32_t>(8 * i)}; };
        if (list) {
            for (size_t i : {size_t(0),size_t(2),size_t(3)}) { rm(0xc7,0,at(i)); number(count,4); }
            rm(0x8d,RDX,at(4)); rm(0x89,RDX,at(1));
        }
        for (size_t i=0; i<count; ++i) put_in(at(i + header),in[i]);
        return made.leave();
    }
    Place append(const Node &n, Held &list, Held &value) {
        // A list that nothing else refers to gets its new length itself.
        const bool number = n.kind.rfind("append-number",0) == 0, alone = n.kind.size() > 4 && n.kind.compare(n.kind.size()-4,4,"-own") == 0;
        string slow = fresh(), done = fresh();
        if (actual(value.p).kind != Place::gpr && actual(value.p).kind != Place::xmm) own(value);
        int from = reg(list);
        Place given = actual(value.p);
        value.p.pinned = true;
        Held data(*this,in_gpr(take()));
        int d = reg(data);
        rm(0x8b,RAX,{from,0});
        rm(0x8b,d,{from,8});
        rr(0x85,RAX,RAX); condition(0x84,slow);
        rm(0x3b,RAX,{d,-16}); condition(0x85,slow);
        rm(0x3b,RAX,{d,-8}); condition(0x8d,slow);
        if (given.kind == Place::gpr) rm(0x89,given.at,{d,0,RAX}); else store_xmm(given.at,{d,0,RAX});
        rm(0xff,0,{d,-16});
        if (alone) { rm(0xff,0,{from,0}); move(RAX,from); }
        else {
            allocate_inline(16,false);
            rm(0x89,d,{RAX,8});
            rm(0x8b,RDX,{d,-16});
            rm(0x89,RDX,{RAX,0});
        }
        label(done);
        const string name = string("runtime:keep:append") + (number ? "_number" : "") + (alone ? "_own" : "");
        cold.push_back([=] {
            label(slow);
            if (given.kind == Place::gpr) push_register(given.at);
            else { from_xmm(RAX,given.at); push_register(RAX); }
            push_register(from);
            call(name);
            with_number(0,RSP,16);
            jump(done);
        });
        move(d,RAX);
        return data.leave();
    }

    // ----- Expressions
    static uint8_t code_of(const string &op) {
        static const std::map<string,uint8_t> cc = {{"==",4},{"!=",5},{"<",12},{"<=",14},{">",15},{">=",13}};
        return cc.at(op);
    }
    static uint8_t swapped(uint8_t cc) { return cc == 12 ? 15 : cc == 15 ? 12 : cc == 14 ? 13 : cc == 13 ? 14 : cc; }
    // Compare two whole numbers and give the condition that is then true.
    uint8_t compare_numbers(const Node &n) {
        Held a(*this,value(n.in[0])), c(*this,value(n.in[1]));
        uint8_t cc = code_of(n.kind);
        Place left = actual(a.p), right = actual(c.p);
        if (left.kind == Place::number && right.kind != Place::number) { combine(7,reg(c),a); return swapped(cc); }
        if (left.kind == Place::slot && right.kind == Place::number && fits(right.bits)) {
            rm(0x81,7,framed(left.at)); number(right.bits,4);
        } else combine(7,reg(a),c);
        return cc;
    }
    // Compare texts. Most differ in the first byte. Leaves the sign of the order in EAX.
    void compare_texts(const Node &n) {
        std::deque<Held> in;
        for (const auto &part : n.in) in.emplace_back(*this,value(part));
        if (n.is("text==") || n.is("text!=")) {
            operation("text_differs",n.pos,in);
        } else {
            call_with(n.pos,in,{false,false},0,[&] { external("strcmp"); });
        }
    }
    static bool decides(const Node &n) { return n.is("and") || n.is("or") || n.is("not") || comparison(n.kind) || n.kind.rfind("text",0) == 0 ||
        (n.kind[0] == 'f' && comparison(n.kind.substr(1))) || n.is("map-has"); }
    // Jump to a label when a condition has the wanted value.
    void branch(const Node &n, const string &to, bool when) {
        if (n.is("const")) { if ((n.arg != "0") == when) jump(to); return; }
        if (n.is("not")) { branch(n.in[0],to,!when); return; }
        if (n.is("and") || n.is("or")) {
            spill_all();
            if (n.is("and") == !when) { branch(n.in[0],to,when); branch(n.in[1],to,when); return; }
            string skip = fresh();
            branch(n.in[0],skip,!when); branch(n.in[1],to,when);
            label(skip);
            return;
        }
        if (comparison(n.kind)) {
            uint8_t cc = compare_numbers(n);
            condition(static_cast<uint8_t>(0x80 | (when ? cc : cc ^ 1)),to);
            return;
        }
        if (n.kind[0] == 'f' && comparison(n.kind.substr(1))) {
            const string op = n.kind.substr(1);
            compare_decimals(n,op);
            if (op == "==" || op == "!=") {
                // Parity marks a comparison with a value that is not a number.
                if ((op == "==") == when) {
                    string skip = fresh();
                    condition(0x8a,skip); condition(0x84,to); label(skip);
                } else { condition(0x8a,to); condition(0x85,to); }
            } else {
                bool strict = op == "<" || op == ">";
                condition(static_cast<uint8_t>(0x80 | (strict ? (when ? 7 : 6) : (when ? 3 : 2))),to);
            }
            return;
        }
        if (n.kind.size() > 4 && n.kind.rfind("text",0) == 0) {
            compare_texts(n);
            rr(0x85,RAX,RAX,false);
            uint8_t cc = code_of(n.kind.substr(4));
            condition(static_cast<uint8_t>(0x80 | (when ? cc : cc ^ 1)),to);
            return;
        }
        if (n.is("map-has")) {
            find_in_map(n);
            rr(0x85,RAX,RAX);
        } else {
            Held v(*this,value(n));
            int r = reg(v);
            rr(0x85,r,r);
        }
        condition(when ? 0x85 : 0x84,to);
    }
    void compare_decimals(const Node &n, const string &op) {
        Held a(*this,value(n.in[0])), c(*this,value(n.in[1]));
        // An order with something that is not a number must be false, as above is.
        bool swap = op == "<" || op == "<=";
        Held &left = swap ? c : a, &right = swap ? a : c;
        combine_xmm(0x2e,reg_xmm(left),right,0x66);
    }
    void find_in_map(const Node &n) {
        std::deque<Held> in;
        for (size_t i=0; i<2; ++i) in.emplace_back(*this,value(n.in[i]));
        in.emplace_back(*this,of_number(std::stoull(n.arg)));
        operation("map_find",n.pos,in);
    }
    void set_from(uint8_t cc) { b({0x0f,static_cast<uint8_t>(0x90 | cc),0xc0,0x0f,0xb6,0xc0}); }
    Place truth(const Node &n) {
        if (comparison(n.kind)) { set_from(compare_numbers(n)); return result(); }
        if (n.kind.size() > 4 && n.kind.rfind("text",0) == 0) {
            compare_texts(n);
            rr(0x85,RAX,RAX,false); set_from(code_of(n.kind.substr(4)));
            return result();
        }
        if (n.is("map-has")) { find_in_map(n); rr(0x85,RAX,RAX); set_from(5); return result(); }
        if (n.is("not") && !decides(n.in[0])) {
            Held v(*this,value(n.in[0]));
            with_number(6,own(v),1);
            return v.leave();
        }
        spill_all();
        string no = fresh(), done = fresh();
        branch(n,no,false);
        move_number(RAX,1); jump(done);
        label(no); move_number(RAX,0);
        label(done);
        return result();
    }
    // Hacker's Delight, chapter 10: divide by multiplying with a number near 2^(64+s)/d.
    static void magic(int64_t d, int64_t &multiplier, unsigned &bits) {
        __extension__ typedef unsigned __int128 Wide;
        uint64_t size = d < 0 ? uint64_t(0) - static_cast<uint64_t>(d) : static_cast<uint64_t>(d);
        const uint64_t limit = (uint64_t(1) << 63) + (d < 0);
        const uint64_t most = limit - 1 - limit % size;
        for (unsigned p = 64;; ++p) {
            Wide power = Wide(1) << p;
            uint64_t rest = static_cast<uint64_t>(power % size);
            if (power > Wide(most) * (size - rest)) {
                Wide m = (power + size - rest) / size;
                uint64_t low = static_cast<uint64_t>(m);
                multiplier = static_cast<int64_t>(d < 0 ? uint64_t(0) - low : low);
                bits = p - 64;
                return;
            }
        }
    }
    Place divide(const Node &n, Held &a, Held &c) {
        const bool rest = n.is("imod");
        if (c.p.kind == Place::number) {
            const int64_t d = static_cast<int64_t>(c.p.bits);
            if (!d) { jump(failure_at(n.count,"division by zero")); return of_number(0); }
            if (d == 1 || d == -1) {
                if (rest) return of_number(0);
                int r = own(a);
                if (d < 0) rr(0xf7,3,r);
                return a.leave();
            }
            const uint64_t size = d < 0 ? uint64_t(0) - c.p.bits : c.p.bits;
            if (!(size & (size - 1))) {
                unsigned k = 0;
                while ((uint64_t(1) << k) != size) ++k;
                // Add size - 1 to negative numbers, so that shifting rounds to zero.
                int from = reg(a);
                move(RAX,from);
                move(RDX,from);
                shift(7,RDX,63); shift(5,RDX,64 - k);
                rr(0x03,RAX,RDX);
                if (rest) {
                    if (k <= 31) with_number(4,RAX,static_cast<int32_t>(size - 1));
                    else { shift(4,RAX,64 - k); shift(5,RAX,64 - k); }
                    rr(0x2b,RAX,RDX);
                } else {
                    if (k < 64) shift(7,RAX,k);
                    if (d < 0) rr(0xf7,3,RAX);
                }
            } else {
                int64_t multiplier;
                unsigned bits;
                magic(d,multiplier,bits);
                int from = reg(a);
                move_number(RAX,static_cast<uint64_t>(multiplier));
                rr(0xf7,5,from);
                if (d > 0 && multiplier < 0) rr(0x03,RDX,from);
                if (d < 0 && multiplier > 0) rr(0x2b,RDX,from);
                shift(7,RDX,bits);
                move(RAX,RDX); shift(5,RAX,63); rr(0x03,RDX,RAX);
                if (rest) {
                    if (fits(c.p.bits)) { rr(0x69,RDX,RDX); number(c.p.bits,4); }
                    else { move_number(RAX,c.p.bits); rr(0x0faf,RDX,RAX); }
                    move(RAX,from); rr(0x2b,RAX,RDX);
                } else move(RAX,RDX);
            }
            a.p.pinned = false;
            release(a.p);
            return result();
        }
        int divisor = reg(c), from = reg(a);
        string large = fresh(), done = fresh();
        rr(0x85,divisor,divisor); condition(0x84,failure_at(n.count,"division by zero"));
        // Division of numbers below 2^32 takes a fraction of the time.
        move(RAX,from); move(RDX,from); rr(0x0b,RDX,divisor); shift(5,RDX,32);
        condition(0x85,large);
        rr(0xf7,6,divisor,false);
        label(done);
        cold.push_back([=] {
            string normal = fresh();
            label(large);
            // Dividing the minimum Int by -1 would trap, so wrap instead.
            with_number(7,divisor,-1); condition(0x85,normal);
            rr(0xf7,3,RAX); rr(0x31,RDX,RDX,false); jump(done);
            label(normal); b({0x48,0x99}); rr(0xf7,7,divisor); jump(done);
        });
        if (rest) move(RAX,RDX);
        release(a.p); release(c.p);
        return result();
    }
    Place index(const Node &n, Held &list, Held &at) {
        int from = reg(list);
        Place i = actual(at.p);
        bool fixed = i.kind == Place::number && i.bits < (1u << 27);
        string bad = failure_at(n.count,"list index out of bounds");
        if (fixed) { rm(0x81,7,{from,0}); number(i.bits,4); condition(0x86,bad); }
        else { int r = reg(at); rm(0x3b,r,{from,0}); condition(0x83,bad); } // Negative numbers are large without sign.
        int to = list.p.kind == Place::gpr ? from : take();
        rm(0x8b,to,{from,8});
        rm(0x8b,to,fixed ? Memory{to,static_cast<int32_t>(8 * i.bits)} : Memory{to,0,reg(at)});
        if (list.p.kind == Place::gpr) return list.leave();
        return in_gpr(to);
    }
    Place concat(const Node &n) {
        std::deque<Held> in;
        for (const auto &part : n.in) in.emplace_back(*this,value(part));
        const size_t count = in.size();
        if (count <= 4) {
            uint64_t kinds = 0;
            for (size_t i=0; i<count; ++i) kinds |= static_cast<uint64_t>(n.arg[i] - '0') << 3 * i;
            while (in.size() < 4) in.emplace_back(*this,of_number(0));
            in.emplace_back(*this,of_number(kinds | count << 12));
            operation("concat_few",n.pos,in);
            return result();
        }
        // The parts go into slots that follow each other, in pairs of kind and value.
        frame += static_cast<int32_t>(16 * count);
        int32_t at = -frame;
        for (size_t i=0; i<in.size(); ++i) {
            int32_t offset = at + static_cast<int32_t>(16 * i);
            rm(0xc7,0,framed(offset)); number(static_cast<uint64_t>(n.arg[i] - '0'),4);
            put_in(framed(offset + 8),in[i]);
        }
        in.clear();
        int r = take();
        rm(0x8d,r,framed(at));
        in.emplace_back(*this,in_gpr(r));
        in.emplace_back(*this,of_number(count));
        operation("concat_many",n.pos,in);
        return result();
    }
    // A Decimal argument of an operation is passed as its address.
    Place decimal_text(const string &name, const Node &n) {
        std::deque<Held> in;
        in.emplace_back(*this,value(n.in[0]));
        if (n.in.size() > 1) {
            in.emplace_back(*this,value(n.in[1]));
            int places = reg(in[1]);
            with_number(7,places,100); condition(0x87,failure_at(n.count,"decimal places must be 0 to 100"));
            in[1].p.pinned = false;
        }
        frame += 8;
        int32_t at = -frame;
        put_in(framed(at),in[0]);
        release(in[0].p);
        int r = take();
        rm(0x8d,r,framed(at));
        in[0].p = in_gpr(r);
        operation(name,n.pos,in);
        return result();
    }
    Place value(const Node &n) {
        const string &k = n.kind;
        if (k == "const") return of_number(bits_of(n));
        if (k == "float") { Place p = of_number(bits_of(n)); p.kind = Place::decimal; return p; }
        if (k == "text") { Place p; p.kind = Place::text; p.label = text_label(n.arg); return p; }
        if (k == "load") { Place p; p.kind = Place::local; p.at = n.var; return p; }
        if (decides(n)) return truth(n);
        if (k == "with") {
            assign(n.var,n.in[0]);
            Held v(*this,value(n.in[1]));
            settle(v);
            return v.leave();
        }
        if (k == "choose") {
            const bool decimal = n.arg == "Decimal";
            spill_all();
            string no = fresh(), done = fresh();
            branch(n.in[0],no,false);
            { Held v(*this,value(n.in[1])); if (decimal) copy_to_xmm(0,v.p); else copy_to(RAX,v.p); }
            jump(done); label(no);
            { Held v(*this,value(n.in[2])); if (decimal) copy_to_xmm(0,v.p); else copy_to(RAX,v.p); }
            label(done);
            return decimal ? result_xmm() : result();
        }
        if (k == "concat") return concat(n);
        if (k == "to-text" && n.arg == "Decimal") return decimal_text("decimal_text",n);
        if (k == "to-fixed") return decimal_text("places_text",n);
        std::deque<Held> in;
        for (const auto &part : n.in) in.emplace_back(*this,value(part));
        if (k == "list" || k == "record") return make(n,in);
        if (k == "call") return call_unit(n,in,building->units.at(n.arg));
        if (k == "+" || k == "-" || k == "*") return arithmetic(k,in[0],in[1]);
        if (k == "f+" || k == "f-" || k == "f*" || k == "f/") {
            int x = own_xmm(in[0]);
            combine_xmm(decimal_code(k),x,in[1]);
            return in[0].leave();
        }
        if (k == "neg") { rr(0xf7,3,own(in[0])); return in[0].leave(); }
        if (k == "fneg") {
            int r = own(in[0]);
            rr(0x0fba,7,r); number(63,1); // Change the sign bit.
            return in[0].leave();
        }
        if (k == "itof") {
            int r = reg(in[0]), x = take_xmm();
            rr(0x0f57,x,x,false);
            rr(0x0f2a,x,r,true,0xf2);
            return in_xmm(x);
        }
        if (k == "to-int") return to_int(n,in[0]);
        if (k == "idiv" || k == "imod") return divide(n,in[0],in[1]);
        if (k == "index") return index(n,in[0],in[1]);
        if (k == "field" || (k == "size" && n.arg != "Text")) {
            int from = reg(in[0]);
            Memory m{from,k == "field" ? static_cast<int32_t>(8 * n.count) : 0};
            if (in[0].p.kind == Place::gpr) { rm(0x8b,from,m); return in[0].leave(); }
            int r = take();
            rm(0x8b,r,m);
            return in_gpr(r);
        }
        if (k == "append" || k == "append-number" || k == "append-own" || k == "append-number-own") return append(n,in[0],in[1]);
        if (k == "to-text" && n.arg == "Bool") {
            int r = reg(in[0]);
            string yes = fresh();
            rr(0x85,r,r);
            rm(0x8d,RAX,{0,0,-1,text_label("true")}); condition(0x85,yes);
            rm(0x8d,RAX,{0,0,-1,text_label("false")}); label(yes);
            in.clear();
            return result();
        }
        if (k == "map-get") {
            // The fallback waits during the search.
            Held fallback(*this,in[2].leave());
            in.pop_back();
            in.emplace_back(*this,of_number(std::stoull(n.arg)));
            settle(fallback);
            spill(fallback.p);
            operation("map_find",n.pos,in);
            int r = own(fallback);
            string missing = fresh();
            rr(0x85,RAX,RAX); condition(0x84,missing);
            rm(0x8b,r,{RAX,0});
            label(missing);
            return fallback.leave();
        }
        static const std::map<string,string> names = {{"to-text","int_text"},{"split-text","split_text"},{"size","text_size"},{"join-text","join_text"},
            {"map-new","map_new"},{"map-keys","map_keys"},{"map-put","map_put"},{"map-remove","map_remove"},
            {"map-put-own","map_put_own"},{"map-remove-own","map_remove_own"},{"map-at","map_at"}};
        auto name = names.find(k);
        if (name == names.end()) throw Error("unknown native operation " + k);
        if (k.rfind("map-",0) == 0 && k != "map-new") in.emplace_back(*this,of_number(std::stoull(n.arg)));
        if (k == "map-at") {
            Place where;
            where.kind = Place::text; where.label = text_label(source_location(static_cast<int>(n.count)));
            in.emplace_back(*this,where);
        }
        operation(name->second,n.pos,in);
        return result();
    }
    static int decimal_code(const string &k) { return k == "f+" ? 0x58 : k == "f-" ? 0x5c : k == "f*" ? 0x59 : 0x5e; }
    Place arithmetic(const string &k, Held &a, Held &c) {
        if (k != "-" && (a.p.kind == Place::number || (a.p.kind != Place::gpr && c.p.kind == Place::gpr))) return arithmetic_in_order(k,c,a);
        return arithmetic_in_order(k,a,c);
    }
    Place arithmetic_in_order(const string &k, Held &a, Held &c) {
        Place left = actual(a.p), right = actual(c.p);
        bool small_number = right.kind == Place::number && fits(right.bits) && right.bits != uint64_t(INT64_MIN);
        if (k != "*" && a.p.kind != Place::gpr && left.kind == Place::gpr) {
            // Keep the operands and write the result to another register.
            int64_t n = static_cast<int64_t>(right.bits);
            if (small_number && n != INT32_MIN) {
                int r = take();
                rm(0x8d,r,{left.at,static_cast<int32_t>(k == "+" ? n : -n)});
                return in_gpr(r);
            }
        }
        int r = own(a);
        if (k != "*") combine(k == "+" ? 0 : 5,r,c);
        else multiply(r,c);
        return a.leave();
    }
    void multiply(int r, Held &c) {
        Place p = actual(c.p);
        if (p.kind == Place::number && p.bits && !(p.bits & (p.bits - 1))) {
            unsigned k = 0;
            while ((uint64_t(1) << k) != p.bits) ++k;
            shift(4,r,k);
        } else if (p.kind == Place::number && fits(p.bits)) { rr(0x69,r,r); number(p.bits,4); }
        else if (p.kind == Place::slot) rm(0x0faf,r,framed(p.at));
        else rr(0x0faf,r,reg(c));
    }
    Place to_int(const Node &n, Held &given) {
        int x = reg_xmm(given), r = take();
        string rare = fresh(), fine = fresh();
        // The instruction gives the minimum Int for NaN and out-of-range input.
        rr(0x0f2c,r,x,true,0xf2);
        with_number(7,r,1); condition(0x80,rare);
        label(fine);
        int line = static_cast<int>(n.count);
        cold.push_back([=] {
            label(rare);
            from_xmm(RAX,x);
            move_number(RDX,0xc3e0000000000000ull); // -2^63 as a Decimal
            rr(0x3b,RAX,RDX); condition(0x84,fine);
            runtime_error(line,"Decimal outside Int range");
        });
        return in_gpr(r);
    }
    // Copy a value out of a local, which may change or end.
    void settle(Held &h) {
        if (h.p.kind != Place::local) return;
        if (locals[static_cast<size_t>(h.p.at)].decimal) own_xmm(h); else own(h);
    }
    static bool pure(const Node &n) {
        static const std::set<string> safe = {"const","float","text","load","+","-","*","==","!=","<","<=",">",">=","neg","pos","not","and","or",
            "f+","f-","f*","f/","fneg","itof","field","with","choose"};
        if (!safe.count(n.kind)) return false;
        for (const auto &in : n.in) if (!pure(in)) return false;
        return true;
    }
    void store(int var, const Place &p) {
        const Local &l = locals[static_cast<size_t>(var)];
        if (l.place < 0) {
            Memory m = home(var);
            Held h(*this,p);
            put_in(m,h);
            h.p = {};
        } else if (l.decimal) copy_to_xmm(l.place,p);
        else copy_to(l.place,p);
    }
    void assign(int var, const Node &n) {
        const Local l = locals[static_cast<size_t>(var)];
        if (!l.uses) {
            if (!pure(n)) { Held unused(*this,value(n)); }
            return;
        }
        // Work in the register of the value, as in set total = total + x.
        if (l.place >= 0 && n.in.size() == 2) {
            auto same = [&](const Node &part) { return part.is("load") && part.var == var; };
            const string k = n.kind;
            bool whole = k == "+" || k == "-" || k == "*", decimal = k == "f+" || k == "f-" || k == "f*" || k == "f/";
            bool turned = !same(n.in[0]) && same(n.in[1]) && k != "-" && k != "f-" && k != "f/";
            if ((whole || decimal) && (same(n.in[0]) || turned)) {
                Held other(*this,value(n.in[turned ? 0 : 1]));
                if (decimal) combine_xmm(decimal_code(k),l.place,other);
                else if (k == "*") multiply(l.place,other);
                else combine(k == "+" ? 0 : 5,l.place,other);
                return;
            }
        }
        Held v(*this,value(n));
        store(var,v.p);
    }

    // ----- Units
    void leave_unit() {
        int32_t at = -8;
        for (int r : {RBX,R12,R13,R14,R15}) if (saved >> r & 1) { rm(0x8b,r,framed(at)); at -= 8; }
        b({0xc9,0xc3});
    }
    // Give new values to the inputs. All of them are known before the first changes.
    void restart(const Node &n) {
        vector<size_t> changed;
        for (size_t i=0; i<n.in.size(); ++i) {
            bool same = n.in[i].is("load") && n.in[i].var == static_cast<int>(i);
            bool unused = !locals[i].uses && pure(n.in[i]);
            if (!same && !unused) changed.push_back(i);
        }
        if (changed.size() == 1) { assign(static_cast<int>(changed[0]),n.in[changed[0]]); return; }
        std::deque<Held> in;
        for (size_t i : changed) { in.emplace_back(*this,value(n.in[i])); settle(in.back()); }
        for (size_t i=0; i<changed.size(); ++i) if (locals[changed[i]].uses) store(static_cast<int>(changed[i]),in[i].p);
    }
    static bool stays(const Node &n) { // No call and no branch inside.
        if (overwrites(n) || n.is("and") || n.is("or") || n.is("choose") || n.is("list") || n.is("record") || n.kind.rfind("append",0) == 0) return false;
        for (const auto &in : n.in) if (!stays(in)) return false;
        return true;
    }
    size_t effort(const Node &n) const { // About how many instructions a whole number takes.
        if (n.is("const") || (n.is("load") && locals[static_cast<size_t>(n.var)].place >= 0)) return 0;
        if (n.is("+") || n.is("-")) return 1 + effort(n.in[0]) + effort(n.in[1]);
        if (n.is("*") && (n.in[0].is("const") || n.in[1].is("const"))) return 1 + effort(n.in[0]) + effort(n.in[1]);
        if (n.is("/") && n.in[1].is("const") && n.in[1].arg == "2") return 3 + effort(n.in[0]);
        return 100;
    }
    // Set a whole number under a condition without a jump, which would often be
    // guessed wrong, when the new value costs next to nothing.
    bool choose_by_move(const Step &s) {
        if (s.yes.size() != 1 || s.yes[0].kind != "set" || !comparison(s.value.kind) || !stays(s.value)) return false;
        if (!s.no.empty() && (s.no.size() != 1 || s.no[0].kind != "set" || s.no[0].var != s.yes[0].var)) return false;
        const Node &n = s.yes[0].value;
        const Local l = locals[static_cast<size_t>(s.yes[0].var)];
        // Both values are calculated, so together they may take a few instructions at most.
        if (l.decimal || l.place < 0 || effort(n) > 1 + 4*s.no.size() || (!s.no.empty() && effort(n) + effort(s.no[0].value) > 5)) return false;
        Held v(*this,value(n));
        own(v);
        uint8_t cc;
        if (s.no.empty()) cc = compare_numbers(s.value);
        else {
            Held other(*this,value(s.no[0].value));
            own(other);
            cc = compare_numbers(s.value);
            copy_to(l.place,other.p); // A move keeps the result of the comparison.
        }
        if (v.p.kind == Place::gpr) rr(0x0f40 | cc,l.place,v.p.at);
        else rm(0x0f40 | cc,l.place,framed(v.p.at));
        return true;
    }
    // Whether the code after these statements can be reached.
    bool emit(vector<Step> &body) {
        for (auto &s : body) {
            if (s.kind == "let" || s.kind == "var" || s.kind == "set") assign(s.var,s.value);
            else if (s.kind == "do") { Held unused(*this,value(s.value)); }
            else if (s.kind == "return") {
                Held v(*this,value(s.value));
                if (current->output == "Decimal") copy_to_xmm(0,v.p); else copy_to(RAX,v.p);
                leave_unit();
                return false;
            } else if (s.kind == "again") {
                restart(s.value);
                jump("tail:" + current->name);
                return false;
            } else if (s.kind == "if" && choose_by_move(s)) {
            } else if (s.kind == "if") {
                string no = fresh(), end = fresh();
                branch(s.value,no,false);
                bool open = emit(s.yes);
                if (open && !s.no.empty()) jump(end);
                label(no);
                if (!emit(s.no) && !open) return false;
                label(end);
            } else if (s.kind == "while") {
                const string top = fresh(), test = fresh();
                const bool always = s.value.is("const");
                if (!always) jump(test);
                while (bytes.size() % 16) b({0x90});
                label(top);
                const bool open = emit(s.yes);
                if (always) {
                    if (open) jump(top);
                    return false;
                }
                label(test);
                branch(s.value,top,true);
            } else loop(s);
        }
        return true;
    }
    void compare_limit(int var, int limit, const Node &stop) {
        Held a(*this,value(read(var))), c(*this,stop.is("const") ? of_number(bits_of(stop)) : value(read(limit)));
        combine(7,reg(a),c);
    }
    void loop(Step &s) {
        string top = fresh(), end = fresh();
        const bool counting = s.kind == "count";
        const int cursor = counting ? s.var : s.cursor;
        if (counting) {
            Held start(*this,value(s.value));
            Held stop(*this,value(s.stop));
            if (!s.stop.is("const")) store(s.limit,stop.p);
            store(s.var,start.p);
        } else {
            Held list(*this,value(s.value));
            int from = reg(list);
            Held data(*this,in_gpr(take())), size(*this,in_gpr(take()));
            int d = reg(data), n = reg(size);
            rm(0x8b,d,{from,8});
            rm(0x8b,n,{from,0});
            rm(0x8d,n,{d,0,n});
            store(s.cursor,data.p);
            store(s.limit,size.p);
        }
        compare_limit(cursor,s.limit,s.stop); condition(counting ? 0x8d : 0x83,end);
        emit(s.before);
        while (bytes.size() % 16) b({0x90});
        label(top);
        if (!counting && locals[static_cast<size_t>(s.var)].uses) {
            Held at(*this,value(read(s.cursor)));
            int from = reg(at);
            const Local l = locals[static_cast<size_t>(s.var)];
            if (l.place >= 0 && l.decimal) load_xmm(l.place,{from,0});
            else if (l.place >= 0) rm(0x8b,l.place,{from,0});
            else { rm(0x8b,RAX,{from,0}); rm(0x89,RAX,home(s.var)); }
        }
        if (emit(s.yes)) {
            Place p; p.kind = Place::local; p.at = cursor;
            p = actual(p);
            int step = counting ? 1 : 8;
            if (p.kind == Place::gpr) with_number(0,p.at,step);
            else { rm(0x81,0,framed(p.at)); number(static_cast<uint64_t>(step),4); }
            compare_limit(cursor,s.limit,s.stop); condition(counting ? 0x8c : 0x82,top);
        }
        label(end);
    }
    static bool repeats(const vector<Step> &body) {
        for (const auto &s : body) if (s.kind == "again" || repeats(s.yes) || repeats(s.no)) return true;
        return false;
    }
    Program *building = nullptr;
    void function(Unit &u, Program &p) {
        building = &p; current = &u;
        live.clear(); locals.clear(); passing.clear(); free_slots.clear(); cold.clear(); calls.clear(); loops.clear();
        busy = busy_xmm = saved = 0;
        frame = 0; outgoing = 0; clock = 0; weight = 1;
        std::map<string,int> names;
        Env env;
        for (const auto &input : u.inputs) {
            names[input.first] = new_local(input.second == "Decimal");
            env[input.first] = input.second;
        }
        // A unit never replaces a call of itself.
        expanding = {u.name};
        auto body = steps(u.body,names,env,u,p);
        for (size_t i=0; i<u.inputs.size(); ++i) touch(static_cast<int>(i),0,false);
        bool again = repeats(body);
        if (again) start_loop(8);
        visit(body);
        if (again) end_loop(8);
        choose_registers();
        for (const auto &l : locals) if (l.place >= 0 && !l.decimal) busy |= l.place >= R9 && l.place <= R11 ? uint32_t(1) << l.place : 0;

        // Start each unit on a cache line, so speed does not depend on the size
        // of preceding code. The code segment itself is page aligned.
        while (bytes.size() % 64) b({0xcc});
        label("unit:" + u.name);
        b({0x55,0x48,0x89,0xe5,0x48,0x81,0xec});
        size_t allocation = bytes.size(); number(0,4);
        for (int r : {RBX,R12,R13,R14,R15}) if (saved >> r & 1) { frame += 8; rm(0x89,r,framed(-frame)); }
        vector<Transfer> moves;
        static const int order[] = {RDI,RSI,RDX,RCX,R8,R9};
        size_t whole = 0, decimal = 0, stacked = 0;
        for (size_t i=0; i<u.inputs.size(); ++i) {
            const Local l = locals[i];
            Place from;
            if (l.decimal && decimal < 8) from = in_xmm(static_cast<int>(decimal++));
            else if (!l.decimal && whole < 6) from = in_gpr(order[whole++]);
            else { from.kind = Place::slot; from.at = static_cast<int>(16 + 8 * stacked++); }
            if (!l.uses) continue;
            if (l.place >= 0) moves.push_back({from,l.place,l.decimal});
            else if (from.kind == Place::slot) locals[i].slot = from.at;
            else if (from.kind == Place::gpr) rm(0x89,from.at,home(static_cast<int>(i)));
            else store_xmm(from.at,home(static_cast<int>(i)));
        }
        transfer(std::move(moves));
        if (again) { while (bytes.size() % 16) b({0x90}); label("tail:" + u.name); }
        emit(body);
        // Rare cases can add more of them.
        for (size_t i=0; i<cold.size(); ++i) { auto part = cold[i]; part(); }
        int64_t size = (static_cast<int64_t>(frame) + static_cast<int64_t>(outgoing) + 15) / 16 * 16;
        if (size > INT32_MAX) throw Error("too many native locals");
        patch(allocation,static_cast<uint32_t>(size));
    }
    // Call an operation from rare code. Arguments are on the stack and all
    // registers except RAX and RDX keep their values.
    void keeping_wrapper(const string &name) {
        static const int whole[] = {RCX,RSI,RDI,R8,R9,R10,R11};
        label("runtime:keep:" + name);
        b({0x55,0x48,0x89,0xe5}); with_number(5,RSP,192);
        int32_t at = 0;
        for (int r : whole) rm(0x89,r,framed(at -= 8));
        for (int x = 2; x < 16; ++x) store_xmm(x,framed(at -= 8));
        with_number(4,RSP,-16);
        rm(0x8b,RSI,framed(16)); rm(0x8b,RDX,framed(24));
        operations_address(); call("operation:" + name);
        at = 0;
        for (int r : whole) rm(0x8b,r,framed(at -= 8));
        for (int x = 2; x < 16; ++x) load_xmm(x,framed(at -= 8));
        b({0xc9,0xc3});
    }
