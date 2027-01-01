// Nave's standalone bootstrap compiler. Build with a C++17 compiler.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdint>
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
struct Location { string path; int line; };
vector<Location> locations;
struct SourceError : Error { using Error::Error; };
string source_location(int line) {
    if (line > 0 && static_cast<size_t>(line) <= locations.size()) {
        const auto &loc = locations[line-1];
        return loc.path + ":" + std::to_string(loc.line);
    }
    return std::to_string(line);
}
[[noreturn]] void fail(int line, const string &message) {
    throw SourceError(source_location(line) + ": " + message);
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
                                  "true","false","not","and","or","record","for","in","var","set","Int","Decimal","Bool","Text","List","size","joinText","splitText","append","toText","toInt","import","export","as"};
void name_check(const string &s, int line) {
    if (!identifier(s) || reserved.count(s)) fail(line, "invalid or reserved name " + s);
}
bool primitive(const string &s) { return s == "Int" || s == "Decimal" || s == "Bool" || s == "Text"; }
bool list_type(const string &s) { return s.size() > 6 && s.rfind("List[",0) == 0 && s.back() == ']'; }
string element_type(const string &s) { return s.substr(5,s.size()-6); }
string mangle(const string &s) {
    if (list_type(s)) return "l_" + mangle(element_type(s));
    return (primitive(s) ? "p_" : "r_") + s;
}
string ctype(const string &s) {
    if (s == "Int") return "long long";
    if (s == "Decimal") return "double";
    if (s == "Bool") return "int";
    if (s == "Text") return "const char *";
    if (list_type(s)) return "n_list_" + mangle(element_type(s));
    return "n_rec_" + s;
}
bool compatible(const string &a, const string &b) {
    return a == b || (a == "Int" && b == "Decimal");
}
string strip_comment(const string &s) {
    bool quoted = false, escaped = false;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (escaped) { escaped = false; continue; }
        if (quoted && c == '\\') { escaped = true; continue; }
        if (c == '"') quoted = !quoted;
        if (!quoted && c == '#') return s.substr(0,i);
    }
    return s;
}
string c_text(const string &s) {
    string out(1, char(34));
    const char *oct = "01234567";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (c >= 32 && c < 127) out += c;
        else { out += '\\'; out += oct[(c >> 6) & 7]; out += oct[(c >> 3) & 7]; out += oct[c & 7]; }
    }
    return out + char(34);
}
string decode_text(const string &token, int line) {
    string out;
    for (size_t i = 1; i + 1 < token.size(); ++i) {
        char c = token[i];
        if (c == '\\') {
            if (++i + 1 >= token.size()) fail(line,"invalid text escape");
            c = token[i];
            if (c == 'n') c = '\n';
            else if (c == 'r') c = '\r';
            else if (c == 't') c = '\t';
            else if (c != '"' && c != '\\') fail(line,"unknown text escape");
        }
        if (!c) fail(line,"text cannot contain a null byte");
        out += c;
    }
    return out;
}
struct Record { string name; int line; vector<std::pair<string,string>> fields; };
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
    std::set<string> deps, type_deps;
    bool needs_runtime = false;
};
#include "modules.hpp"
struct Program {
    vector<string> source;
    vector<Line> lines;
    vector<string> order;
    std::map<string,Unit> units;
    std::map<string,Record> records;
    std::set<string> used_types;
    size_t pos = 0;
    size_t temp_id = 0;

    Modules modules;
    explicit Program(const string &path) : modules(path) {
        source = modules.source;
        locations.clear();
        std::map<size_t,int> local_lines;
        for (size_t i=0; i<source.size(); ++i) {
            size_t owner = modules.owners[i];
            int local = ++local_lines[owner];
            locations.push_back({modules.files[owner].path.string(),local});
        }
        for (size_t i=0; i<source.size(); ++i) {
            string clean = modules.rewrite(modules.owners[i],source[i],static_cast<int>(i+1));
            if (!clean.empty()) lines.push_back({clean,static_cast<int>(i+1)});
        }
        parse();
    }
    void check_alias(const string &name, int line) const {
        if (name.rfind("__nave_m",0) == 0) fail(line,"reserved module name " + name);
        size_t owner = modules.owners.at(line-1);
        if (modules.files[owner].imports.count(name)) fail(line,"binding conflicts with import alias " + name);
    }
    bool at(const string &s) const { return pos < lines.size() && lines[pos].text == s; }
    bool at_else() const { return at("else") || (pos < lines.size() && lines[pos].text.rfind("else ",0) == 0); }
    // Parse after an if line. An else-if chain nests in no and shares one end.
    Stmt conditional(const string &condition, int line) {
        Stmt s{"if","",condition,line,{},{}};
        s.yes = block();
        if (at("else")) {
            ++pos;
            s.no = block();
        } else if (at_else()) {
            Line l = lines[pos++];
            string rest = trim(l.text.substr(5));
            if (rest.rfind("if ",0) != 0) fail(l.number,"expected else or else if condition");
            s.no.push_back(conditional(trim(rest.substr(3)),l.number));
            return s;
        }
        if (!at("end")) fail(line,"missing if end");
        ++pos;
        return s;
    }
    vector<Stmt> block() {
        vector<Stmt> body;
        while (pos < lines.size() && !at("end") && !at_else()) {
            Line l = lines[pos++];
            if (l.text.rfind("if ",0) == 0) {
                body.push_back(conditional(trim(l.text.substr(3)),l.number));
            } else if (l.text.rfind("for ",0) == 0) {
                auto sep = l.text.find(" in ",4);
                if (sep == string::npos) fail(l.number,"expected for name in expression");
                string name = trim(l.text.substr(4,sep-4));
                name_check(name,l.number);
                check_alias(name,l.number);
                Stmt s{"for",name,trim(l.text.substr(sep+4)),l.number,{},{}};
                s.yes = block();
                if (!at("end")) fail(l.number,"missing for end");
                ++pos;
                body.push_back(std::move(s));
            } else if (l.text.rfind("let ",0) == 0 || l.text.rfind("var ",0) == 0 || l.text.rfind("set ",0) == 0) {
                auto eq = l.text.find('=', 4);
                if (eq == string::npos) fail(l.number,"expected let name = expression");
                string name = trim(l.text.substr(4, eq - 4));
                name_check(name,l.number);
                if (l.text.rfind("set ",0) != 0) check_alias(name,l.number);
                body.push_back({l.text.substr(0,3),name,trim(l.text.substr(eq+1)),l.number,{},{}});
            } else if (l.text.rfind("=>",0) == 0) {
                body.push_back({"return","",trim(l.text.substr(2)),l.number,{},{}});
            } else fail(l.number,"expected let, var, set, for, if, or =>");
        }
        return body;
    }
    bool known_type(const string &t) const {
        if (primitive(t) || records.count(t)) return true;
        return list_type(t) && known_type(element_type(t));
    }
    void require_type(const string &t, int line) {
        if (!known_type(t)) fail(line,"unknown type " + t);
        used_types.insert(t);
    }
    void parse() {
        while (pos < lines.size()) {
            Line l = lines[pos++];
            if (l.text.rfind("record ",0) == 0) {
                string name = trim(l.text.substr(7));
                name_check(name,l.number);
                if (records.count(name) || units.count(name)) fail(l.number,"duplicate name " + name);
                Record r{name,l.number,{}};
                std::set<string> fields;
                while (pos < lines.size() && !at("end")) {
                    Line f = lines[pos++];
                    auto colon = f.text.find(':');
                    if (colon == string::npos) fail(f.number,"expected field: Type");
                    string field = trim(f.text.substr(0,colon)), type = trim(f.text.substr(colon+1));
                    name_check(field,f.number);
                    if (!fields.insert(field).second) fail(f.number,"duplicate field " + field);
                    r.fields.emplace_back(field,type);
                }
                if (!at("end")) fail(l.number,"missing record end");
                ++pos;
                if (r.fields.empty()) fail(l.number,"record needs at least one field");
                records.emplace(name,std::move(r));
                continue;
            }
            if (l.text.rfind("unit ",0) != 0) fail(l.number,"expected unit or record Name");
            string name = trim(l.text.substr(5));
            name_check(name,l.number);
            if (units.count(name) || records.count(name)) fail(l.number,"duplicate name " + name);
            Unit u;
            u.name = name; u.line = l.number;
            std::set<string> params;
            while (pos < lines.size()) {
                auto colon = lines[pos].text.find(':');
                if (colon == string::npos) break;
                Line p = lines[pos++];
                string n = trim(p.text.substr(0,colon)), t = trim(p.text.substr(colon+1));
                name_check(n,p.number);
                check_alias(n,p.number);
                if (!params.insert(n).second) fail(p.number,"duplicate input " + n);
                u.inputs.emplace_back(n,t);
            }
            if (pos >= lines.size() || lines[pos].text.rfind("out ",0) != 0)
                fail(u.line,"missing output contract");
            u.output = trim(lines[pos].text.substr(4));
            ++pos;
            u.body = block();
            if (!at("end")) fail(u.line,"missing unit end");
            u.end = lines[pos++].number;
            order.push_back(name);
            units.emplace(name,std::move(u));
        }
        if (order.empty()) fail(1,"expected at least one unit");
        for (const auto &pair : records)
            for (const auto &field : pair.second.fields) require_type(field.second,pair.second.line);
        for (const auto &pair : units) {
            require_type(pair.second.output,pair.second.line);
            for (const auto &input : pair.second.inputs) require_type(input.second,pair.second.line);
        }
    }
};
void track_type(Unit &u, const string &t, const Program &p) {
    if (list_type(t)) track_type(u,element_type(t),p);
    else if (p.records.count(t)) u.type_deps.insert(t);
}
struct Op { string kind, arg; size_t count = 0; };
struct Value { string type, code; vector<Op> ir = {}; };
vector<Op> unary_ir(const Value &v, const string &op) {
    if (v.ir.empty()) return {};
    auto ir = v.ir;
    ir.push_back({op,""});
    return ir;
}
vector<Op> convert_ir(const Value &v, const string &expected) {
    if (v.ir.empty()) return {};
    auto ir = v.ir;
    if (v.type == "Int" && expected == "Decimal") ir.push_back({"itof",""});
    return ir;
}
vector<Op> binary_ir(const Value &a, const Value &b, const string &op) {
    if (a.ir.empty() || b.ir.empty()) return {};
    bool floating = a.type == "Decimal" || b.type == "Decimal";
    auto ir = convert_ir(a,floating ? "Decimal" : a.type);
    auto right = convert_ir(b,floating ? "Decimal" : b.type);
    ir.insert(ir.end(),right.begin(),right.end());
    ir.push_back({floating ? "f" + op : op,""});
    return ir;
}
vector<Op> raw_ir(const Value &a, const Value &b, const string &op) {
    if (a.ir.empty() || b.ir.empty()) return {};
    auto ir = a.ir;
    ir.insert(ir.end(),b.ir.begin(),b.ir.end());
    ir.push_back({op,""});
    return ir;
}
vector<Op> post_ir(const Value &v, const string &op, const string &arg) {
    if (v.ir.empty()) return {};
    auto ir = v.ir;
    ir.push_back({op,arg});
    return ir;
}
vector<Op> aggregate_ir(const vector<Value> &values, const vector<string> &types,
                        const string &op, const string &type) {
    vector<Op> ir;
    for (size_t i=0; i<values.size(); ++i) {
        auto part = convert_ir(values[i],types[i]);
        if (part.empty()) return {};
        ir.insert(ir.end(),part.begin(),part.end());
    }
    ir.push_back({op,type,values.size()});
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
            if (c == '"') {
                bool closed = false;
                while (i < s.size()) {
                    char next = s[i++];
                    if (next == char(92) && i < s.size()) { ++i; continue; }
                    if (next == '"') { closed = true; break; }
                }
                if (!closed) fail(line,"unterminated text literal");
            } else if (ident_start(c)) {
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
            } else if (string("+-*/%(),<>=![].").find(c) != string::npos) {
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
    string type_name() {
        string t = peek();
        if (!identifier(t)) fail(line,"expected type");
        ++pos;
        if (t == "List") {
            expect("[");
            t += "[" + type_name() + "]";
            expect("]");
        }
        if (!program.known_type(t)) fail(line,"unknown type " + t);
        return t;
    }
    Value make_list(const string &type, const vector<Value> &items) {
        program.used_types.insert(type);
        track_type(unit,type,program);
        string elem = element_type(type);
        string code = "n_make_" + mangle(type) + "(" + std::to_string(items.size()) + ", ";
        unit.needs_runtime = true;
        auto ir = aggregate_ir(items,vector<string>(items.size(),elem),"list",type);
        if (items.empty()) return {type,code + "NULL)",ir};
        code += "(" + ctype(elem) + "[]){";
        for (size_t i = 0; i < items.size(); ++i) {
            if (!compatible(items[i].type,elem)) fail(line,"list expects " + elem + ", got " + items[i].type);
            if (i) code += ", ";
            code += items[i].code;
        }
        return {type,code + "})",ir};
    }
    Value primary() {
        Value v = atom();
        while (true) {
            if (take(".")) {
                string field = peek();
                if (!identifier(field)) fail(line,"expected field name");
                ++pos;
                auto record = program.records.find(v.type);
                if (record == program.records.end()) fail(line,"field access requires a record");
                bool found = false;
                for (const auto &f : record->second.fields) {
                    if (f.first == field) {
                        auto ir = post_ir(v,"field",v.type + ":" + field);
                        v = {f.second,"(" + v.code + ").f_" + field,ir};
                        found = true;
                        break;
                    }
                }
                if (!found) fail(line,"unknown field " + field);
            } else if (take("[")) {
                Value index = compare();
                expect("]");
                if (!list_type(v.type) || index.type != "Int") fail(line,"indexing requires a List and Int");
                program.used_types.insert(v.type);
                auto ir = raw_ir(v,index,"index");
                if (!ir.empty()) ir.back().count = static_cast<size_t>(line);
                v = {element_type(v.type),"n_idx_" + mangle(v.type) + "(" + v.code + ", " + index.code + ", " + c_text(source_location(line)) + ")",ir};
            } else break;
        }
        return v;
    }
    Value atom() {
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
            if (v.type != "Int" && v.type != "Decimal") fail(line,"numeric unary operator requires a number");
            return {v.type,"(" + op + "(" + v.code + "))",unary_ir(v,op == "-" ? (v.type == "Decimal" ? "fneg" : "neg") : "pos")};
        }
        string t = peek();
        if (t.empty()) fail(line,"expected expression");
        ++pos;
        if (t.front() == '"') {
            string value = decode_text(t,line);
            unit.needs_runtime = true;
            return {"Text",c_text(value),{{"text",value}}};
        }
        if (t == "[") {
            if (take("]")) fail(line,"empty list needs a type, such as List[Int]()");
            vector<Value> items;
            do { items.push_back(compare()); } while (take(","));
            expect("]");
            string elem = items.front().type;
            for (const auto &item : items)
                if ((elem == "Int" && item.type == "Decimal") || (elem == "Decimal" && item.type == "Int")) elem = "Decimal";
            return make_list("List[" + elem + "]",items);
        }
        if (t == "List") {
            --pos;
            string type = type_name();
            expect("(");
            vector<Value> items;
            if (!take(")")) {
                do { items.push_back(compare()); } while (take(","));
                expect(")");
            }
            return make_list(type,items);
        }
        if (t == "true" || t == "false") return {"Bool",t == "true" ? "1" : "0",{{"const",t == "true" ? "1" : "0"}}};
        if (identifier(t)) {
            if (take("(")) {
                if (t == "splitText" || t == "append" || t == "toText" || t == "toInt") return builtin(t);
                if (t == "joinText") {
                    Value values = compare();
                    expect(",");
                    Value separator = compare();
                    expect(")");
                    if (values.type != "List[Text]" || separator.type != "Text")
                        fail(line,"joinText requires List[Text] and Text");
                    program.used_types.insert(values.type);
                    unit.needs_runtime = true;
                    return {"Text","n_join_text(" + values.code + ", " + separator.code + ")",
                            raw_ir(values,separator,"join-text")};
                }
                if (t == "size") {
                    Value value = compare();
                    expect(")");
                    unit.needs_runtime = true;
                    if (value.type == "Text") return {"Int","n_text_size(" + value.code + ")",post_ir(value,"size",value.type)};
                    if (list_type(value.type)) return {"Int","(" + value.code + ").len",post_ir(value,"size",value.type)};
                    fail(line,"size requires Text or List");
                }
                auto rec = program.records.find(t);
                if (rec != program.records.end()) {
                    vector<Value> args;
                    if (!take(")")) {
                        do { args.push_back(compare()); } while (take(","));
                        expect(")");
                    }
                    const auto &fields = rec->second.fields;
                    if (args.size() != fields.size()) fail(line,t + " expects " + std::to_string(fields.size()) + " fields");
                    string code = "(" + ctype(t) + "){";
                    for (size_t i = 0; i < args.size(); ++i) {
                        if (!compatible(args[i].type,fields[i].second)) fail(line,t + " field " + fields[i].first + " expects " + fields[i].second);
                        if (i) code += ", ";
                        code += args[i].code;
                    }
                    program.used_types.insert(t);
                    track_type(unit,t,program);
                    unit.needs_runtime = true;
                    vector<string> types;
                    for (const auto &field : fields) types.push_back(field.second);
                    return {t,code + "}",aggregate_ir(args,types,"record",t)};
                }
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
                bool native = true;
                for (size_t i = 0; i < args.size(); ++i) {
                    const string &expected = target.inputs[i].second;
                    if (!compatible(args[i].type,expected)) fail(line,t + " expects " + expected + ", got " + args[i].type);
                    if (i) code += ", ";
                    code += args[i].code;
                    if (args[i].ir.empty()) native = false;
                    auto arg_ir = convert_ir(args[i],expected);
                    ir.insert(ir.end(),arg_ir.begin(),arg_ir.end());
                }
                if (native) ir.push_back({"call",t});
                else ir.clear();
                unit.deps.insert(t);
                return {target.output,code + ")",ir};
            }
            auto it = env.find(t);
            if (it == env.end()) fail(line,"unknown value " + t);
            vector<Op> ir;
            ir.push_back({"load",t});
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
                double value = std::stod(t);
                uint64_t bits;
                std::memcpy(&bits,&value,sizeof(bits));
                return {"Decimal",t,{{"float",std::to_string(bits)}}};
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
    string here() const { return c_text(source_location(line)); }
    vector<Op> located(vector<Op> ir) const {
        if (!ir.empty()) ir.back().count = static_cast<size_t>(line);
        return ir;
    }
    Value divide(const Value &a, const Value &b, const string &op) {
        if (a.type == "Int" && b.type == "Int")
            return {"Int",string(op == "/" ? "n_div(" : "n_mod(") + a.code + ", " + b.code + ", " + here() + ")",
                    located(raw_ir(a,b,op == "/" ? "idiv" : "imod"))};
        if ((a.type != "Int" && a.type != "Decimal") || (b.type != "Int" && b.type != "Decimal"))
            fail(line,"expected numeric operands");
        if (op == "%") fail(line,"% requires Int operands");
        return {"Decimal","(" + a.code + " / " + b.code + ")",binary_ir(a,b,op)};
    }
    // Operations built into the language, called like units.
    Value builtin(const string &name) {
        vector<Value> args;
        if (!take(")")) {
            do { args.push_back(compare()); } while (take(","));
            expect(")");
        }
        auto is = [&](size_t i, const string &type) { return i < args.size() && args[i].type == type; };
        if (name == "toInt") {
            if (args.size() != 1 || !is(0,"Decimal")) fail(line,"toInt requires a Decimal");
            return {"Int","n_to_int(" + args[0].code + ", " + here() + ")",
                    located(unary_ir(args[0],"to-int"))};
        }
        unit.needs_runtime = true;
        if (name == "toText") {
            if (args.size() == 2 && compatible(args[0].type,"Decimal") && is(1,"Int")) {
                Value value{"Decimal",args[0].code,convert_ir(args[0],"Decimal")};
                return {"Text","n_text_fixed(" + value.code + ", " + args[1].code + ", " + here() + ")",
                        located(raw_ir(value,args[1],"to-fixed"))};
            }
            if (args.size() != 1 || !primitive(args[0].type))
                fail(line,"toText requires Int, Decimal, Bool or Text, or a number and Int decimal places");
            if (is(0,"Text")) return args[0];
            return {"Text","n_text_" + args[0].type + "(" + args[0].code + ")",
                    post_ir(args[0],"to-text",args[0].type)};
        }
        if (name == "splitText") {
            if (args.size() != 2 || !is(0,"Text") || !is(1,"Text")) fail(line,"splitText requires Text and Text");
            program.used_types.insert("List[Text]");
            return {"List[Text]","n_split_text(" + args[0].code + ", " + args[1].code + ")",
                    raw_ir(args[0],args[1],"split-text")};
        }
        if (args.size() != 2 || !list_type(args[0].type)) fail(line,"append requires a List and a value");
        string element = element_type(args[0].type);
        if (!compatible(args[1].type,element)) fail(line,"append expects " + element + ", got " + args[1].type);
        program.used_types.insert(args[0].type);
        Value value{element,args[1].code,convert_ir(args[1],element)};
        return {args[0].type,"n_append_" + mangle(args[0].type) + "(" + args[0].code + ", " + value.code + ")",
                raw_ir(args[0],value,"append")};
    }
    Value product() {
        Value a = primary();
        while (peek() == "*" || peek() == "/" || peek() == "%") {
            string op = tokens[pos++].text;
            Value b = primary();
            if (op != "*") {
                a = divide(a,b,op);
                continue;
            }
            if ((a.type != "Int" && a.type != "Decimal") || (b.type != "Int" && b.type != "Decimal")) fail(line,"expected numeric operands");
            a = {a.type == "Decimal" || b.type == "Decimal" ? "Decimal" : "Int","(" + a.code + " * " + b.code + ")",binary_ir(a,b,"*")};
        }
        return a;
    }
    Value sum() {
        Value a = product();
        while (peek() == "+" || peek() == "-") {
            string op = tokens[pos++].text;
            Value b = product();
            if (op == "+" && a.type == "Text" && b.type == "Text") {
                unit.needs_runtime = true;
                a = {"Text","n_concat(" + a.code + ", " + b.code + ")",raw_ir(a,b,"concat")};
                continue;
            }
            if ((a.type != "Int" && a.type != "Decimal") || (b.type != "Int" && b.type != "Decimal")) fail(line,"expected numeric operands or Text + Text");
            a = {a.type == "Decimal" || b.type == "Decimal" ? "Decimal" : "Int","(" + a.code + " " + op + " " + b.code + ")",binary_ir(a,b,op)};
        }
        return a;
    }
    // Short-circuit operators. The right operand sits between the operator and
    // "end-logic", which also stops constant folding across the join.
    Value logical(const Value &a, const Value &b, const string &op) {
        if (a.type != "Bool" || b.type != "Bool") fail(line,op + " requires Bool operands");
        vector<Op> ir;
        if (!a.ir.empty() && !b.ir.empty()) {
            ir = post_ir(a,op,"");
            ir.insert(ir.end(),b.ir.begin(),b.ir.end());
            ir.push_back({"end-logic",""});
        }
        return {"Bool","(" + a.code + (op == "and" ? " && " : " || ") + b.code + ")",ir};
    }
    Value conjunction() {
        Value a = comparison();
        while (take("and")) { Value b = comparison(); a = logical(a,b,"and"); }
        return a;
    }
    Value compare() {
        Value a = conjunction();
        while (take("or")) { Value b = conjunction(); a = logical(a,b,"or"); }
        return a;
    }
    Value comparison() {
        Value a = sum();
        static const std::set<string> ops = {"==","!=","<","<=",">",">="};
        if (ops.count(peek())) {
            string op = tokens[pos++].text;
            Value b = sum();
            if (a.type == "Text" && b.type == "Text" && (op == "==" || op == "!=")) {
                unit.needs_runtime = true;
                return {"Bool","(strcmp(" + a.code + ", " + b.code + ") " + op + " 0)",raw_ir(a,b,"text" + op)};
            }
            if ((!primitive(a.type) || !primitive(b.type) || a.type == "Text" || b.type == "Text"))
                fail(line,"invalid comparison");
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
string compile_block(const vector<Stmt> &body, Env env, Unit &u, Program &p,
                     bool &returned, int depth, std::set<string> mutable_vars = {}) {
    string code, pad(depth * 4,' ');
    returned = false;
    for (const auto &s : body) {
        if (returned) fail(s.line,"unreachable statement");
        Value v = Expression(s.expr,s.line,env,u,p).evaluate();
        p.used_types.insert(v.type);
        track_type(u,v.type,p);
        if (s.kind == "let" || s.kind == "var") {
            if (env.count(s.name)) fail(s.line,"duplicate value " + s.name);
            env[s.name] = v.type;
            if (s.kind == "var") mutable_vars.insert(s.name);
            code += pad + ctype(v.type) + " n_" + s.name + " = " + v.code + ";\n";
        } else if (s.kind == "set") {
            if (!mutable_vars.count(s.name)) fail(s.line,"cannot set immutable or unknown value " + s.name);
            if (!compatible(v.type,env.at(s.name))) fail(s.line,"cannot assign " + v.type + " to " + env.at(s.name));
            code += pad + "n_" + s.name + " = " + v.code + ";\n";
        } else if (s.kind == "return") {
            if (!compatible(v.type,u.output)) fail(s.line,"expected " + u.output + ", got " + v.type);
            code += pad + "return " + v.code + ";\n";
            returned = true;
        } else if (s.kind == "for") {
            if (!list_type(v.type)) fail(s.line,"for requires a List");
            if (env.count(s.name)) fail(s.line,"duplicate value " + s.name);
            string elem = element_type(v.type), id = std::to_string(p.temp_id++);
            string collection = "g_tmp_list_" + id, index = "g_tmp_index_" + id;
            auto inner = env;
            inner[s.name] = elem;
            bool ignored;
            string loop = compile_block(s.yes,inner,u,p,ignored,depth+2,mutable_vars);
            code += pad + "{\n" + pad + "    " + ctype(v.type) + " " + collection + " = " + v.code + ";\n";
            code += pad + "    for (long long " + index + " = 0; " + index + " < " + collection + ".len; ++" + index + ") {\n";
            code += pad + "        " + ctype(elem) + " n_" + s.name + " = " + collection + ".data[" + index + "];\n";
            code += loop + pad + "    }\n" + pad + "}\n";
        } else {
            if (v.type != "Bool") fail(s.line,"if requires Bool");
            bool a, b;
            string yes = compile_block(s.yes,env,u,p,a,depth+1,mutable_vars);
            string no = compile_block(s.no,env,u,p,b,depth+1,mutable_vars);
            code += pad + "if (" + v.code + ") {\n" + yes + pad + "} else {\n" + no + pad + "}\n";
            returned = a && b;
        }
    }
    return code;
}
#include "c_runtime.hpp"

string compile(Program &p) {
    string declarations, bodies;
    for (const auto &name : p.order) {
        Unit &u = p.units.at(name);
        u.deps.clear();
        u.type_deps.clear();
        u.needs_runtime = false;
        track_type(u,u.output,p);
        for (const auto &input : u.inputs) track_type(u,input.second,p);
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
    TypeEmitter types{p, {}, {}, {}};
    return types.emit_all() + "\n" + declarations + "\n" + bodies;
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
string record_source(const Program &p, const Record &r) {
    string result;
    int line = r.line;
    while (line <= static_cast<int>(p.source.size())) {
        if (!result.empty()) result += "\n";
        result += p.source.at(line-1);
        if (line > r.line && trim(strip_comment(p.source.at(line-1))) == "end") break;
        ++line;
    }
    return result;
}
void context(const Program &p, string name, bool deps, bool source, bool json, bool compact) {
    vector<string> names = name.empty() ? p.order : vector<string>{name};
    std::set<string> seen(names.begin(),names.end()), seen_records;
    vector<string> records;
    if (deps) {
        for (size_t i = 0; i < names.size(); ++i) {
            const Unit &u = p.units.at(names[i]);
            for (const auto &dep : u.deps)
                if (seen.insert(dep).second) names.push_back(dep);
            for (const auto &r : u.type_deps)
                if (seen_records.insert(r).second) records.push_back(r);
        }
        for (size_t i = 0; i < records.size(); ++i) {
            for (const auto &field : p.records.at(records[i]).fields) {
                string t = field.second;
                while (list_type(t)) t = element_type(t);
                if (p.records.count(t) && seen_records.insert(t).second) records.push_back(t);
            }
        }
    }
    if (compact) {
        auto show = [&](int line, const string &text) {
            size_t owner = p.modules.owners.at(line-1);
            const Module &module = p.modules.files[owner];
            std::cout << "# " << module.display << ":" << locations.at(line-1).line << "\n";
            auto imports = p.modules.used_imports(owner,text);
            if (!imports.empty()) {
                std::cout << "# imports";
                for (const auto &alias : imports)
                    std::cout << " " << alias << "=" << p.modules.files[module.imports.at(alias)].display;
                std::cout << "\n";
            }
            std::cout << text << "\n\n";
        };
        for (const auto &n : names) show(p.units.at(n).line,source_for(p,p.units.at(n)));
        for (const auto &n : records) show(p.records.at(n).line,record_source(p,p.records.at(n)));
        return;
    }
    auto display = [&](const string &name) { return p.modules.display_name(name); };
    auto local_line = [](int line) { return locations.at(line-1).line; };
    auto metadata = [&](int line, const string &original) {
        size_t owner = p.modules.owners.at(line-1);
        const Module &module = p.modules.files[owner];
        if (owner) std::cout << ",\"module\":" << json_string(module.display);
        if (source) {
            auto imports = p.modules.used_imports(owner,original);
            if (!imports.empty()) {
                std::cout << ",\"imports\":{";
                size_t i = 0;
                for (const auto &alias : imports) {
                    if (i++) std::cout << ",";
                    auto target = module.imports.at(alias);
                    std::cout << json_string(alias) << ":" << json_string(p.modules.files[target].display);
                }
                std::cout << "}";
            }
        }
    };
    if (json) std::cout << "[";
    for (size_t i = 0; i < names.size(); ++i) {
        const Unit &u = p.units.at(names[i]);
        if (json) {
            if (i) std::cout << ",";
            std::cout << "{\"unit\":" << json_string(display(u.name)) << ",\"inputs\":{";
            for (size_t j = 0; j < u.inputs.size(); ++j) {
                if (j) std::cout << ",";
                std::cout << json_string(u.inputs[j].first) << ":" << json_string(p.modules.display_type(u.inputs[j].second));
            }
            std::cout << "},\"output\":" << json_string(p.modules.display_type(u.output)) << ",\"dependencies\":[";
            size_t j = 0;
            for (const auto &dep : u.deps) {
                if (j++) std::cout << ",";
                std::cout << json_string(display(dep));
            }
            std::cout << "],\"line\":" << local_line(u.line);
            metadata(u.line,source ? source_for(p,u) : "");
            if (!u.type_deps.empty()) {
                std::cout << ",\"types\":[";
                j = 0;
                for (const auto &r : u.type_deps) {
                    if (j++) std::cout << ",";
                    std::cout << json_string(display(r));
                }
                std::cout << "]";
            }
            if (source) std::cout << ",\"source\":" << json_string(source_for(p,u));
            std::cout << "}";
        } else {
            std::cout << "unit " << display(u.name) << "\n";
            if (!u.inputs.empty()) {
                std::cout << "in";
                for (const auto &a : u.inputs) std::cout << " " << a.first << ":" << p.modules.display_type(a.second);
                std::cout << "\n";
            }
            std::cout << "out " << p.modules.display_type(u.output) << "\n";
            if (!u.deps.empty()) {
                std::cout << "deps";
                for (const auto &dep : u.deps) std::cout << " " << display(dep);
                std::cout << "\n";
            }
            if (!u.type_deps.empty()) {
                std::cout << "types";
                for (const auto &r : u.type_deps) std::cout << " " << display(r);
                std::cout << "\n";
            }
            if (source) std::cout << source_for(p,u) << "\n";
        }
    }
    for (size_t i = 0; i < records.size(); ++i) {
        const Record &r = p.records.at(records[i]);
        if (json) {
            std::cout << ",{\"record\":" << json_string(display(r.name)) << ",\"fields\":{";
            for (size_t j = 0; j < r.fields.size(); ++j) {
                if (j) std::cout << ",";
                std::cout << json_string(r.fields[j].first) << ":" << json_string(p.modules.display_type(r.fields[j].second));
            }
            std::cout << "},\"line\":" << local_line(r.line);
            metadata(r.line,source ? record_source(p,r) : "");
            if (source) std::cout << ",\"source\":" << json_string(record_source(p,r));
            std::cout << "}";
        } else {
            std::cout << "record " << display(r.name) << "\n";
            for (const auto &field : r.fields) std::cout << field.first << ":" << p.modules.display_type(field.second) << "\n";
            if (source) std::cout << record_source(p,r) << "\n";
        }
    }
    if (json) std::cout << "]\n";
}

// Comment lines directly above a declaration, which describe its behavior.
vector<string> leading_comments(const Program &p, int line) {
    vector<string> comments;
    size_t owner = p.modules.owners.at(line-1);
    for (int n = line-1; n > 0 && p.modules.owners.at(n-1) == owner; --n) {
        string text = trim(p.source.at(n-1));
        if (text.empty() || text[0] != '#') break;
        comments.insert(comments.begin(),text);
    }
    return comments;
}
bool calls_unit(const string &text, const string &name) {
    for (size_t i=0; i<text.size();) {
        if (text[i] == '"') {
            for (++i; i < text.size() && text[i] != '"'; ++i) if (text[i] == '\\') ++i;
            ++i;
        } else if (ident_start(text[i])) {
            size_t start = i++;
            while (i < text.size() && ident_char(text[i])) ++i;
            if (text.substr(start,i-start) != name || (start && text[start-1] == '.')) continue;
            while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
            if (i < text.size() && text[i] == '(') return true;
        } else ++i;
    }
    return false;
}
// Everything needed to change one unit: its source, the contracts it uses, the
// record types they mention and the lines that call it.
void edit_context(const Program &p, const string &name, bool json) {
    const Unit &target = p.units.at(name);
    size_t owner = p.modules.owners.at(target.line-1);
    const Module &module = p.modules.files[owner];
    auto place = [&](int line) {
        return p.modules.files[p.modules.owners.at(line-1)].display + ":" + std::to_string(locations.at(line-1).line);
    };
    auto joined = [&](int line) {
        string text;
        for (const auto &comment : leading_comments(p,line)) text += comment + "\n";
        return text;
    };
    vector<string> uses, records;
    std::set<string> seen;
    auto add_type = [&](string type) {
        while (list_type(type)) type = element_type(type);
        if (p.records.count(type) && seen.insert(type).second) records.push_back(type);
    };
    for (const auto &type : target.type_deps) add_type(type);
    for (const auto &dep : target.deps) {
        if (dep == name) continue;
        uses.push_back(dep);
        for (const auto &input : p.units.at(dep).inputs) add_type(input.second);
        add_type(p.units.at(dep).output);
    }
    for (size_t i=0; i<records.size(); ++i)
        for (const auto &field : p.records.at(records[i]).fields) add_type(field.second);
    struct Call { string unit; int line; };
    vector<Call> calls;
    for (const auto &caller : p.order) {
        const Unit &u = p.units.at(caller);
        if (caller == name || !u.deps.count(name)) continue;
        for (const auto &line : p.lines)
            if (line.number > u.line && line.number < u.end && calls_unit(line.text,name))
                calls.push_back({caller,line.number});
    }
    auto source_line = [&](int line) { return trim(strip_comment(p.source.at(line-1))); };
    if (json) {
        auto fields = [&](const vector<std::pair<string,string>> &items) {
            string text = "{";
            for (size_t i=0; i<items.size(); ++i)
                text += (i ? "," : "") + json_string(items[i].first) + ":" + json_string(p.modules.local_type(owner,items[i].second));
            return text + "}";
        };
        auto comment = [&](int line) {
            string text = joined(line);
            return text.empty() ? "" : ",\"comment\":" + json_string(text.substr(0,text.size()-1));
        };
        std::cout << "{\"unit\":" << json_string(p.modules.local_name(owner,name))
                  << ",\"location\":" << json_string(place(target.line)) << ",\"imports\":{";
        size_t i = 0;
        for (const auto &item : module.imports)
            std::cout << (i++ ? "," : "") << json_string(item.first) << ":" << json_string(p.modules.files[item.second].display);
        std::cout << "}" << comment(target.line) << ",\"source\":" << json_string(source_for(p,target)) << ",\"uses\":[";
        i = 0;
        for (const auto &dep : uses) {
            const Unit &u = p.units.at(dep);
            std::cout << (i++ ? "," : "") << "{\"unit\":" << json_string(p.modules.local_name(owner,dep))
                      << ",\"inputs\":" << fields(u.inputs)
                      << ",\"output\":" << json_string(p.modules.local_type(owner,u.output)) << comment(u.line) << "}";
        }
        std::cout << "],\"types\":[";
        i = 0;
        for (const auto &type : records) {
            const Record &r = p.records.at(type);
            std::cout << (i++ ? "," : "") << "{\"record\":" << json_string(p.modules.local_name(owner,type))
                      << ",\"fields\":" << fields(r.fields) << comment(r.line) << "}";
        }
        std::cout << "],\"callers\":[";
        i = 0;
        for (const auto &call : calls)
            std::cout << (i++ ? "," : "") << "{\"unit\":" << json_string(p.modules.display_name(call.unit))
                      << ",\"location\":" << json_string(place(call.line))
                      << ",\"source\":" << json_string(source_line(call.line)) << "}";
        std::cout << "]}\n";
        return;
    }
    std::cout << "# edit " << place(target.line) << "\n";
    if (!module.imports.empty()) {
        std::cout << "# imports";
        for (const auto &item : module.imports)
            std::cout << " " << item.first << "=" << p.modules.files[item.second].display;
        std::cout << "\n";
    }
    std::cout << joined(target.line) << source_for(p,target) << "\n";
    if (!uses.empty()) std::cout << "\n# uses\n";
    for (const auto &dep : uses) {
        const Unit &u = p.units.at(dep);
        std::cout << joined(u.line) << p.modules.local_name(owner,dep) << "(";
        for (size_t i=0; i<u.inputs.size(); ++i)
            std::cout << (i ? ", " : "") << u.inputs[i].first << ": " << p.modules.local_type(owner,u.inputs[i].second);
        std::cout << ") out " << p.modules.local_type(owner,u.output) << "\n";
    }
    if (!records.empty()) std::cout << "\n# types\n";
    for (const auto &type : records) {
        const Record &r = p.records.at(type);
        // Show a record from the unit's own file as written, so it can be edited.
        string shown = p.modules.local_name(owner,type);
        if (p.modules.owners.at(r.line-1) == owner && module.exports.count(shown)) std::cout << joined(r.line) << "export ";
        else std::cout << joined(r.line);
        std::cout << "record " << shown << "\n";
        for (const auto &field : r.fields)
            std::cout << "    " << field.first << ": " << p.modules.local_type(owner,field.second) << "\n";
        std::cout << "end\n";
    }
    if (!calls.empty()) std::cout << "\n# callers\n";
    for (const auto &call : calls)
        std::cout << place(call.line) << " " << p.modules.local_name(p.modules.owners.at(call.line-1),call.unit)
                  << ": " << source_line(call.line) << "\n";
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
// Content fingerprints are for local cache invalidation, not authentication.
struct Fingerprint {
    uint64_t value = 14695981039346656037ull;
    void bytes(const char *p, size_t n) {
        for (size_t i=0; i<n; ++i) {
            value ^= static_cast<unsigned char>(p[i]);
            value *= 1099511628211ull;
        }
    }
    void add(const string &s) { bytes(s.data(),s.size()); bytes("\0",1); }
    string str() const { return std::to_string(value); }
    void file(const fs::path &path) {
        std::ifstream in(path,std::ios::binary);
        if (!in) throw Error("cannot fingerprint " + path.string());
        char buf[8192];
        while (in) { in.read(buf,sizeof(buf)); bytes(buf,static_cast<size_t>(in.gcount())); }
        if (in.bad()) throw Error("cannot read " + path.string());
    }
};
fs::path compiler_path(const string &argv0) {
    if (fs::exists("/proc/self/exe")) return "/proc/self/exe";
    if (fs::exists(argv0)) return fs::absolute(argv0);
    const char *path = std::getenv("PATH");
    if (path) {
        std::istringstream paths(path);
        string dir;
#ifdef _WIN32
        char separator = ';';
#else
        char separator = ':';
#endif
        while (std::getline(paths,dir,separator)) {
            fs::path candidate = fs::path(dir) / argv0;
            if (fs::exists(candidate)) return fs::absolute(candidate);
        }
    }
    throw Error("cannot locate compiler for incremental cache");
}
string project_fingerprint(const Program &p, const string &argv0, const string &options) {
    Fingerprint hash;
    hash.add("nave-cache-v1");
    hash.add(options);
    hash.file(compiler_path(argv0));
    for (const auto &module : p.modules.files) hash.add(module.path.string());
    for (const auto &line : p.source) hash.add(line);
    return hash.str();
}
string file_fingerprint(const fs::path &path) {
    Fingerprint hash;
    hash.file(path);
    return hash.str();
}
bool cache_matches(const fs::path &cache, const string &key, const fs::path &output = {}) {
    std::ifstream in(cache);
    string saved, digest;
    if (!std::getline(in,saved) || saved != key) return false;
    if (output.empty()) return true;
    if (!std::getline(in,digest) || !fs::is_regular_file(output)) return false;
    return digest == file_fingerprint(output);
}
void save_cache(const fs::path &cache, const string &key, const fs::path &output = {}) {
    std::ofstream out(cache,std::ios::trunc);
    if (!out) throw Error("cannot write cache " + cache.string());
    out << key << "\n";
    if (!output.empty()) out << file_fingerprint(output) << "\n";
    out.close();
    if (!out) throw Error("cannot write cache " + cache.string());
}
string executable_source(const string &code, const Unit &entry) {
    string s = "#include <stdio.h>\n#include <stdlib.h>\n#include <errno.h>\n#include <string.h>\n";
    s += code + "\nint main(int argc, char **argv) {\natexit(n_cleanup);\n";
    s += "if (argc != " + std::to_string(entry.inputs.size()+1) +
         ") { fprintf(stderr, \"wrong number of arguments\\n\"); return 2; }\n";
    string args;
    for (size_t i = 0; i < entry.inputs.size(); ++i) {
        string n = std::to_string(i+1);
        const string &t = entry.inputs[i].second;
        if (i) args += ", ";
        args += "arg_" + n;
        if (t == "Text") {
            s += "const char *arg_" + n + " = argv[" + n + "];\n";
        } else if (t == "Bool") {
            s += "int arg_" + n + ";\n";
            s += "if (!strcmp(argv[" + n + "], \"true\")) arg_" + n + " = 1;\n";
            s += "else if (!strcmp(argv[" + n + "], \"false\")) arg_" + n + " = 0;\n";
            s += "else { fprintf(stderr, \"expected Bool\\n\"); return 2; }\n";
        } else {
            if (t != "Int" && t != "Decimal") throw Error("entry arguments must be Int, Decimal, Bool or Text");
            s += "char *end_" + n + "; errno = 0;\n";
            s += ctype(t) + " arg_" + n + " = " + (t == "Int" ? "strtoll" : "strtod") +
                 "(argv[" + n + "], &end_" + n + (t == "Int" ? ", 10" : "") + ");\n";
            s += "if (errno || end_" + n + " == argv[" + n + "] || *end_" + n +
                 ") { fprintf(stderr, \"invalid number\\n\"); return 2; }\n";
        }
    }
    s += ctype(entry.output) + " result = u_" + entry.name + "(" + args + ");\n";
    s += "n_print_" + mangle(entry.output) + "(result); putchar(10);\n";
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
              << "  nave check FILE [--incremental]\n"
              << "  nave context FILE [--unit NAME] [--deps] [--source] [--json | --compact]\n"
              << "  nave context FILE --unit NAME --edit [--json]\n"
              << "  nave run FILE [--entry NAME] [--backend auto|native|c] [VALUES...]\n"
              << "  nave build FILE -o OUTPUT [--entry NAME] [--backend auto|native|c] [--incremental]\n";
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
        bool deps = false, source = false, json = false, compact = false, incremental = false, edit = false;
        vector<string> values;
        for (int i = 3; i < argc; ++i) {
            string a = argv[i];
            auto next = [&]() -> string {
                if (++i >= argc) throw Error("missing value for " + a);
                return argv[i];
            };
            if ((command == "check" || command == "build") && a == "--incremental") incremental = true;
            else if (command == "context" && a == "--unit") selected = next();
            else if (command == "context" && a == "--deps") deps = true;
            else if (command == "context" && a == "--source") source = true;
            else if (command == "context" && a == "--json") json = true;
            else if (command == "context" && a == "--compact") compact = true;
            else if (command == "context" && a == "--edit") edit = true;
            else if ((command == "run" || command == "build") && a == "--entry") entry = next();
            else if ((command == "run" || command == "build") && a == "--backend") backend = next();
            else if (command == "build" && (a == "-o" || a == "--output")) output = next();
            else if (command == "run") values.push_back(a);
            else throw Error("unexpected argument " + a);
        }
        try {
            Program program(path);
            fs::path cache;
            string cache_key;
            if (incremental) {
                if (command == "build" && output.empty()) throw Error("build requires -o OUTPUT");
                fs::path artifact = command == "build" ? fs::absolute(output) : fs::path(path);
                cache = artifact.string() + ".nave-cache";
                cache_key = project_fingerprint(program,argv[0],command + ":" + entry + ":" + backend);
                if (cache_matches(cache,cache_key,command == "build" ? artifact : fs::path())) {
                    if (command == "check") std::cout << "OK (cached)\n";
                    return 0;
                }
            }
            string code = compile(program);
            if (command == "check") {
                if (incremental) save_cache(cache,cache_key);
                std::cout << "OK\n"; return 0;
            }
            if (command == "context") {
                if (edit) {
                    if (selected.empty() || deps || source || compact)
                        throw Error("--edit requires --unit and can only be combined with --json");
                    // Accept private units by the path::Name form used in context output.
                    auto shown = std::find_if(program.modules.display_names.begin(),program.modules.display_names.end(),
                        [&](const auto &item) { return item.second == selected; });
                    selected = shown != program.modules.display_names.end() ? shown->first
                                                                            : program.modules.resolve_root(selected);
                    if (!program.units.count(selected)) throw Error("unknown unit " + selected);
                    edit_context(program,selected,json); return 0;
                }
                if (compact && (!source || json)) throw Error("--compact requires --source and cannot be combined with --json");
                if (!selected.empty()) selected = program.modules.resolve_root(selected);
                if (!selected.empty() && !program.units.count(selected)) throw Error("unknown unit " + selected);
                context(program,selected,deps,source,json,compact); return 0;
            }
            entry = program.modules.resolve_root(entry);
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
            if (command == "build") {
                if (incremental) save_cache(cache,cache_key,destination);
                return 0;
            }
            string cmd = shell_arg(exe.string());
            for (const auto &value : values) cmd += " " + shell_arg(value);
            return execute(cmd);
        } catch (const SourceError &) { throw; }
          catch (const Error &e) { throw Error(path + ":" + e.what()); }
    } catch (const std::exception &e) {
        std::cerr << "nave: " << e.what() << "\n";
        return 1;
    }
}
