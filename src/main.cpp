// Nave's standalone bootstrap compiler. Build with a C++17 compiler.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using std::string;
using std::vector;

struct Error : std::runtime_error { using std::runtime_error::runtime_error; };
[[noreturn]] void fail(int line, const string &message) {
    throw Error(std::to_string(line) + ": " + message);
}
string trim(const string &s) {
    auto a = s.find_first_not_of(" \t\r\n");
    if (a == string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
bool ident_start(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool ident_char(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
bool identifier(const string &s) {
    if (s.empty() || !ident_start(s[0])) return false;
    return std::all_of(s.begin(), s.end(), ident_char);
}
const std::set<string> reserved = {"unit","out","end","let","if","else","uses",
                                  "true","false","not","Int","Decimal","Bool"};
void name_check(const string &s, int line) {
    if (!identifier(s) || reserved.count(s)) fail(line, "invalid or reserved name " + s);
}
bool type_ok(const string &s) { return s == "Int" || s == "Decimal" || s == "Bool"; }
string ctype(const string &s) {
    if (s == "Int") return "long long";
    if (s == "Decimal") return "double";
    return "int";
}
bool compatible(const string &a, const string &b) {
    return a == b || (a == "Int" && b == "Decimal");
}
struct Line { string text; int number; };
struct Stmt {
    string kind, name, expr;
    int line;
    vector<Stmt> yes, no;
};
struct Unit {
    string name, output;
    int line = 0, end = 0;
    vector<std::pair<string,string>> inputs;
    vector<Stmt> body;
    std::set<string> deps;
};
struct Program {
    vector<string> source;
    vector<Line> lines;
    vector<string> order;
    std::map<string,Unit> units;
    size_t pos = 0;

    explicit Program(const string &path) {
        std::ifstream file(path);
        if (!file) throw Error("cannot read " + path);
        string s;
        int n = 0;
        while (std::getline(file, s)) {
            ++n;
            if (!s.empty() && s.back() == '\r') s.pop_back();
            source.push_back(s);
            string clean = trim(s.substr(0, s.find('#')));
            if (!clean.empty()) lines.push_back({clean,n});
        }
        parse();
    }
    bool at(const string &s) const { return pos < lines.size() && lines[pos].text == s; }
    vector<Stmt> block() {
        vector<Stmt> body;
        while (pos < lines.size() && !at("end") && !at("else")) {
            Line l = lines[pos++];
            if (l.text.rfind("if ",0) == 0) {
                Stmt s{"if","",trim(l.text.substr(3)),l.number,{},{}};
                s.yes = block();
                if (!at("else")) fail(l.number,"if requires else");
                ++pos;
                s.no = block();
                if (!at("end")) fail(l.number,"missing if end");
                ++pos;
                body.push_back(std::move(s));
            } else if (l.text.rfind("let ",0) == 0) {
                auto eq = l.text.find('=', 4);
                if (eq == string::npos) fail(l.number,"expected let name = expression");
                string name = trim(l.text.substr(4, eq - 4));
                name_check(name,l.number);
                body.push_back({"let",name,trim(l.text.substr(eq+1)),l.number,{},{}});
            } else if (l.text.rfind("=>",0) == 0) {
                body.push_back({"return","",trim(l.text.substr(2)),l.number,{},{}});
            } else fail(l.number,"expected let, if, or =>");
        }
        return body;
    }
    void parse() {
        while (pos < lines.size()) {
            Line l = lines[pos++];
            if (l.text.rfind("unit ",0) != 0) fail(l.number,"expected unit Name");
            string name = trim(l.text.substr(5));
            name_check(name,l.number);
            if (units.count(name)) fail(l.number,"duplicate unit " + name);
            Unit u;
            u.name = name; u.line = l.number;
            std::set<string> params;
            while (pos < lines.size()) {
                auto colon = lines[pos].text.find(':');
                if (colon == string::npos) break;
                Line p = lines[pos++];
                string n = trim(p.text.substr(0,colon)), t = trim(p.text.substr(colon+1));
                name_check(n,p.number);
                if (!type_ok(t)) fail(p.number,"unknown type " + t);
                if (!params.insert(n).second) fail(p.number,"duplicate input " + n);
                u.inputs.emplace_back(n,t);
            }
            if (pos >= lines.size() || lines[pos].text.rfind("out ",0) != 0)
                fail(u.line,"missing output contract");
            u.output = trim(lines[pos].text.substr(4));
            if (!type_ok(u.output)) fail(lines[pos].number,"unknown output type " + u.output);
            ++pos;
            u.body = block();
            if (!at("end")) fail(u.line,"missing unit end");
            u.end = lines[pos++].number;
            order.push_back(name);
            units.emplace(name,std::move(u));
        }
        if (order.empty()) fail(1,"expected at least one unit");
    }
};
struct Op { string kind, arg; };
struct Value { string type, code; vector<Op> ir = {}; };
vector<Op> unary_ir(const Value &v, const string &op) {
    if (v.ir.empty()) return {};
    auto ir = v.ir;
    ir.push_back({op,""});
    return ir;
}
vector<Op> binary_ir(const Value &a, const Value &b, const string &op) {
    if (a.ir.empty() || b.ir.empty()) return {};
    auto ir = a.ir;
    ir.insert(ir.end(),b.ir.begin(),b.ir.end());
    ir.push_back({op,""});
    return ir;
}
using Env = std::map<string,string>;
struct Token { string text; };
struct Expression {
    vector<Token> tokens;
    size_t pos = 0;
    int line;
    const Env &env;
    Unit &unit;
    Program &program;

    Expression(const string &s, int l, const Env &e, Unit &u, Program &p)
        : line(l), env(e), unit(u), program(p) {
        size_t i = 0;
        while (i < s.size()) {
            char c = s[i];
            if (std::isspace(static_cast<unsigned char>(c))) { ++i; continue; }
            size_t start = i++;
            if (ident_start(c)) {
                while (i < s.size() && ident_char(s[i])) ++i;
            } else if (std::isdigit(static_cast<unsigned char>(c)) || (c == '.' && i < s.size() && std::isdigit(static_cast<unsigned char>(s[i])))) {
                while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
                if (c != '.' && i < s.size() && s[i] == '.') {
                    ++i;
                    while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
                }
                if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
                    ++i;
                    if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
                    size_t digits = i;
                    while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) ++i;
                    if (digits == i) fail(line,"invalid exponent");
                }
            } else if (string("+-*(),<>=!").find(c) != string::npos) {
                if (i < s.size() && s[i] == '=' && string("<>!=").find(c) != string::npos) ++i;
            } else fail(line,"unexpected expression character");
            tokens.push_back({s.substr(start,i-start)});
        }
        tokens.push_back({""});
    }
    string peek() const { return tokens[pos].text; }
    bool take(const string &s) {
        if (peek() != s) return false;
        ++pos; return true;
    }
    void expect(const string &s) { if (!take(s)) fail(line,"expected " + s); }
    Value primary() {
        if (take("(")) {
            Value v = compare(); expect(")"); return v;
        }
        if (peek() == "-" || peek() == "+" || peek() == "not") {
            string op = tokens[pos++].text;
            Value v = primary();
            if (op == "not") {
                if (v.type != "Bool") fail(line,"not requires Bool");
                return {"Bool","(!" + v.code + ")",unary_ir(v,"not")};
            }
            if (v.type == "Bool") fail(line,"numeric unary operator requires a number");
            return {v.type,"(" + op + "(" + v.code + "))",unary_ir(v,op == "-" ? "neg" : "pos")};
        }
        string t = peek();
        if (t.empty()) fail(line,"expected expression");
        ++pos;
        if (t == "true" || t == "false") return {"Bool",t == "true" ? "1" : "0",{{"const",t == "true" ? "1" : "0"}}};
        if (identifier(t)) {
            if (take("(")) {
                auto it = program.units.find(t);
                if (it == program.units.end()) fail(line,"unknown unit " + t);
                Unit &target = it->second;
                vector<Value> args;
                if (!take(")")) {
                    do { args.push_back(compare()); } while (take(","));
                    expect(")");
                }
                if (args.size() != target.inputs.size()) fail(line,t + " expects " + std::to_string(target.inputs.size()) + " arguments");
                string code = "u_" + t + "(";
                vector<Op> ir;
                bool native = target.output != "Decimal";
                for (size_t i = 0; i < args.size(); ++i) {
                    const string &expected = target.inputs[i].second;
                    if (!compatible(args[i].type,expected)) fail(line,t + " expects " + expected + ", got " + args[i].type);
                    if (i) code += ", ";
                    code += args[i].code;
                    if (args[i].ir.empty() || expected == "Decimal") native = false;
                    ir.insert(ir.end(),args[i].ir.begin(),args[i].ir.end());
                }
                if (native) ir.push_back({"call",t});
                else ir.clear();
                unit.deps.insert(t);
                return {target.output,code + ")",ir};
            }
            auto it = env.find(t);
            if (it == env.end()) fail(line,"unknown value " + t);
            vector<Op> ir;
            if (it->second != "Decimal") ir.push_back({"load",t});
            return {it->second,"n_" + t,std::move(ir)};
        }
        if (std::isdigit(static_cast<unsigned char>(t[0])) || t[0] == '.') {
            if (t.find_first_of(".eE") != string::npos) {
                try {
                    size_t used = 0;
                    double d = std::stod(t,&used);
                    if (used != t.size() || !std::isfinite(d)) fail(line,"invalid decimal");
                } catch (const std::exception &) { fail(line,"invalid decimal"); }
                // Avoid C interpreting leading zeroes as octal for integer literals.
                return {"Decimal",t};
            }
            try {
                size_t used = 0;
                long long n = std::stoll(t,&used,10);
                if (used != t.size()) fail(line,"invalid integer");
                return {"Int",std::to_string(n) + "LL",{{"const",std::to_string(n)}}};
            } catch (const std::exception &) { fail(line,"integer outside Int range"); }
        }
        fail(line,"unexpected token " + t);
    }
    Value product() {
        Value a = primary();
        while (take("*")) {
            Value b = primary();
            if (a.type == "Bool" || b.type == "Bool") fail(line,"expected numeric operands");
            a = {a.type == "Decimal" || b.type == "Decimal" ? "Decimal" : "Int","(" + a.code + " * " + b.code + ")",binary_ir(a,b,"*")};
        }
        return a;
    }
    Value sum() {
        Value a = product();
        while (peek() == "+" || peek() == "-") {
            string op = tokens[pos++].text;
            Value b = product();
            if (a.type == "Bool" || b.type == "Bool") fail(line,"expected numeric operands");
            a = {a.type == "Decimal" || b.type == "Decimal" ? "Decimal" : "Int","(" + a.code + " " + op + " " + b.code + ")",binary_ir(a,b,op)};
        }
        return a;
    }
    Value compare() {
        Value a = sum();
        static const std::set<string> ops = {"==","!=","<","<=",">",">="};
        if (ops.count(peek())) {
            string op = tokens[pos++].text;
            Value b = sum();
            if ((a.type == "Bool" || b.type == "Bool") &&
                !(a.type == b.type && (op == "==" || op == "!="))) fail(line,"invalid comparison");
            return {"Bool","(" + a.code + " " + op + " " + b.code + ")",binary_ir(a,b,op)};
        }
        return a;
    }
    Value evaluate() {
        Value result = compare();
        if (!peek().empty()) fail(line,"unexpected token " + peek());
        return result;
    }
};
string compile_block(const vector<Stmt> &body, Env env, Unit &u, Program &p, bool &returned, int depth) {
    string code, pad(depth * 4,' ');
    returned = false;
    for (const auto &s : body) {
        if (returned) fail(s.line,"unreachable statement");
        Value v = Expression(s.expr,s.line,env,u,p).evaluate();
        if (s.kind == "let") {
            if (env.count(s.name)) fail(s.line,"duplicate value " + s.name);
            env[s.name] = v.type;
            code += pad + ctype(v.type) + " n_" + s.name + " = " + v.code + ";\n";
        } else if (s.kind == "return") {
            if (!compatible(v.type,u.output)) fail(s.line,"expected " + u.output + ", got " + v.type);
            code += pad + "return " + v.code + ";\n";
            returned = true;
        } else {
            if (v.type != "Bool") fail(s.line,"if requires Bool");
            bool a, b;
            string yes = compile_block(s.yes,env,u,p,a,depth+1);
            string no = compile_block(s.no,env,u,p,b,depth+1);
            code += pad + "if (" + v.code + ") {\n" + yes + pad + "} else {\n" + no + pad + "}\n";
            returned = a && b;
        }
    }
    return code;
}
string compile(Program &p) {
    string declarations, bodies;
    for (const auto &name : p.order) {
        Unit &u = p.units.at(name);
        u.deps.clear();
        string params;
        Env env;
        for (const auto &input : u.inputs) {
            if (!params.empty()) params += ", ";
            params += ctype(input.second) + " n_" + input.first;
            env[input.first] = input.second;
        }
        if (params.empty()) params = "void";
        string signature = ctype(u.output) + " u_" + name + "(" + params + ")";
        bool returned;
        string body = compile_block(u.body,env,u,p,returned,1);
        if (!returned) fail(u.line,name + " does not return on every path");
        declarations += signature + ";\n";
        bodies += signature + " {\n" + body + "}\n\n";
    }
    return declarations + "\n" + bodies;
}
string json_string(const string &s) {
    std::ostringstream out;
    out << '"';
    const char *hex = "0123456789abcdef";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') out << '\\' << c;
        else if (c == '\n') out << "\\n";
        else if (c == '\r') out << "\\r";
        else if (c == '\t') out << "\\t";
        else if (c < 32) out << "\\u00" << hex[c >> 4] << hex[c & 15];
        else out << c;
    }
    out << '"';
    return out.str();
}
string source_for(const Program &p, const Unit &u) {
    string s;
    for (int n = u.line; n <= u.end; ++n) {
        if (n != u.line) s += "\n";
        s += p.source.at(n-1);
    }
    return s;
}
void context(const Program &p, string name, bool deps, bool source, bool json) {
    vector<string> names = name.empty() ? p.order : vector<string>{name};
    std::set<string> seen(names.begin(),names.end());
    if (deps) {
        for (size_t i = 0; i < names.size(); ++i)
            for (const auto &dep : p.units.at(names[i]).deps)
                if (seen.insert(dep).second) names.push_back(dep);
    }
    if (json) std::cout << "[";
    for (size_t i = 0; i < names.size(); ++i) {
        const Unit &u = p.units.at(names[i]);
        if (json) {
            if (i) std::cout << ",";
            std::cout << "{\"unit\":" << json_string(u.name) << ",\"inputs\":{";
            for (size_t j = 0; j < u.inputs.size(); ++j) {
                if (j) std::cout << ",";
                std::cout << json_string(u.inputs[j].first) << ":" << json_string(u.inputs[j].second);
            }
            std::cout << "},\"output\":" << json_string(u.output) << ",\"dependencies\":[";
            size_t j = 0;
            for (const auto &dep : u.deps) {
                if (j++) std::cout << ",";
                std::cout << json_string(dep);
            }
            std::cout << "],\"line\":" << u.line;
            if (source) std::cout << ",\"source\":" << json_string(source_for(p,u));
            std::cout << "}";
        } else {
            std::cout << "unit " << u.name << "\n";
            if (!u.inputs.empty()) {
                std::cout << "in";
                for (const auto &a : u.inputs) std::cout << " " << a.first << ":" << a.second;
                std::cout << "\n";
            }
            std::cout << "out " << u.output << "\n";
            if (!u.deps.empty()) {
                std::cout << "deps";
                for (const auto &dep : u.deps) std::cout << " " << dep;
                std::cout << "\n";
            }
            if (source) std::cout << source_for(p,u) << "\n";
        }
    }
    if (json) std::cout << "]\n";
}

#include "native_x64.hpp"

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#else
#include <process.h>
#endif
#include <chrono>

string shell_arg(const string &s) {
#ifdef _WIN32
    if (s.find_first_of("\"%\r\n") != string::npos) throw Error("unsupported command argument");
    return "\"" + s + "\"";
#else
    string out = "'";
    for (char c : s) out += c == '\'' ? "'\\''" : string(1,c);
    return out + "'";
#endif
}
int execute(const string &command) {
    int result = std::system(command.c_str());
    if (result == -1) return 1;
#ifdef _WIN32
    return result;
#else
    return WIFEXITED(result) ? WEXITSTATUS(result) : 1;
#endif
}
struct TempDir {
    fs::path path;
    TempDir() {
        auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
#ifdef _WIN32
        auto pid = _getpid();
#else
        auto pid = getpid();
#endif
        for (int i = 0; i < 100; ++i) {
            path = fs::temp_directory_path() / ("nave-" + std::to_string(pid) + "-" +
                   std::to_string(tick) + "-" + std::to_string(i));
            if (fs::create_directory(path)) return;
        }
        throw Error("cannot create temporary directory");
    }
    ~TempDir() { std::error_code ec; fs::remove_all(path,ec); }
};
string executable_source(const string &code, const Unit &entry) {
    string s = "#include <stdio.h>\n#include <stdlib.h>\n#include <errno.h>\n#include <string.h>\n";
    s += code + "\nint main(int argc, char **argv) {\n";
    s += "if (argc != " + std::to_string(entry.inputs.size()+1) +
         ") { fprintf(stderr, \"wrong number of arguments\\n\"); return 2; }\n";
    string args;
    for (size_t i = 0; i < entry.inputs.size(); ++i) {
        string n = std::to_string(i+1);
        const string &t = entry.inputs[i].second;
        if (i) args += ", ";
        args += "arg_" + n;
        if (t == "Bool") {
            s += "int arg_" + n + ";\n";
            s += "if (!strcmp(argv[" + n + "], \"true\")) arg_" + n + " = 1;\n";
            s += "else if (!strcmp(argv[" + n + "], \"false\")) arg_" + n + " = 0;\n";
            s += "else { fprintf(stderr, \"expected Bool\\n\"); return 2; }\n";
        } else {
            s += "char *end_" + n + "; errno = 0;\n";
            s += ctype(t) + " arg_" + n + " = " + (t == "Int" ? "strtoll" : "strtod") +
                 "(argv[" + n + "], &end_" + n + (t == "Int" ? ", 10" : "") + ");\n";
            s += "if (errno || end_" + n + " == argv[" + n + "] || *end_" + n +
                 ") { fprintf(stderr, \"invalid number\\n\"); return 2; }\n";
        }
    }
    s += ctype(entry.output) + " result = u_" + entry.name + "(" + args + ");\n";
    if (entry.output == "Int") s += "printf(\"%lld\\n\", result);\n";
    else if (entry.output == "Decimal") s += "printf(\"%.17g\\n\", result);\n";
    else s += "puts(result ? \"true\" : \"false\");\n";
    return s + "return 0;\n}\n";
}
void build_via_c(const string &source, const fs::path &output, const fs::path &tmp) {
    fs::path c = tmp / "program.c";
    std::ofstream file(c);
    file << source;
    file.close();
    if (!file) throw Error("cannot write temporary C source");
    const char *env = std::getenv("CC");
    string cc = env ? env : "cc";
    string command = shell_arg(cc) + " -std=c11 -O2 -fwrapv " + shell_arg(c.string()) +
                     " -o " + shell_arg(output.string());
    if (execute(command)) throw Error("native compilation failed; a GCC/Clang-compatible C compiler is required");
}
void usage() {
    std::cout << "Nave standalone compiler\n"
              << "  nave check FILE\n"
              << "  nave context FILE [--unit NAME] [--deps] [--source] [--json]\n"
              << "  nave run FILE [--entry NAME] [--backend auto|native|c] [VALUES...]\n"
              << "  nave build FILE -o OUTPUT [--entry NAME] [--backend auto|native|c]\n";
}
int main(int argc, char **argv) {
    try {
        if (argc < 2 || string(argv[1]) == "--help" || string(argv[1]) == "-h") {
            usage(); return argc < 2 ? 1 : 0;
        }
        string command = argv[1];
        if (command != "check" && command != "context" && command != "run" && command != "build")
            throw Error("unknown command " + command);
        if (argc < 3) throw Error("missing file");
        string path = argv[2], selected, entry = "Main", output, backend = "auto";
        bool deps = false, source = false, json = false;
        vector<string> values;
        for (int i = 3; i < argc; ++i) {
            string a = argv[i];
            auto next = [&]() -> string {
                if (++i >= argc) throw Error("missing value for " + a);
                return argv[i];
            };
            if (command == "context" && a == "--unit") selected = next();
            else if (command == "context" && a == "--deps") deps = true;
            else if (command == "context" && a == "--source") source = true;
            else if (command == "context" && a == "--json") json = true;
            else if ((command == "run" || command == "build") && a == "--entry") entry = next();
            else if ((command == "run" || command == "build") && a == "--backend") backend = next();
            else if (command == "build" && (a == "-o" || a == "--output")) output = next();
            else if (command == "run") values.push_back(a);
            else throw Error("unexpected argument " + a);
        }
        try {
            Program program(path);
            string code = compile(program);
            if (command == "check") { std::cout << "OK\n"; return 0; }
            if (command == "context") {
                if (!selected.empty() && !program.units.count(selected)) throw Error("unknown unit " + selected);
                context(program,selected,deps,source,json); return 0;
            }
            if (!program.units.count(entry)) throw Error("unknown entry unit " + entry);
            if (command == "build" && output.empty()) throw Error("build requires -o OUTPUT");
            if (backend != "auto" && backend != "native" && backend != "c")
                throw Error("unknown backend " + backend);
            TempDir tmp;
#ifdef _WIN32
            fs::path exe = tmp.path / "program.exe";
#else
            fs::path exe = tmp.path / "program";
#endif
            fs::path destination = command == "build" ? fs::absolute(output) : exe;
            bool built = false;
            if (backend != "c") {
                try {
                    build_direct(program,entry,destination);
                    built = true;
                } catch (const NativeUnsupported &) {
                    if (backend == "native") throw;
                }
            }
            if (!built) build_via_c(executable_source(code,program.units.at(entry)),destination,tmp.path);
            if (command == "build") return 0;
            string cmd = shell_arg(exe.string());
            for (const auto &value : values) cmd += " " + shell_arg(value);
            return execute(cmd);
        } catch (const Error &e) { throw Error(path + ":" + e.what()); }
    } catch (const std::exception &e) {
        std::cerr << "nave: " << e.what() << "\n";
        return 1;
    }
}
