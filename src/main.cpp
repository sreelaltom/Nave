// Nave's standalone bootstrap compiler. Build with a C++17 compiler.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using std::string;
using std::vector;

struct Error : std::runtime_error { using std::runtime_error::runtime_error; };
struct ProblemsError : Error { using Error::Error; };
struct Location { string path; int line; string file; }; // file is the full path.
vector<Location> locations;
vector<string> read_lines; // The text of each of them.
string source_location(int line) {
    if (line > 0 && static_cast<size_t>(line) <= locations.size()) {
        const auto &loc = locations[line-1];
        return loc.path + ":" + std::to_string(loc.line);
    }
    return std::to_string(line);
}
// New text for a wrong line, which can be several lines or none. A fix that is
// not sure guesses what was meant.
struct Fix { int line = 0; vector<string> lines; bool sure = true; };
struct SourceError : Error {
    int line;
    string message;
    Fix fix;
    SourceError(int line, const string &message)
        : Error(source_location(line) + ": " + message), line(line), message(message) {}
};
// Turns internal names into the names used in the file that contains a line.
std::function<string(int,const string &)> readable = [](int, const string &message) { return message; };
[[noreturn]] void fail(int line, const string &message, const Fix &fix = {}) {
    SourceError error(line,readable(line,message));
    error.fix = fix;
    throw error;
}
// Stop checking code that depends on a declaration with a reported mistake. An
// empty message is not shown, because the mistake itself already is.
[[noreturn]] void give_up(int line) { throw SourceError(line,""); }
// The first mistake found on each line. Checking continues after a mistake, so
// that one run shows the mistakes of every unit.
std::map<int,string> problems;
std::set<int> statements, checked; // Lines with a statement, and those whose statement is right.
std::map<int,Fix> fixes; // Proposed for some of them, see corrections.hpp.
std::set<int> skipped; // Lines not checked because of a mistake elsewhere.
void report(const SourceError &e) {
    if (e.message.empty()) skipped.insert(e.line);
    else if (problems.emplace(e.line,e.message).second && e.fix.line) fixes[e.line] = e.fix;
}
// Report a mistake on the line that has to change, and leave the line that needs it.
[[noreturn]] void fail_at(const Fix &fix, const string &message, int line) {
    SourceError error(fix.line,readable(fix.line,message));
    error.fix = fix;
    report(error);
    give_up(line);
}
void report(int line, const string &message) { problems.emplace(line,message); }
bool has_problem(int first, int last) {
    auto it = problems.lower_bound(first);
    auto other = skipped.lower_bound(first);
    return (it != problems.end() && it->first <= last) || (other != skipped.end() && *other <= last);
}
[[noreturn]] void fail_with_problems() {
    throw ProblemsError("the program has mistakes");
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
const std::set<string> reserved = {"unit","out","end","let","if","else","uses","try","fail",
                                  "true","false","not","and","or","record","for","while","in","var","set","Int","Decimal","Bool","Text","List","Map","size","joinText","splitText","append","toText","toInt","toJson","import","export","as"};
void name_check(const string &s, int line) {
    if (!identifier(s) || reserved.count(s)) fail(line, "invalid or reserved name " + s);
}
// What a name or type from another language is called here, or an empty text.
string other_name(const string &name) {
    static const std::map<string,string> names = {
        {"null","there is no null, use a record with present and value, such as core.MaybeInt"},
        {"len","use size"},{"length","use size"},{"count","use size"},{"str","use toText"},{"string","use Text"},{"String","use Text"},
        {"print","import std/io.nave for io.WriteLine, or return the text from Main"},
        {"range","import std/collections.nave for RangeInt(start, stop)"},
        {"int","use toInt for a Decimal, or ParseInt from std/text.nave for a Text"},
        {"isInt","ParseInt from std/text.nave gives a record with ok and value"},
        {"parseInt","use ParseInt from std/text.nave"},{"float","use ParseDecimal from std/text.nave"},
        {"Map","use Map[Text, Int]() with the types of the keys and values"},{"True","use true"},{"False","use false"},
        {"abs","import std/math.nave for AbsInt or AbsDecimal"},{"split","use splitText"},{"join","use joinText"},{"push","use append"},
        {"match","there is no match, use if and else if"},{"switch","there is no switch, use if and else if"},
        {"if","there is no if inside an expression, use an if block"},{"lambda","there are no lambdas, write a unit"}};
    static const std::map<string,string> same = {{"nil","null"},{"None","null"},{"undefined","null"},{"NULL","null"},{"println","print"},
        {"Dict","Map"},{"dict","Map"},{"HashMap","Map"},{"map","Map"},{"Integer","Int"},{"integer","Int"},{"Long","Int"},{"long","Int"},{"i64","Int"},{"i32","Int"},{"int64","Int"},{"Real","Decimal"},{"real","Decimal"},{"Number","Decimal"},{"number","Decimal"},{"f64","Decimal"},{"float64","Decimal"},{"double","Decimal"},{"Double","Decimal"},{"Float","Decimal"},
        {"bool","Bool"},{"boolean","Bool"},{"Boolean","Bool"},{"text","Text"},{"list","List"}};
    auto direct = names.find(name);
    if (direct != names.end()) return direct->second;
    auto other = same.find(name);
    if (other == same.end()) return "";
    direct = names.find(other->second);
    return direct != names.end() ? direct->second : "use " + other->second;
}
// A type from another language as it is written here, such as List<string>,
// int[] or dict[str, int]. Names that are not known stay as they are.
string translated_type(string type) {
    type = trim(type);
    if (type.size() > 2 && type.compare(type.size()-2,2,"[]") == 0) return "List[" + translated_type(type.substr(0,type.size()-2)) + "]";
    if (type.size() > 2 && type[0] == '[' && type.back() == ']') return "List[" + translated_type(type.substr(1,type.size()-2)) + "]";
    const size_t open = type.find_first_of("[<(");
    if (open == string::npos) {
        if (type == "int") return "Int";
        if (type == "float") return "Decimal";
        if (type == "str") return "Text";
        const string hint = other_name(type);
        return hint.rfind("use ",0) == 0 && identifier(hint.substr(4)) ? hint.substr(4) : type;
    }
    static const std::set<string> lists = {"List","list","Array","array","Vec","vector","Seq"}, maps = {"Map","map","Dict","dict","HashMap"};
    const string name = trim(type.substr(0,open));
    if (!lists.count(name) && !maps.count(name)) return type;
    string result, part;
    int depth = 0;
    for (char c : type.substr(open+1,type.size()-open-2) + ",") {
        depth += (c == '[' || c == '<' || c == '(') - (c == ']' || c == '>' || c == ')');
        if (c != ',' || depth) { part += c; continue; }
        result += (result.empty() ? "" : ", ") + translated_type(part);
        part.clear();
    }
    return (lists.count(name) ? "List[" : "Map[") + result + "]";
}
string with_hint(const string &message, const string &hint) { return hint.empty() ? message : message + ", " + hint; }
bool primitive(const string &s) { return s == "Int" || s == "Decimal" || s == "Bool" || s == "Text"; }
bool list_type(const string &s) { return s.size() > 6 && s.rfind("List[",0) == 0 && s.back() == ']'; }
string element_type(const string &s) { return s.substr(5,s.size()-6); }
// Always written as Map[Key, Value], with Int or Text for Key.
bool map_type(const string &s) { return s.size() > 6 && s.rfind("Map[",0) == 0 && s.back() == ']' && s.find(", ") != string::npos; }
string key_type(const string &s) { return s.substr(4,s.find(", ")-4); }
string value_type(const string &s) { auto at = s.find(", ") + 2; return s.substr(at,s.size()-at-1); }
// The type inside all lists and maps around it.
string inner_type(string s) {
    while (list_type(s) || map_type(s)) s = list_type(s) ? element_type(s) : value_type(s);
    return s;
}
// The names in a type, such as Map, Text and T in Map[Text, T].
vector<string> type_names(const string &type) {
    vector<string> names(1);
    for (char c : type) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') names.back() += c;
        else if (!names.back().empty()) names.emplace_back();
    }
    return names;
}
// A type with others in place of some of its names.
string with_types(const string &type, const std::map<string,string> &types) {
    if (types.empty()) return type;
    string out, name;
    for (char c : type + ' ') {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') { name += c; continue; }
        auto other = types.find(name);
        out += other == types.end() ? name : other->second;
        name.clear();
        out += c;
    }
    return trim(out);
}
string mangle(const string &s) {
    if (map_type(s)) return (key_type(s) == "Text" ? "t_" : "i_") + mangle(value_type(s));
    if (list_type(s)) return "l_" + mangle(element_type(s));
    return (primitive(s) ? "p_" : "r_") + s;
}
string ctype(const string &s) {
    if (s == "Int") return "long long";
    if (s == "Decimal") return "double";
    if (s == "Bool") return "int";
    if (s == "Text") return "const char *";
    if (map_type(s)) return "n_map";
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
// Replace from, a part of a line in internal names, by to. Without a match there is no fix.
Fix swapped(int line, const string &from, const string &to, bool sure = true) {
    if (line < 1 || static_cast<size_t>(line) > read_lines.size()) return {};
    const string &raw = read_lines[static_cast<size_t>(line)-1];
    const string code = strip_comment(raw), old = readable(line,from);
    size_t at = old.empty() ? string::npos : code.rfind(old);
    if (at == string::npos || from == to) return {};
    return {line,{raw.substr(0,at) + readable(line,to) + raw.substr(at+old.size())},sure};
}
// Replace everything on a line except its indentation and comment.
Fix statement_fix(int line, const string &text, bool sure = true) {
    if (line < 1 || static_cast<size_t>(line) > read_lines.size()) return {};
    return swapped(line,trim(strip_comment(read_lines[static_cast<size_t>(line)-1])),text,sure);
}
Fix inserted(int line, const string &text, bool before) {
    if (line < 1 || static_cast<size_t>(line) > read_lines.size()) return {};
    const string &raw = read_lines[static_cast<size_t>(line)-1];
    const string added = raw.substr(0,raw.find_first_not_of(" \t")) + text;
    return {line,before ? vector<string>{added,raw} : vector<string>{raw,added}};
}
// The changes between two names, counting neighbours in the wrong order once.
size_t distance(const string &a, const string &b) {
    vector<vector<size_t>> d(a.size()+1,vector<size_t>(b.size()+1));
    for (size_t i=0; i<=a.size(); ++i) d[i][0] = i;
    for (size_t j=0; j<=b.size(); ++j) d[0][j] = j;
    for (size_t i=1; i<=a.size(); ++i) for (size_t j=1; j<=b.size(); ++j) {
        d[i][j] = std::min({d[i-1][j]+1,d[i][j-1]+1,d[i-1][j-1]+(a[i-1] != b[j-1])});
        if (i > 1 && j > 1 && a[i-1] == b[j-2] && a[i-2] == b[j-1]) d[i][j] = std::min(d[i][j],d[i-2][j-2]+1);
    }
    return d[a.size()][b.size()];
}
// The one name that was probably meant, or an empty text. Case and _ do not count.
string closest(const string &name, const vector<string> &names) {
    auto plain = [](const string &s) {
        string out;
        for (char c : s.substr(s.rfind('.') == string::npos ? 0 : s.rfind('.')+1))
            if (c != '_') out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return out;
    };
    const string wanted = plain(name);
    size_t best = wanted.size() < 4 ? 1 : wanted.size() < 8 ? 2 : 3; // One more than allowed.
    string found;
    bool tied = false;
    for (const auto &item : names) {
        size_t now = distance(wanted,plain(item));
        if (now < best) { best = now; found = item; tied = false; }
        else if (now == best && !found.empty() && item != found) tied = true;
    }
    return tied ? "" : found;
}
// The lines of a unit whose first line was written as in other languages, as in
// def Total(a: Int, b: Text) -> Int: or unit Total(a: Int) out Int.
Fix signature_fix(int line) {
    if (line < 1 || static_cast<size_t>(line) > read_lines.size()) return {};
    string text = trim(strip_comment(read_lines[static_cast<size_t>(line)-1])), head;
    if (text.rfind("export ",0) == 0) { head = "export "; text = trim(text.substr(7)); }
    auto space = text.find(' '), from = text.find('('), to = text.rfind(')');
    if (space == string::npos || from == string::npos || to == string::npos || from < space || to < from) return {};
    vector<string> lines = {head + "unit " + trim(text.substr(space+1,from-space-1))};
    string inputs = text.substr(from+1,to-from-1), rest = trim(text.substr(to+1)), input;
    int depth = 0;
    for (char c : inputs + ",") {
        depth += (c == '[') - (c == ']');
        if (c != ',' || depth) { input += c; continue; }
        input = trim(input);
        if (!input.empty()) {
            if (input.find(':') == string::npos) return {};
            lines.push_back("    " + input);
        }
        input.clear();
    }
    if (rest.rfind("uses ",0) == 0 && rest.find(" out ") != string::npos) {
        lines.push_back("    " + trim(rest.substr(0,rest.find(" out "))));
        rest = trim(rest.substr(rest.find(" out ")));
    }
    for (const char *word : {"out ","->","=>",":"}) if (rest.rfind(word,0) == 0) { rest = trim(rest.substr(std::strlen(word))); break; }
    while (!rest.empty() && (rest.back() == ':' || rest.back() == '{')) rest = trim(rest.substr(0,rest.size()-1));
    if (rest.empty() || rest.find(' ') < rest.find('[')) return {};
    lines.push_back("    out " + rest);
    return {line,lines};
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
struct Record {
    string name;
    int line = 0, end = 0;
    vector<std::pair<string,string>> fields;
    bool broken = false; // A mistake in the fields was reported.
};
struct Line { string text; int number; };
struct Stmt {
    string kind, name, expr;
    int line;
    vector<Stmt> yes, no;
    bool broken = false; // It has a reported mistake. Its name may still be used.
    string part = "";    // What follows the name in a set that is a mistake, as in .price or [0].
    bool alone = false;  // Nothing else refers to the map or list that it changes.
};
#include "operations.hpp"
#include "network.hpp"
#include "crypto.hpp"
#include "database.hpp"
// Effects a unit can have on or learn from the world outside the program.
const vector<string> capabilities = {"console","files","network","clock","native"};
// A unit whose body is a from line runs C code. An empty kind selects one of
// Nave's own runtime operations.
struct External { string library, kind, symbol; };
struct Unit {
    string name, output;
    string test;         // The title in quotes, when it is a test.
    vector<string> uses; // Declared capabilities, in the order of capabilities.
    std::set<string> used;
    bool external = false;
    bool repeats = false; // Returns a call of itself.
    External code;
    int uses_line = 0, out_line = 0;
    int line = 0, end = 0;
    vector<std::pair<string,string>> inputs;
    vector<Stmt> body;
    std::set<string> deps, type_deps;
    std::set<string> implied; // Units that conversions call, which the source does not name.
    bool generated = false;   // Made by the compiler, without source.
    bool needs_runtime = false;
    bool broken = false; // A mistake in the contract was reported.
    bool cut = false;    // The rest of the body could not be read after a mistake.
    bool failed = false; // The unit has a mistake.
    std::map<string,int> untyped; // Names with [] or {} as value, and its line, until a use shows the type.
    std::set<string> variables;           // Types such as T in the inputs of a generic unit.
    std::map<string,string> types;        // What they are in a copy of it.
    string original;                      // The generic unit that this is a copy of.
    int called_line = 0;                  // The call that first needed this copy.
    std::set<string> reported; // Unknown names and missing capabilities that need no second message.
};
// The part of the runtime that an external unit needs beyond the common one: 1 for network and hashes, 2 for database.
int operation_part(const Unit &u) {
    if (!u.code.kind.empty()) return 0;
    return u.uses == vector<string>{"network"} || u.code.symbol.rfind("crypto_",0) == 0 ? 1 : u.code.symbol.rfind("db_",0) == 0 ? 2 : 0;
}
#include "modules.hpp"
struct Program;
std::function<void(const Program &)> parsed; // Called when all lines are read, for nave syntax.
string empty_value(const string &type, const Program &p);
struct Program {
    vector<string> source;
    vector<Line> lines;
    vector<string> order;
    std::map<string,Unit> units;
    std::map<string,Record> records;
    std::set<string> used_types;
    std::map<string,std::set<int>> field_lines; // Lines reading any field of a record, and each field.
    size_t pos = 0;
    size_t temp_id = 0;
    Unit *open = nullptr; // The unit being parsed.
    int nesting = 0;      // Blocks around the current line, counting each else if.
    int unclosed = 0;     // An if or for whose end seems to close an outer block.

    Modules modules;
    explicit Program(const string &path, const vector<string> &also = {}) : modules(path,also) {
        source = modules.source;
        readable = [this](int line, const string &message) {
            bool known = line > 0 && static_cast<size_t>(line) <= modules.owners.size();
            return known ? modules.readable(modules.owners[line-1],message) : message;
        };
        for (size_t i=0; i<source.size(); ++i) {
            int line = static_cast<int>(i+1);
            string clean = trim(strip_comment(source[i]));
            try { clean = modules.rewrite(modules.owners[i],source[i],line); }
            catch (const SourceError &e) { report(e); }
            if (!clean.empty()) lines.push_back({clean,line});
        }
        parse();
    }
    Program(const Program &) = delete;
    void check_alias(const string &name, int line) const {
        if (name.rfind("__nave_m",0) == 0) fail(line,"reserved module name " + name);
        size_t owner = modules.owners.at(line-1);
        if (modules.files[owner].imports.count(name)) fail(line,"binding conflicts with import alias " + name);
    }
    bool at(const string &s) const { return pos < lines.size() && lines[pos].text == s; }
    bool at_else() const { return at("else") || (pos < lines.size() && lines[pos].text.rfind("else ",0) == 0); }
    // True where a declaration or file ends, whether or not its end was written.
    bool at_boundary() const {
        if (pos >= lines.size()) return true;
        const string &text = lines[pos].text;
        return text.rfind("unit ",0) == 0 || text.rfind("record ",0) == 0 || text.rfind("test \"",0) == 0
            || (pos && modules.owners[lines[pos].number-1] != modules.owners[lines[pos-1].number-1]);
    }
    size_t indent(int line) const { return source[line-1].find_first_not_of(" \t"); }
    void close(int line) {
        if (!unclosed && indent(lines[pos].number) < indent(line)) unclosed = line;
        ++pos;
    }
    // Statements are single lines, so an open bracket is a mistake on this line.
    string complete(const string &text, int line) const {
        string open_brackets;
        for (size_t i=0; i<text.size(); ++i) {
            if (text[i] == '"') {
                for (++i; i < text.size() && text[i] != '"'; ++i) if (text[i] == '\\') ++i;
            } else if (text[i] == '(' || text[i] == '[') open_brackets += text[i] == '(' ? ')' : ']';
            else if (!open_brackets.empty() && text[i] == open_brackets.back()) open_brackets.pop_back();
        }
        if (!open_brackets.empty())
            fail(line,string("missing ") + open_brackets.back() + ", a statement must fit on one line");
        return text;
    }
    // Where a line has = or an operator such as +=, outside texts and brackets, or npos.
    static size_t assignment(const string &text) {
        int depth = 0;
        for (size_t i=0; i<text.size(); ++i) {
            if (text[i] == '"') for (++i; i < text.size() && text[i] != '"'; ++i) { if (text[i] == '\\') ++i; }
            else if (text[i] == '(' || text[i] == '[') ++depth;
            else if (text[i] == ')' || text[i] == ']') --depth;
            else if (text[i] == '=' && !depth) {
                if (i+1 < text.size() && (text[i+1] == '=' || text[i+1] == '>')) return string::npos;
                char before = i ? text[i-1] : ' ';
                if (before == '<' || before == '>' || before == '!') return string::npos;
                return string("+-*/%").find(before) != string::npos ? i-1 : i;
            }
        }
        return string::npos;
    }
    // x -= a + b as set x = x - (a + b).
    static string changed(const string &text, size_t at) {
        if (at == string::npos || at + 2 >= text.size()) return "";
        string target = trim(text.substr(0,at)), value = trim(text.substr(at+2));
        if (text[at] != '+' && value.find(' ') != string::npos) value = "(" + value + ")";
        return "set " + target + " = " + target + " " + text[at] + " " + value;
    }
    // Explain statements that other languages have and Nave does not.
    [[noreturn]] void unknown_statement(const Line &l) const {
        size_t length = 0;
        while (length < l.text.size() && ident_char(l.text[length])) ++length;
        string word = l.text.substr(0,length), rest = trim(l.text.substr(length)), hint;
        string first = rest.substr(0,2), fixed;
        string plain = l.text; // Without the signs that open or end a block or statement elsewhere.
        while (!plain.empty() && (plain.back() == ':' || plain.back() == '{' || plain.back() == ';')) plain = trim(plain.substr(0,plain.size()-1));
        const size_t change = assignment(l.text);
        if (l.text.rfind("//",0) == 0 || l.text.rfind("/*",0) == 0) { hint = "a comment starts with #"; if (l.text[1] == '/') fixed = "#" + l.text.substr(2); }
        else if (word == "append" && rest.find(' ') != string::npos && identifier(rest.substr(0,rest.find(' ')))) {
            hint = "append gives a new list";
            const string list = rest.substr(0,rest.find(' '));
            fixed = "set " + list + " = append(" + list + ", " + trim(rest.substr(list.size())) + ")";
        }
        else if (word == "const") { hint = "use let for a value that does not change"; fixed = "let " + rest; }
        else if ((word == "print" || word == "println") && rest[0] == '(') { hint = other_name("print"); fixed = "do io.WriteLine" + rest; }
        else if (!word.empty() && (first == "+=" || first == "-=" || first == "*=" || first == "/="))
            hint = "use " + (fixed = changed(l.text,change));
        else if (!word.empty() && (rest == "++" || rest == "--")) hint = "use " + (fixed = "set " + word + " = " + word + " " + rest[0] + " 1");
        else if (word == "loop" || word == "repeat" || word == "until" || word == "do") hint = "use while and a condition, or for over a list";
        else if (word == "break" || word == "continue") hint = "there is no " + word + ", use if, or return from a separate unit";
        else if (word == "elif" || word == "elseif" || word == "elsif") { hint = "use else if instead of " + word; fixed = "else if " + trim(plain.substr(word.size())); }
        else if (plain == "else") { hint = "write only else"; fixed = "else"; }
        else if (l.text == "}" || l.text == "};") { hint = "blocks close with end"; fixed = "end"; }
        else if (word == "return") { hint = "use => to return a value"; if (!rest.empty()) fixed = "=> " + rest; }
        else if (word == "fail") { hint = "use => fail to return a failure"; fixed = "=> " + l.text; }
        else if (word == "import") hint = "imports must precede declarations";
        else if (word == "uses") hint = "uses must come after the inputs and before out";
        else if (word == "from") hint = "a from line must be the only statement of a unit";
        else if (!word.empty() && rest[0] == '=' && rest.rfind("==",0) != 0)
        {
            hint = "use let for a new value or set to change a var";
            fixed = "set " + l.text;
        }
        else if (!word.empty() && (rest[0] == '.' || rest[0] == '[') && change != string::npos) {
            hint = rest[0] == '[' ? "an element cannot be changed, use put for a map, or build a new list with append" : "a field cannot be changed, copy the record with set " + word + " = RecordName(" + word + ", field: value)";
            fixed = l.text[change] == '=' ? "set " + l.text : changed(l.text,change);
        }
        else if (!word.empty() && (rest[0] == '(' || rest[0] == '.'))
        {
            hint = "the result of this expression is not used, start the line with let, set or =>";
            // A method that changes a list or map.
            static const std::map<string,string> changes = {{"append","append"},{"push","append"},{"add","append"},{"put","put"},{"set","put"},{"remove","remove"},{"delete","remove"}};
            auto method = changes.find(rest[0] == '.' ? leading_name(rest.substr(1)) : "");
            const size_t from = rest.find('(');
            fixed = method != changes.end() && from == method->first.size() + 1 ? "set " + word + " = " + method->second + "(" + word + ", " + plain.substr(plain.find('(')+1) : "do " + plain;
        }
        else hint = "expected let, var, set, do, for, if, or =>";
        fail(l.number,hint,fixed.empty() ? Fix{} : statement_fix(l.number,fixed));
    }
    // Report a mistake in a statement, so that the lines after it are still read.
    void checked(Stmt &s, const std::function<void()> &read) {
        try { read(); }
        catch (const SourceError &e) { report(e); s.broken = true; }
    }
    Fix operator_fix(int line) const {
        string text = trim(strip_comment(source[static_cast<size_t>(line)-1])), fixed;
        if (text.rfind("set ",0) == 0) { text = trim(text.substr(4)); fixed = changed(text,assignment(text)); }
        return fixed.empty() ? Fix{} : statement_fix(line,fixed);
    }
    // The name that let, var, set or for gives a value.
    string bound_name(const string &text, int line, const string &word) {
        size_t length = 0;
        while (length < text.size() && ident_char(text[length])) ++length;
        string name = text.substr(0,length), rest = trim(text.substr(length));
        if (rest.empty()) name_check(name,line);
        else if (name == "mut" && word == "let") fail(line,"use var for a value that changes",swapped(line,"let " + text,"var " + rest));
        else if (word == "for" && rest[0] == ',') fail(line,"for takes one name, use RangeInt from std/collections.nave for positions");
        else if (word != "set" && rest[0] == ':') fail(line,"types are inferred, so leave out " + rest,swapped(line,word + " " + text,word + " " + name));
        else if (word == "set" && rest[0] == '[') fail(line,"an element cannot be changed, use set " + name + " = put(" + name + ", key, value) for a map, or build a new list with append");
        else if (word == "set" && rest[0] == '.') {
            string field = trim(rest.substr(1));
            fail(line,"a field cannot be changed, copy the record instead: set " + name + " = " + (identifier(field) ? "RecordName(" + name + ", " + field + ": ...)" : "RecordName(" + name + ", field: ...)"));
        } else if (word == "set" && rest.size() == 1 && string("+-*/%").find(rest[0]) != string::npos)
            fail(line,"use set " + name + " = " + name + " " + rest + " ...",operator_fix(line));
        else name_check(text,line);
        return name;
    }
    // Lines that go on with a statement above are part of its mistake.
    void skip_rest(const string &text) {
        string last = text.size() > 3 ? text.substr(text.size()-4) : text;
        bool open = text.find_last_of("+-*/%,([") == text.size()-1 || last == " and" || (last.size() >= 3 && last.compare(last.size()-3,3," or") == 0);
        if (!open) try { complete(text,0); } catch (const SourceError &) { open = true; }
        static const std::set<string> starts = {"let","var","set","do","for","while","if","else","end","return"};
        while (open && !at_boundary() && lines[pos].text.rfind("=>",0) != 0 && !starts.count(leading_name(lines[pos].text))) ++pos;
    }
    static string leading_name(const string &text) {
        size_t length = 0;
        while (length < text.size() && ident_char(text[length])) ++length;
        return text.substr(0,length);
    }
    // Parse after an if line. An else-if chain nests in no and shares one end.
    Stmt conditional(const string &condition, int line) {
        Stmt s{"if","",condition,line,{},{}};
        checked(s,[&] { complete(condition,line); });
        s.yes = block();
        if (at("else")) {
            ++pos;
            s.no = block();
        } else if (at_else()) {
            Line l = lines[pos++];
            string rest = trim(l.text.substr(5));
            statements.insert(l.number);
            if (rest.rfind("if ",0) != 0) fail(l.number,"expected else or else if condition");
            s.no.push_back(conditional(trim(rest.substr(3)),l.number));
            return s;
        }
        if (at_else()) fail(lines[pos].number,"the if already has an else");
        if (!at("end")) fail(line,"this if has no end");
        close(line);
        return s;
    }
    vector<Stmt> block() {
        vector<Stmt> body;
        struct Level {
            int &depth;
            Level(int &count, int line) : depth(count) {
                if (depth >= 1000) fail(line,"blocks are nested too deeply, move some into another unit");
                ++depth;
            }
            ~Level() { --depth; }
        } level(nesting,lines[pos ? pos-1 : 0].number);
        while (!at_boundary() && !at("end") && !at_else()) {
            Line l = lines[pos++];
            statements.insert(l.number);
            if (l.text.rfind("if ",0) == 0) {
                body.push_back(conditional(trim(l.text.substr(3)),l.number));
            } else if (l.text.rfind("while ",0) == 0) {
                Stmt s{"while","",trim(l.text.substr(6)),l.number,{},{}};
                checked(s,[&] { complete(s.expr,l.number); });
                s.yes = block();
                if (!at("end")) fail(l.number,"this while has no end");
                close(l.number);
                body.push_back(std::move(s));
            } else if (l.text.rfind("for ",0) == 0) {
                auto sep = l.text.find(" in ",4);
                string header = trim(l.text.substr(4,sep == string::npos ? sep : sep-4));
                Stmt s{"for",leading_name(header),sep == string::npos ? "" : trim(l.text.substr(sep+4)),l.number,{},{}};
                checked(s,[&] {
                    if (sep == string::npos) fail(l.number,"expected for name in expression");
                    check_alias(bound_name(header,l.number,"for"),l.number);
                    complete(s.expr,l.number);
                });
                s.yes = block();
                if (!at("end")) fail(l.number,"this for has no end");
                close(l.number);
                body.push_back(std::move(s));
            } else if (l.text.rfind("let ",0) == 0 || l.text.rfind("var ",0) == 0 || l.text.rfind("set ",0) == 0) {
                auto eq = l.text.find('=', 4);
                string word = l.text.substr(0,3), header = trim(l.text.substr(4,eq == string::npos ? eq : eq-4));
                Stmt s{word,leading_name(header),eq == string::npos ? "" : trim(l.text.substr(eq+1)),l.number,{},{}};
                checked(s,[&] {
                    if (eq == string::npos) fail(l.number,"expected " + word + " name = expression");
                    string name = bound_name(header,l.number,word);
                    if (word != "set") check_alias(name,l.number);
                    complete(s.expr,l.number);
                });
                if (s.broken && word == "set") s.part = trim(header.substr(s.name.size()));
                skip_rest(l.text);
                body.push_back(std::move(s));
            } else if (open && !open->test.empty() && is_check(l)) {
                Stmt s{"check","",l.text,l.number,{},{}};
                checked(s,[&] { complete(s.expr,l.number); });
                body.push_back(std::move(s));
            } else if (l.text.rfind("=>",0) == 0 || l.text.rfind("do ",0) == 0) {
                bool returns = l.text[0] == '=';
                Stmt s{returns ? "return" : "do","",trim(l.text.substr(returns ? 2 : 3)),l.number,{},{}};
                checked(s,[&] { complete(s.expr,l.number); });
                skip_rest(l.text);
                body.push_back(std::move(s));
            } else {
                string word = leading_name(l.text), rest = trim(l.text.substr(word.size()));
                // A statement that may open a block leaves the lines after it unclear.
                static const std::set<string> blocks = {"elif","elseif","elsif","end","else"};
                if (l.text[0] == '}') unknown_statement(l);
                static const std::set<string> openers = {"loop","switch","match","unless","until","repeat","try","catch","with"};
                if (blocks.count(word)) unknown_statement(l);
                Stmt s{word == "return" ? "return" : "var","","",l.number,{},{}};
                if (rest[0] == '=' && rest.rfind("==",0) != 0) s.name = word;
                checked(s,[&] { unknown_statement(l); });
                if (openers.count(word) && rest.rfind("=",0) != 0 && rest.rfind("(",0) != 0) {
                    s.yes = block();
                    if (!at("end")) fail(l.number,"this " + word + " has no end");
                    close(l.number);
                }
                body.push_back(std::move(s));
            }
        }
        return body;
    }
    // In a test, a line that is no statement must be true.
    static bool is_check(const Line &l) {
        static const std::set<string> words = {"end","else","elif","elseif","elsif","return","print","println","const","break","continue","loop","switch","match","unless","until","repeat","try","catch","with","do","append"};
        if (l.text.rfind("=>",0) == 0) fail(l.number,"a test returns nothing, write a line that must be true, such as Total(2) == 10");
        const string word = leading_name(l.text);
        const char first = l.text[0];
        return !words.count(word) && assignment(l.text) == string::npos && (!word.empty() || first == '(' || first == '[' || first == '"' || first == '-' || (first >= '0' && first <= '9')) && l.text.back() != '{';
    }
    void parse_test(const Line &l) {
        const string name = "__nave_test_" + std::to_string(l.number);
        Unit &u = units[name];
        u.name = name;
        u.test = trim(l.text.substr(5));
        u.line = u.end = u.out_line = l.number;
        u.output = "Text";
        u.uses = capabilities;
        order.push_back(name);
        open = &u;
        modules.display_names[name] = "test " + u.test;
        if (u.test.size() < 3 || u.test.find('"',1) != u.test.size()-1) fail(l.number,"expected test \"name\"");
        unclosed = 0;
        u.body = block();
        if (!at("end")) {
            if (at_else()) fail(lines[pos].number,"else without a matching if");
            if (unclosed) fail(unclosed,"this block seems to have no end, so test " + u.test + " is not closed");
            fail(u.line,"test " + u.test + " has no end");
        }
        u.end = lines[pos++].number;
        if (u.body.empty()) fail(u.line,"test " + u.test + " has no line that must be true");
        u.body.push_back({"return","","\"__nave_test ok\"",u.end,{},{}});
    }
    bool known_type(const string &t) const {
        if (primitive(t) || records.count(t)) return true;
        if (map_type(t)) return (key_type(t) == "Int" || key_type(t) == "Text") && known_type(value_type(t));
        return list_type(t) && known_type(element_type(t));
    }
    // A record can hold a list of its own type, which may be empty, but not itself.
    bool check_finite(Record &r, std::map<string,int> &visited) {
        int &state = visited[r.name];
        if (state == 2) return !r.broken;
        if (state == 1) {
            report(r.line,readable(r.line,"record " + r.name + " cannot contain itself, use a field of type List[" + r.name + "]"));
            r.broken = true;
            return false;
        }
        state = 1;
        for (const auto &field : r.fields) {
            auto inner = records.find(field.second);
            if (inner != records.end() && !check_finite(inner->second,visited)) r.broken = true;
        }
        state = 2;
        return !r.broken;
    }
    void require_type(const string &t, int line) {
        if (std::count(t.begin(),t.end(),'[') > 50) fail(line,"this type is nested too deeply");
        if (!known_type(t)) {
            string name = t;
            while (list_type(name) || map_type(name)) {
                if (map_type(name) && key_type(name) != "Int" && key_type(name) != "Text" && known_type(value_type(name)))
                    fail(line,"the keys of a map are Int or Text, not " + key_type(name));
                name = list_type(name) ? element_type(name) : value_type(name);
            }
            string hint = name == "int" ? "use Int" : name == "float" ? "use Decimal" : name == "str" ? "use Text" : other_name(name);
            Fix fix;
            if (!name.empty() && (name.back() == ',' || name.back() == ';')) {
                hint = string("leave out the ") + (name.back() == ',' ? "comma" : "semicolon");
                fix = swapped(line,name,name.substr(0,name.size()-1));
            } else if (hint.rfind("use ",0) == 0 && identifier(hint.substr(4))) fix = swapped(line,name,hint.substr(4));
            else if (const string other = translated_type(t); other != t) { hint = "use " + other; fix = swapped(line,t,other); }
            else if (identifier(name)) {
                vector<string> names = {"Int","Decimal","Bool","Text"};
                for (const auto &symbol : modules.files[modules.owners.at(static_cast<size_t>(line)-1)].symbols) if (records.count(symbol.second)) names.push_back(symbol.first);
                string near = closest(name,names);
                if (!near.empty()) { hint = "use " + near; fix = swapped(line,name,near,false); }
            }
            if (!name.empty() && name.back() == '?') hint = "use a record with present and value, such as core.MaybeInt";
            fail(line,with_hint("unknown type " + t,hint),fix);
        }
        used_types.insert(t);
    }
    void parse_record(const Line &l) {
        string name = trim(l.text.substr(7));
        name_check(name,l.number);
        if (records.count(name) || units.count(name)) fail(l.number,"duplicate name " + name);
        Record &r = records[name];
        r.name = name; r.line = r.end = l.number;
        std::set<string> fields;
        while (!at_boundary() && !at("end")) {
            Line f = lines[pos++];
            r.end = f.number;
            auto colon = f.text.find(':');
            if (colon == string::npos) fail(f.number,"expected field: Type");
            string field = trim(f.text.substr(0,colon)), type = trim(f.text.substr(colon+1));
            name_check(field,f.number);
            if (!fields.insert(field).second) fail(f.number,"duplicate field " + field);
            r.fields.emplace_back(field,type);
        }
        if (!at("end")) fail(l.number,"record " + name + " has no end");
        r.end = lines[pos++].number;
        if (r.fields.empty()) fail(l.number,"record needs at least one field");
    }
    void parse_unit(const Line &l) {
        string name = trim(l.text.substr(5));
        name_check(name,l.number);
        if (units.count(name) || records.count(name)) fail(l.number,"duplicate name " + name);
        Unit &u = units[name];
        u.name = name; u.line = u.end = l.number;
        order.push_back(name);
        open = &u;
        u.broken = true;
        std::set<string> params;
        while (!at_boundary()) {
            const string &text = lines[pos].text;
            auto colon = text.find(':');
            if (colon == string::npos || text.rfind("=>",0) == 0 || text.find('(') < colon) break;
            Line p = lines[pos++];
            string n = trim(p.text.substr(0,colon)), t = trim(p.text.substr(colon+1));
            name_check(n,p.number);
            check_alias(n,p.number);
            if (!params.insert(n).second) fail(p.number,"duplicate input " + n);
            u.inputs.emplace_back(n,t);
        }
        bool pure = false;
        if (!at_boundary() && lines[pos].text.rfind("uses ",0) == 0) pure = parse_uses(u,lines[pos++]);
        if (at_boundary() || lines[pos].text.rfind("out ",0) != 0)
            fail(u.line,"unit " + name + " needs an out line with its output type after its inputs");
        u.output = trim(lines[pos].text.substr(4));
        u.out_line = lines[pos].number;
        u.broken = has_problem(u.line,lines[pos].number);
        ++pos;
        unclosed = 0;
        if (!at_boundary() && lines[pos].text.rfind("from ",0) == 0) {
            u.external = true;
            Line from = lines[pos++];
            if (!u.uses_line) fail(from.number,"an external unit must state its effects, add a uses line or uses nothing");
            parse_external(u,from);
        } else if (pure) fail(u.uses_line,"uses nothing is only for external units, leave it out",{u.uses_line,{}});
        else u.body = block();
        if (!at("end")) {
            if (at_else()) fail(lines[pos].number,"else without a matching if");
            if (unclosed) fail(unclosed,"this block seems to have no end, so unit " + name + " is not closed");
            fail(u.line,"unit " + name + " has no end");
        }
        u.end = lines[pos++].number;
    }
    // Returns true for uses nothing.
    bool parse_uses(Unit &u, const Line &l) {
        u.uses_line = l.number;
        std::set<string> names;
        string rest = l.text.substr(5);
        for (size_t start=0; start <= rest.size();) {
            size_t comma = std::min(rest.find(',',start),rest.size());
            string name = trim(rest.substr(start,comma-start));
            if (name != "nothing" && std::find(capabilities.begin(),capabilities.end(),name) == capabilities.end())
                fail(l.number,"unknown capability " + name + ", expected console, files, network, clock or native");
            if (!names.insert(name).second) fail(l.number,"capability " + name + " is given twice");
            start = comma + 1;
        }
        if (names.count("nothing") && names.size() > 1) fail(l.number,"uses nothing cannot name a capability");
        for (const auto &name : capabilities) if (names.count(name)) u.uses.push_back(name);
        return names.count("nothing");
    }
    // from "nave" call OPERATION, or from "LIBRARY" call KIND SYMBOL.
    void parse_external(Unit &u, const Line &l) {
        const string expected = "expected from \"library\" call KIND symbol";
        string rest = trim(l.text.substr(5));
        size_t quote = rest.find('"',1);
        if (rest.empty() || rest[0] != '"' || quote == string::npos) fail(l.number,expected);
        u.code.library = rest.substr(1,quote-1);
        std::istringstream words(rest.substr(quote+1));
        string call, first, second, extra;
        words >> call >> first >> second >> extra;
        if (call != "call" || first.empty() || !extra.empty()) fail(l.number,expected);
        if (u.code.library == "nave") {
            if (!second.empty()) fail(l.number,"expected from \"nave\" call operation");
            auto it = std::find_if(operations.begin(),operations.end(),[&](const Operation &o) { return o.name == first; });
            if (it == operations.end()) fail(l.number,"unknown runtime operation " + first);
            // A record called Node has the name of its module before it, and its fields are checked later.
            auto fits = [](const string &given, const string &wanted) {
                return given == wanted || (wanted == "List[Node]" && list_type(given) && given.size() > 9 && given.compare(given.size()-5,5,"Node]") == 0);
            };
            bool same = fits(u.output,it->output) && u.inputs.size() == it->inputs.size();
            for (size_t i=0; same && i<u.inputs.size(); ++i) same = fits(u.inputs[i].second,it->inputs[i]);
            string types;
            for (const auto &type : it->inputs) types += (types.empty() ? "" : ", ") + type;
            if (!same) fail(l.number,first + " has inputs (" + types + ") and out " + it->output);
            if ((it->capability == "nothing") != u.uses.empty() || (!u.uses.empty() && u.uses != vector<string>{it->capability}))
                fail(u.uses_line,first + " needs uses " + it->capability);
            u.code.symbol = first;
            return;
        }
        u.code.kind = first;
        u.code.symbol = second;
        if (u.code.library.empty() || u.code.library.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._+-") != string::npos)
            fail(l.number,"expected a library file name such as libm.so.6");
        if (!identifier(second)) fail(l.number,expected);
        static const std::map<string,std::set<string>> kinds = {
            {"int",{"Int","Bool"}},{"unsigned",{"Int"}},{"long",{"Int"}},{"double",{"Decimal"}},{"text",{"Text"}},{"void",{"Bool"}}};
        auto kind = kinds.find(first);
        if (kind == kinds.end()) fail(l.number,"unknown result kind " + first + ", expected int, unsigned, long, double, text or void");
        if (!kind->second.count(u.output)) fail(l.number,"kind " + first + " cannot give " + u.output);
        size_t decimals = 0;
        for (const auto &input : u.inputs) {
            if (!primitive(input.second)) fail(l.number,"external unit inputs must be Int, Decimal, Bool or Text");
            decimals += input.second == "Decimal";
        }
        if (decimals > 8 || u.inputs.size() - decimals > 6)
            fail(l.number,"external units can have at most 8 Decimal and 6 other inputs");
    }
    void parse() {
        string last;
        while (pos < lines.size()) {
            size_t start = pos;
            Line l = lines[pos++];
            const bool test = l.text.rfind("test \"",0) == 0;
            bool unit = test || l.text.rfind("unit ",0) == 0;
            open = nullptr;
            try {
                if (test) parse_test(l);
                else if (unit) parse_unit(l);
                else if (l.text.rfind("record ",0) == 0) parse_record(l);
                else {
                    string word = l.text.substr(0,l.text.find(' '));
                    static const std::set<string> units_elsewhere = {"func","fn","def","function","fun","sub","proc"}, records_elsewhere = {"struct","class","type","data"};
                    if (units_elsewhere.count(word)) fail(l.number,"expected unit or record Name, use unit instead of " + word,l.text.find('(') == string::npos ? swapped(l.number,word + " ","unit ") : signature_fix(l.number));
                    if (records_elsewhere.count(word)) fail(l.number,"expected unit or record Name, use record instead of " + word,l.text.find_first_of("({=") == string::npos ? statement_fix(l.number,"record " + trim(l.text.substr(word.size(),l.text.find(':')-word.size()))) : Fix{});
                    fail(l.number,last.empty() ? "expected unit or record Name"
                                               : "expected unit or record Name, check for an extra end above");
                }
                if (unit) last = open->name;
                else last.clear();
            } catch (const SourceError &e) {
                // Continue at the next declaration. The lines up to there belong
                // to the unit with the mistake.
                report(e);
                while (!at_boundary()) ++pos;
                int end = lines[pos-1].number;
                if (!unit && !last.empty() && modules.owners[units.at(last).line-1] == modules.owners[end-1]
                    && lines[start].text.rfind("record ",0) != 0) open = &units.at(last);
                if (open) {
                    open->end = end;
                    open->cut = true;
                    last = open->name;
                } else last.clear();
            }
        }
        if (parsed) parsed(*this);
        if (order.empty()) {
            if (!problems.empty()) fail_with_problems();
            fail(1,"expected at least one unit");
        }
        auto require = [&](const string &type, int line, bool &broken) {
            try { require_type(type,line); }
            catch (const SourceError &e) {
                if (!has_problem(line,line)) report(e);
                broken = true;
            }
        };
        for (auto &pair : records) {
            Record &r = pair.second;
            r.broken = has_problem(r.line,r.end);
            for (const auto &field : r.fields)
                if (!r.broken) require(field.second,declared_at(r.line,field.first),r.broken);
        }
        std::map<string,int> visited; // 1 while the fields of a record are followed, then 2.
        for (auto &pair : records) check_finite(pair.second,visited);
        for (auto &pair : units) {
            Unit &u = pair.second;
            // A single capital letter that is no record stands for any type.
            for (const auto &input : u.inputs)
                for (const auto &mention : type_names(input.second))
                    if (mention.size() == 1 && mention[0] >= 'A' && mention[0] <= 'Z' && !records.count(mention)) u.variables.insert(mention);
            std::map<string,string> sample;
            for (const auto &name : u.variables) sample[name] = "Int";
            if (u.external && !u.variables.empty() && !u.broken) {
                report(u.line,"an external unit needs exact types, not " + *u.variables.begin());
                u.broken = true;
            }
            for (const auto &input : u.inputs)
                if (!u.broken) require(with_types(input.second,sample),declared_at(u.line,input.first),u.broken);
            if (!u.broken) require(with_types(u.output,sample),u.out_line,u.broken);
        }
    }
    // The module that declares a record, to find the units that convert it.
    const Module *home(const string &record) const {
        auto it = records.find(record);
        return it == records.end() ? nullptr : &modules.files[modules.owners.at(it->second.line-1)];
    }
    // The exported unit of a module with these input types, or nullptr.
    const Unit *exported(const Module *module, const string &name, const vector<string> &inputs) const {
        if (!module || !module->exports.count(name)) return nullptr;
        auto it = units.find(module->symbols.at(name));
        if (it == units.end() || it->second.broken || !it->second.uses.empty() || it->second.inputs.size() != inputs.size()) return nullptr;
        for (size_t i=0; i<inputs.size(); ++i) if (it->second.inputs[i].second != inputs[i]) return nullptr;
        return &it->second;
    }
    // Rows are records whose module exports IntOf(row, column) and its like.
    bool reads_rows(const string &type) const { return exported(home(type),"IntOf",{type,"Text"}) != nullptr; }
    // A copy of a generic unit for these types.
    string with(const string &name, const std::map<string,string> &types, int line) {
        string copy = "__nave_m_with_" + name;
        for (const auto &type : types) copy += "__" + mangle(type.second);
        if (units.count(copy)) return copy;
        for (const auto &type : types)
            if (std::count(type.second.begin(),type.second.end(),'[') > 12) fail(line,name + " calls itself with an ever larger type for " + type.first);
        Unit u = units.at(name);
        u.name = copy;
        u.original = name;
        u.types = types;
        u.called_line = line;
        u.variables.clear();
        for (auto &input : u.inputs) input.second = with_types(input.second,types);
        u.output = with_types(u.output,types);
        u.generated = true;
        for (const auto &input : u.inputs) used_types.insert(input.second);
        used_types.insert(u.output);
        units[copy] = std::move(u);
        order.push_back(copy);
        return copy;
    }
    string generate(const string &name, vector<std::pair<string,string>> inputs, const string &output, vector<Stmt> body, int line) {
        Unit &u = units[name];
        u.name = name; u.output = output; u.inputs = std::move(inputs); u.body = std::move(body);
        u.line = u.end = line;
        u.generated = true;
        order.push_back(name);
        return name;
    }
    string generate_operation(const string &name, const string &operation, const string &output, int line,
                              vector<std::pair<string,string>> inputs = {{"text","Text"}}) {
        generate(name,std::move(inputs),output,{},line);
        units.at(name).external = true;
        units.at(name).code = {"nave","",operation};
        return name;
    }
    static bool is_maybe(const Record &r) {
        return r.fields.size() == 2 && r.fields[0] == std::make_pair(string("present"),string("Bool")) && r.fields[1].first == "value";
    }
    // The unit that turns a value into a record, such as OfInt for a database value.
    string maker(const string &record, const string &given, int line) {
        const Module *module = home(record);
        if (primitive(given)) {
            const Unit *u = exported(module,"Of" + given,{given});
            return u && u->output == record ? u->name : "";
        }
        auto it = records.find(given);
        if (it == records.end() || !is_maybe(it->second) || !primitive(it->second.fields[1].second)) return "";
        const Unit *none = exported(module,"Null",{});
        string inner = maker(record,it->second.fields[1].second,line), name = "__nave_m_of_" + record + "_" + given;
        if (!none || none->output != record || inner.empty() || units.count(name)) return units.count(name) ? name : "";
        return generate(name,{{"given",given}},record,
            {{"if","","given.present",line,{{"return","",inner + "(given.value)",line,{},{}}},{}},{"return","",none->name + "()",line,{},{}}},line);
    }
    string stopper(int line) {
        const string name = "__nave_m_stop";
        return units.count(name) ? name : generate_operation(name,"stop","Bool",line);
    }
    // Reads one column or stops the program. An empty result means that no column holds the type.
    string column_reader(const string &type, const string &row, int line) {
        const string name = "__nave_m_column_" + type + "_" + row;
        if (units.count(name)) return name;
        const Module *module = home(row);
        auto it = records.find(type);
        if (it != records.end() && is_maybe(it->second)) {
            const Unit *null = exported(module,"IsNull",{row,"Text"});
            string inner = column_reader(it->second.fields[1].second,row,line);
            if (!null || inner.empty()) return "";
            return generate(name,{{"row",row},{"column","Text"},{"place","Text"}},type,
                {{"if","",null->name + "(row, column)",line,{{"return","",empty_value(type,*this),line,{},{}}},{}},
                 {"return","",type + "(true, " + inner + "(row, column, place))",line,{},{}}},line);
        }
        const Unit *reader = primitive(type) ? exported(module,type + "Of",{row,"Text"}) : nullptr;
        if (!reader) return "";
        return generate(name,{{"row",row},{"column","Text"},{"place","Text"}},type,
            {{"let","found",reader->name + "(row, column)",line,{},{}},
             {"if","","not found.ok",line,{{"let","stopped",stopper(line) + "(place + \": column \" + found.error)",line,{},{}}},{}},
             {"return","","found.value",line,{},{}}},line);
    }
    // A unit that makes a record from a row. Its inputs are the row, the place for messages and the named fields.
    string row_reader(const string &type, const string &row, const vector<string> &named, int line) {
        string name = "__nave_m_row_" + type + "_" + row, values;
        for (const auto &field : named) name += "__" + field;
        vector<std::pair<string,string>> inputs{{"__nave_row",row},{"__nave_place","Text"}};
        const auto &fields = records.at(type).fields;
        for (const auto &field : named)
            for (const auto &item : fields) if (item.first == field) inputs.push_back(item);
        for (const auto &field : fields) {
            values += (values.empty() ? "" : ", ") + field.first + ": ";
            if (std::find(named.begin(),named.end(),field.first) != named.end()) { values += field.first; continue; }
            string reader = column_reader(field.second,row,line);
            if (reader.empty()) fail(line,"no column can hold " + field.second + ", so name the field: " + type + "(row, " + field.first + ": ...)");
            values += reader + "(__nave_row, \"" + field.first + "\", __nave_place)";
        }
        if (units.count(name)) return name;
        return generate(name,inputs,type,{{"return","",type + "(" + values + ")",line,{},{}}},line);
    }
    string rows_reader(const string &type, const string &row, int line) {
        const string name = "__nave_m_rows_" + mangle(type) + "_" + row;
        if (units.count(name)) return name;
        string one;
        vector<Stmt> loop;
        if (records.count(type) && !is_maybe(records.at(type))) one = row_reader(type,row,{},line) + "(row, place)";
        else {
            string reader = column_reader(type,row,line);
            if (reader.empty()) fail(line,"no column can hold " + type);
            loop.push_back({"if","","size(row.columns) != 1",line,{{"let","stopped",stopper(line)
                + "(place + \": the rows need one column, not \" + toText(size(row.columns)))",line,{},{}}},{}});
            one = reader + "(row, row.columns[0], place)";
        }
        loop.push_back({"set","made","append(made, " + one + ")",line,{},{}});
        return generate(name,{{"rows","List[" + row + "]"},{"place","Text"}},"List[" + type + "]",
            {{"var","made","List[" + type + "]()",line,{},{}},{"for","row","rows",line,loop,{}},{"return","","made",line,{},{}}},line);
    }
    // A unit that writes a value of the type as JSON.
    string json_writer(const string &type, int line) {
        const string name = "__nave_m_json_" + mangle(type);
        if (units.count(name)) return name;
        if (type == "Text") return generate_operation(name,"quote_json","Text",line);
        // JSON has no infinity and no NaN, which become null.
        if (type == "Decimal") return generate_operation(name,"json_decimal","Text",line,{{"value","Decimal"}});
        vector<Stmt> body;
        auto give = [&](const string &value) { return Stmt{"return","",value,line,{},{}}; };
        if (type == "List[Int]") {
            const string numbers = "__nave_m_join_int";
            if (!units.count(numbers)) generate_operation(numbers,"join_int","Text",line,{{"values",type},{"separator","Text"}});
            body = {give("\"[\" + " + numbers + "(value, \",\") + \"]\"")};
        } else if (list_type(type)) {
            body = {{"var","parts","List[Text]()",line,{},{}},
                    {"for","item","value",line,{{"set","parts","append(parts, toJson(item))",line,{},{}}},{}},
                    give("\"[\" + joinText(parts, \",\") + \"]\"")};
        } else if (map_type(type)) {
            // JSON has Text keys only.
            string key = key_type(type) == "Text" ? "key" : "toText(key)";
            body = {{"var","parts","List[Text]()",line,{},{}},
                    {"for","key","keys(value)",line,{{"set","parts","append(parts, toJson(" + key + ") + \":\" + toJson(value[key]))",line,{},{}}},{}},
                    give("\"{\" + joinText(parts, \",\") + \"}\"")};
        } else {
            const Record &r = records.at(type);
            if (r.fields.size() == 1 && r.fields[0] == std::make_pair(string("json"),string("Text"))) body = {give("value.json")};
            else if (is_maybe(r)) body = {{"if","","value.present",line,{give("toJson(value.value)")},{}},give("\"null\"")};
            else {
                string parts;
                for (const auto &field : r.fields)
                    parts += string(parts.empty() ? "\"{" : " + \",") + "\\\"" + field.first + "\\\":\" + toJson(value." + field.first + ")";
                body = {give(parts + " + \"}\"")};
            }
        }
        return generate(name,{{"value",type}},"Text",body,line);
    }
    // The line of an input or field, which starts with its name.
    int declared_at(int line, const string &name) const {
        for (size_t n = line; n < source.size(); ++n) {
            string text = trim(strip_comment(source[n]));
            auto colon = text.find(':');
            if (colon != string::npos && trim(text.substr(0,colon)) == name) return static_cast<int>(n+1);
            if (text == "end" || text.rfind("out ",0) == 0) break;
        }
        return line;
    }
};
void track_type(Unit &u, const string &t, const Program &p) {
    if (list_type(t)) track_type(u,element_type(t),p);
    else if (map_type(t)) track_type(u,value_type(t),p);
    else if (p.records.count(t)) u.type_deps.insert(t);
}
struct Op { string kind, arg; size_t count = 0; };
struct Value {
    string type, code;
    vector<Op> ir = {};
    bool again = false;          // A call of the unit itself, with these inputs.
    vector<string> inputs = {};
    bool counts = false;         // A call of an operation that lists the numbers from one input to the next.
    bool literal = false;        // A list written as [a, b], with these items.
    vector<Value> items = {};
    vector<std::pair<char,string>> parts = {}; // Of a Text that is joined from values, with their kinds in heap.hpp.
};
// C code for a Text joined in one step, without texts for its parts.
string joined_code(const vector<std::pair<char,string>> &parts) {
    string code;
    for (const auto &part : parts) {
        string value = part.first == '1' ? part.second : (part.first > '2' ? "n_bits(" : "(long long)(uintptr_t)(") + part.second + ")";
        code += (code.empty() ? "{" : ", {") + string(1,part.first) + ", " + value + "}";
    }
    return "n_concat_parts(&n_runtime, (n_part[]){" + code + "}, " + std::to_string(parts.size()) + ")";
}
vector<std::pair<char,string>> joined(const Value &a, const Value &b) {
    vector<std::pair<char,string>> parts;
    for (const Value *v : {&a,&b}) {
        if (v->parts.empty()) parts.emplace_back('0',v->code);
        else parts.insert(parts.end(),v->parts.begin(),v->parts.end());
    }
    return parts;
}
// The kind of part that an operation makes from its input, or 0.
char part_kind(const External &code) {
    if (!code.kind.empty()) return 0;
    return code.symbol == "quote_json" ? '2' : code.symbol == "json_decimal" ? '4' : 0;
}
// The types of list literals that only get a type where one is expected.
const string empty_list = "an empty list";
bool untyped(const string &type) { return type == empty_list || type.rfind("a list of ",0) == 0; }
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
string counted(size_t count, const string &noun) {
    return std::to_string(count) + " " + noun + (count == 1 ? "" : "s");
}
string signature(const vector<std::pair<string,string>> &items) {
    string text = "(";
    for (size_t i=0; i<items.size(); ++i) text += (i ? ", " : "") + items[i].first + ": " + items[i].second;
    return text + ")";
}
string uses_text(const Unit &u) {
    string text;
    for (const auto &name : u.uses) text += (text.empty() ? "uses " : ", ") + name;
    return text.empty() ? "" : text + " ";
}
// The value of a type that holds nothing, as an expression.
string empty_value(const string &type, const Program &p) {
    if (type == "Text") return "\"\"";
    if (type == "Bool") return "false";
    if (primitive(type)) return "0";
    if (list_type(type) || map_type(type)) return type + "()";
    string values;
    for (const auto &field : p.records.at(type).fields)
        values += (values.empty() ? "" : ", ") + empty_value(field.second,p);
    return type + "(" + values + ")";
}
bool has_field(const Program &p, const string &type, const string &name, const string &wanted) {
    auto record = p.records.find(type);
    if (record == p.records.end()) return false;
    for (const auto &field : record->second.fields)
        if (field.first == name && (wanted.empty() || field.second == wanted)) return true;
    return false;
}
// What nave syntax prints, see syntax.hpp. The operations of each expression by its line and text, in the
// order in which they happen, and the parts that a statement with try or a comparison in a test was split into.
struct Trace {
    bool on = false;
    std::map<std::pair<int,string>,string> steps;
    std::map<std::pair<int,string>,vector<string>> parts;
};
Trace trace;
struct Token { string text; size_t at; }; // at is its place in the expression.
// What an empty list or map is written as where it has no type: [] or {}, or an empty text.
string untyped_value(const string &expr) {
    static const std::map<string,string> forms = {{"[]","[]"},{"List()","[]"},{"list()","[]"},{"new List()","[]"},{"{}","{}"},{"Map()","{}"},{"dict()","{}"},{"new Map()","{}"}};
    auto form = forms.find(expr);
    return form == forms.end() ? "" : form->second;
}
// Propose the type of an empty list or map from the first value that is added.
void settle(Unit &u, const string &name, const string &form, const string &type) {
    auto known = u.untyped.find(name);
    if (known == u.untyped.end() || !has_problem(known->second,known->second) || fixes.count(known->second) || type.find("list") != string::npos) return;
    const string code = trim(strip_comment(read_lines[static_cast<size_t>(known->second)-1]));
    const string value = trim(code.substr(std::min(code.size(),code.find('=')+1)));
    if (untyped_value(value) != form) return;
    const Fix fix = swapped(known->second,value,(form == "[]" ? "List[" : "Map[") + type + "]()");
    if (fix.line) fixes[known->second] = fix;
}
// The tokens from first up to last, without last.
struct Span { size_t first = 0, last = 0; };
struct Expression {
    string text;
    vector<Token> tokens;
    size_t pos = 0;
    int line;
    const Env &env;
    Unit &unit;
    Program &program;
    int effects = 0; // Calls to units that use a capability.
    int depth = 0;   // Of the brackets and unary operators around the current value.
    string steps;    // For trace.

    Expression(const string &s, int l, const Env &e, Unit &u, Program &p)
        : text(s), line(l), env(e), unit(u), program(p) {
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
            } else if (string("+-*/%(),:<>=![].").find(c) != string::npos) {
                if (i < s.size() && s[i] == '=' && string("<>!=").find(c) != string::npos) ++i;
            } else {
                static const std::map<char,string> hints = {{'&',"use and"},{'|',"use or"},{'\'',"a Text needs double quotes"},
                    {'`',"a Text needs double quotes"},{';',"a statement ends with its line"},{'{',"create a record with Name(field: value) or a map with Map[Text, Int](\"a\": 1)"},
                    {'}',"blocks close with end"},{'?',"use an if block"},{'$',"join texts with +"},{'^',"use PowInt from std/math.nave for powers"}};
                auto hint = hints.find(c);
                fail(line,with_hint(static_cast<unsigned char>(c) < 128 ? string("unexpected character ") + c : "unexpected character outside a Text",hint == hints.end() ? "" : hint->second),character_fix(start));
            }
            tokens.push_back({s.substr(start,i-start),start});
        }
        tokens.push_back({"",s.size()});
    }
    // Other languages write some operators and texts with other characters.
    Fix character_fix(size_t at) const {
        string now = text;
        const char c = text[at];
        if ((c == '&' || c == '|') && at+1 < text.size() && text[at+1] == c) {
            const string left = trim(text.substr(0,at)), right = trim(text.substr(at+2));
            now = left + (c == '&' ? " and " : " or ") + right;
        } else if (c == ';' && at+1 == text.size()) now = text.substr(0,at);
        else if (c == '\'' || c == '`') {
            size_t end = text.find(c,at+1);
            if (end == string::npos || text.substr(at,end-at).find('"') != string::npos) return {};
            now = text.substr(0,at) + '"' + text.substr(at+1,end-at-1) + '"' + text.substr(end+1);
        } else if (c == '{' && at+1 == text.size()) now = trim(text.substr(0,at));
        else if (c == '{' && text.back() == '}') {
            // The first entry shows the types of a map.
            const string entries = text.substr(at+1,text.size()-at-2);
            int depth = 0;
            size_t colon = string::npos, comma = entries.size();
            for (size_t i=0; i<entries.size() && comma == entries.size(); ++i) {
                if (entries[i] == '"') for (++i; i < entries.size() && entries[i] != '"'; ++i) { if (entries[i] == '\\') ++i; }
                else if (entries[i] == '(' || entries[i] == '[') ++depth;
                else if (entries[i] == ')' || entries[i] == ']') --depth;
                else if (entries[i] == ':' && !depth && colon == string::npos) colon = i;
                else if (entries[i] == ',' && !depth) comma = i;
            }
            if (colon == string::npos || colon > comma) return {};
            try {
                const string key = Expression(trim(entries.substr(0,colon)),line,env,unit,program).evaluate().type;
                const string value = Expression(trim(entries.substr(colon+1,comma-colon-1)),line,env,unit,program).evaluate().type;
                now = text.substr(0,at) + "Map[" + key + ", " + value + "](" + entries + ")";
            } catch (const SourceError &) { return {}; }
        }
        return now == text ? Fix{} : swapped(line,text,now);
    }
    string written(const Span &span) const {
        return span.last <= span.first ? "" : trim(text.substr(tokens[span.first].at,tokens[span.last-1].at + tokens[span.last-1].text.size() - tokens[span.first].at));
    }
    Fix replaced(vector<std::pair<Span,string>> parts, bool sure = true) const {
        std::sort(parts.begin(),parts.end(),[](const auto &a, const auto &b) { return a.first.first > b.first.first; });
        string now = text;
        for (const auto &part : parts) {
            const size_t at = tokens[part.first.first].at;
            const size_t end = part.first.last > part.first.first ? tokens[part.first.last-1].at + tokens[part.first.last-1].text.size() : at;
            now = now.substr(0,at) + part.second + now.substr(end);
        }
        return swapped(line,text,now,sure);
    }
    // Turn a value into a Text where one is needed.
    Fix as_text(const Span &span, const string &given, const string &wanted) const {
        if (wanted != "Text" || (given != "Int" && given != "Decimal" && given != "Bool")) return {};
        return replaced({{span,"toText(" + written(span) + ")"}});
    }
    const Module &module() const { return program.modules.files[program.modules.owners.at(static_cast<size_t>(line)-1)]; }
    // A unit of the library by the name this file gives its module. A missing
    // import is the next mistake on the corrected line.
    string library(const string &file, const string &name) const {
        for (const auto &import : module().imports) {
            const Module &target = program.modules.files[import.second];
            if (target.path.filename() == file + ".nave" && target.exports.count(name)) return import.first + "." + name;
        }
        return program.modules.free_alias(program.modules.owners.at(static_cast<size_t>(line)-1),file) + "." + name;
    }
    // The module of the library that has an exported unit, or an empty text.
    static string library_home(const string &name) {
        static const vector<string> files = {"collections","core","math","text","io","fs","json","time","url","http","encoding","exact","net","sqlite","crypto","accounts"};
        string found;
        for (const auto &file : files) {
            std::ifstream input(library_dir / (file + ".nave"));
            for (string row; std::getline(input,row);) if (row == "export unit " + name) {
                if (!found.empty()) return "";
                found = file;
            }
        }
        return found;
    }
    // What a call of an unknown unit probably means. Its name is the token at.
    Fix call_fix(size_t at, string &hint) const {
        const string &name = tokens[at].text;
        static const std::map<string,string> builtins = {{"len","size"},{"length","size"},{"count","size"},{"str","toText"},{"String","toText"},
            {"string","toText"},{"toString","toText"},{"push","append"},{"split","splitText"},{"join","joinText"},{"int","toInt"}};
        static const std::map<string,std::pair<string,string>> units = {{"abs",{"math","AbsInt"}},{"trim",{"text","Trim"}},{"strip",{"text","Trim"}},
            {"replace",{"text","Replace"}},{"startsWith",{"text","StartsWith"}},{"endsWith",{"text","EndsWith"}},{"contains",{"text","Contains"}},
            {"indexOf",{"text","IndexOf"}},{"sorted",{"collections","SortInt"}},{"unique",{"collections","Distinct"}},{"reverse",{"collections","Reverse"}},{"reversed",{"collections","Reverse"}},{"sum",{"collections","SumInt"}},{"parseInt",{"text","ParseInt"}},
            {"min",{"math","MinInt"}},{"max",{"math","MaxInt"}},{"sqrt",{"math","Sqrt"}},{"floor",{"math","Floor"}},{"ceil",{"math","Ceil"}},{"round",{"math","Round"}}};
        auto builtin = builtins.find(name);
        if (builtin != builtins.end()) return replaced({{{at,at+1},builtin->second}});
        static const std::set<string> conversions = {"toReal","toDecimal","toFloat","Decimal","double","float64"};
        if (conversions.count(name)) {
            // Without the factor, / between two Ints would drop the places.
            hint = "multiply an Int by 1.0 for a Decimal";
            size_t depth = 1, i = at+2;
            for (; i < tokens.size() && depth; ++i) depth += (tokens[i].text == "(" || tokens[i].text == "[") - (tokens[i].text == ")" || tokens[i].text == "]");
            if (depth || i < at+4) return {};
            const string value = written({at+2,i-1});
            return replaced({{{at,i},value.find(' ') == string::npos ? "(" + value + " * 1.0)" : "((" + value + ") * 1.0)"}});
        }
        if (name == "range") {
            size_t depth = 1, commas = 0, i = at+2;
            for (; i < tokens.size() && depth; ++i) {
                const string &t = tokens[i].text;
                if (t == "(" || t == "[") ++depth;
                else if (t == ")" || t == "]") --depth;
                else if (t == "," && depth == 1) ++commas;
            }
            if (commas > 1) return {};
            return replaced({{{at,at+2},library("collections","RangeInt") + (commas ? "(" : "(0, ")}});
        }
        auto known = units.find(name);
        string better;
        if (known != units.end()) better = library(known->second.first,known->second.second);
        else {
            vector<string> names = {"size","append","toText","toInt","toJson","splitText","joinText"}, same;
            for (const auto &symbol : module().symbols) names.push_back(symbol.first);
            for (const auto &import : module().imports)
                for (const auto &item : program.modules.files[import.second].exports) {
                    names.push_back(import.first + "." + item);
                    if (item == name) same.push_back(names.back());
                }
            string file = same.empty() ? library_home(name) : "";
            better = same.size() == 1 ? same[0] : !file.empty() ? library(file,name) : closest(name,names);
        }
        if (better.empty()) return {};
        if (hint.empty()) hint = "use " + better;
        return replaced({{{at,at+1},better}},false);
    }
    // value.method(a) as a call, which Nave writes name(value, a).
    Fix method_fix(size_t start, const string &type) const {
        const string &name = tokens[pos-1].text;
        static const std::set<string> sizes = {"size","length","len","count"};
        static const std::map<string,string> lists = {{"append","append"},{"push","append"},{"add","append"}},
            maps = {{"put","put"},{"set","put"},{"get","get"},{"has","has"},{"contains","has"},{"containsKey","has"},{"remove","remove"},{"delete","remove"},{"keys","keys"}},
            texts = {{"split","splitText"}},
            library_lists = {{"indexOf","IndexOf"},{"index","IndexOf"},{"contains","Contains"},{"includes","Contains"},{"reverse","Reverse"},{"reversed","Reverse"},
                {"sort","Sort"},{"sorted","Sort"},{"unique","Distinct"},{"distinct","Distinct"}},
            library_texts = {{"trim","Trim"},{"strip","Trim"},{"replace","Replace"},{"contains","Contains"},{"includes","Contains"},{"startsWith","StartsWith"},
                {"startswith","StartsWith"},{"endsWith","EndsWith"},{"endswith","EndsWith"},{"indexOf","IndexOf"},{"find","IndexOf"}};
        const bool call = peek() == "(";
        const string value = written({start,pos-2});
        const bool sized = type == "Text" || list_type(type) || map_type(type);
        string target;
        const string element = list_type(type) ? element_type(type) : "";
        if (call && map_type(type) && name == "get") {
            // Without a fallback, a key is read with brackets.
            size_t depth = 1, commas = 0, i = pos+1;
            for (; i < tokens.size() && depth; ++i) {
                const string &t = tokens[i].text;
                if (t == "(" || t == "[") ++depth;
                else if (t == ")" || t == "]") --depth;
                else if (t == "," && depth == 1) ++commas;
            }
            if (!commas && !depth) return replaced({{{pos-2,pos+1},"["},{{i-1,i},"]"}});
        }
        if (call && name == "join" && element == "Text") return replaced({{{start,pos+1},"joinText(" + value + ", "}});
        if (call && name == "join" && type == "Text" && tokens[pos+1].text != ")") {
            size_t depth = 1, i = pos+1;
            for (; i < tokens.size() && depth; ++i) depth += (tokens[i].text == "(" || tokens[i].text == "[") - (tokens[i].text == ")" || tokens[i].text == "]");
            if (!depth) return replaced({{{start,pos+1},"joinText("},{{i-1,i},", " + value + ")"}});
        }
        if (call && (element == "Int" || element == "Text") && library_lists.count(name)) target = library("collections",library_lists.at(name) + element);
        else if (sizes.count(name) && sized) target = "size";
        else if (call) {
            const auto &names = list_type(type) ? lists : map_type(type) ? maps : texts;
            auto found = names.find(name);
            if (found != names.end()) target = found->second;
            else if (type == "Text" && library_texts.count(name)) target = library("text",library_texts.at(name));
            else if (name == "toString" && primitive(type)) target = "toText";
        }
        if (target.empty()) return {};
        if (!call) return replaced({{{start,pos},target + "(" + value + ")"}});
        return replaced({{{start,pos+1},target + "(" + value + (tokens[pos+1].text == ")" ? "" : ", ")}});
    }
    void note(const string &step) { if (trace.on) steps += (steps.empty() ? "" : " ") + step; }
    void note_call(const string &name, const string &labels, size_t count) { note(name + "(" + labels + ")" + std::to_string(count)); }
    string between(size_t first) const {
        string out;
        for (size_t i=first; i<pos; ++i) out += tokens[i].text;
        return out;
    }
    string peek() const { return tokens[pos].text; }
    bool take(const string &s) {
        if (peek() != s) return false;
        ++pos; return true;
    }
    void expect(const string &s) { if (!take(s)) fail(line,"expected " + s); }
    string type_name(int nested = 0) {
        string t = peek();
        if (nested > 50) fail(line,"this type is nested too deeply");
        if (!identifier(t)) fail(line,"expected type");
        ++pos;
        if (t == "List") {
            expect("[");
            t += "[" + type_name(nested + 1) + "]";
            expect("]");
        }
        if (t == "Map") {
            expect("[");
            string key = type_name(nested + 1);
            expect(",");
            if (key != "Int" && key != "Text") fail(line,"the keys of a map are Int or Text, not " + key);
            t += "[" + key + ", " + type_name(nested + 1) + "]";
            expect("]");
        }
        const auto known = unit.types.find(t);
        if (known != unit.types.end()) return known->second;
        if (!program.known_type(t)) fail(line,"unknown type " + t);
        return t;
    }
    // Operations on maps. Units of the program with these names come first.
    Value map_call(const string &name) {
        vector<Value> args;
        if (!take(")")) {
            if (name == "put" && tokens[pos+1].text == "," && unit.untyped.count(peek())) {
                const string map = peek();
                pos += 2;
                const string key = compare().type;
                expect(",");
                settle(unit,map,"{}",key + ", " + compare().type);
                give_up(line);
            }
            do { args.push_back(compare()); } while (take(","));
            expect(")");
        }
        note_call(name,string(args.empty() ? 0 : args.size() - 1,','),args.size());
        static const std::map<string,string> forms = {{"put","put(map, key, value)"},{"get","get(map, key, fallback)"},
            {"has","has(map, key)"},{"remove","remove(map, key)"},{"keys","keys(map)"}};
        const string &form = forms.at(name);
        if (args.size() != static_cast<size_t>(std::count(form.begin(),form.end(),',')) + 1 || !map_type(args[0].type))
            fail(line,name + " is used as " + form + (args.empty() || map_type(args[0].type) ? "" : ", got " + args[0].type + " as map"));
        if (name == "put") return map_put(args[0],args[1],args[2]);
        const string type = args[0].type, tag = mangle(type), kind = map_kind(type);
        program.used_types.insert(type);
        unit.needs_runtime = true;
        if (name == "keys") {
            program.used_types.insert("List[" + key_type(type) + "]");
            return {"List[" + key_type(type) + "]","n_keys_" + tag + "(" + args[0].code + ")",post_ir(args[0],"map-keys",kind)};
        }
        check_key(type,args[1]);
        string code = "_" + tag + "(" + args[0].code + ", " + key_code(args[1]);
        auto ir = raw_ir(args[0],args[1],"");
        if (!ir.empty()) ir.pop_back();
        if (name == "get") {
            Value otherwise = map_value(type,args[2]);
            auto part = convert_ir(otherwise,value_type(type));
            if (ir.empty() || part.empty()) ir.clear();
            else { ir.insert(ir.end(),part.begin(),part.end()); ir.push_back({"map-get",kind}); }
            return {value_type(type),"n_get" + code + ", " + otherwise.code + ")",ir};
        }
        if (!ir.empty()) ir.push_back({"map-" + name,kind});
        return {name == "has" ? "Bool" : type,"n_" + name + code + ")",ir};
    }
    // The kinds in heap.hpp.
    static string map_kind(const string &type) { return key_type(type) == "Text" ? "1" : primitive(value_type(type)) && value_type(type) != "Text" ? "2" : "0"; }
    static string key_code(const Value &key) { return key.type == "Text" ? "(long long)(intptr_t)(" + key.code + ")" : key.code; }
    void check_key(const string &type, const Value &key) {
        if (key.type != key_type(type)) fail(line,"the keys of this map are " + key_type(type) + ", got " + key.type);
    }
    Value map_value(const string &type, const Value &given) {
        Value value = convert(given,value_type(type));
        if (!compatible(value.type,value_type(type))) fail(line,"the values of this map are " + value_type(type) + ", got " + value.type);
        return value;
    }
    Value map_put(const Value &map, const Value &key, const Value &given) {
        const string type = map.type;
        check_key(type,key);
        Value value = map_value(type,given);
        program.used_types.insert(type);
        unit.needs_runtime = true;
        auto ir = raw_ir(map,key,""), part = convert_ir(value,value_type(type));
        if (ir.empty() || part.empty()) ir.clear();
        else {
            ir.pop_back();
            ir.insert(ir.end(),part.begin(),part.end());
            ir.push_back({"map-put",map_kind(type)});
        }
        return {type,"n_put_" + mangle(type) + "(" + map.code + ", " + key_code(key) + ", " + value.code + ")",ir};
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
            if (!compatible(items[i].type,elem) || untyped(items[i].type)) fail(line,"list expects " + elem + ", got " + items[i].type);
            if (i) code += ", ";
            code += items[i].code;
        }
        return {type,code + "})",ir};
    }
    // shown is the name an argument ends with, as in hours or user.hours. It is
    // empty for other expressions.
    struct Argument { string name; Value value; string shown; Span span; };
    vector<Argument> arguments() {
        vector<Argument> result;
        const string called = tokens[pos-2].text;
        if (take(")")) { note_call(called,"",0); return result; }
        do {
            Argument argument;
            if (identifier(peek()) && tokens[pos+1].text == ":") {
                argument.name = peek();
                pos += 2;
            }
            size_t start = pos;
            argument.value = compare();
            bool plain = true;
            for (size_t i=start; i<pos; ++i)
                plain = plain && ((i-start) % 2 ? tokens[i].text == "." : identifier(tokens[i].text));
            if (plain) argument.shown = tokens[pos-1].text;
            argument.span = {start,pos};
            result.push_back(std::move(argument));
        } while (take(","));
        expect(")");
        if (trace.on) {
            string labels;
            for (const auto &argument : result) labels += argument.name + ",";
            labels.pop_back();
            note_call(called,labels,result.size());
        }
        return result;
    }
    using Fields = vector<std::pair<string,string>>;
    size_t find_named(const Argument &argument, const Fields &fields, const string &owner,
                      const string &noun, const string &contract) {
        for (size_t i=0; i<fields.size(); ++i) if (fields[i].first == argument.name) return i;
        vector<string> names;
        for (const auto &field : fields) names.push_back(field.first);
        const string near = closest(argument.name,names);
        const size_t at = argument.span.first;
        fail(line,owner + " has no " + noun + " " + argument.name + ": " + contract,near.empty() || at < 2 ? Fix{} : replaced({{{at-2,at-1},near}},false));
    }
    // Learn what T is from a value, where the input has the type wanted.
    static void learn(const string &wanted, const string &given, bool whole, const std::set<string> &variables, std::map<string,string> &types, std::set<string> &loose) {
        if (variables.count(wanted)) {
            if (given.empty() || given[0] == '?' || untyped(given)) return;
            auto known = types.insert({wanted,given});
            if (known.second) { if (whole) loose.insert(wanted); }
            else if (known.first->second == "Int" && given == "Decimal" && loose.count(wanted)) known.first->second = given; // Int fits as well.
            else if (!whole && loose.count(wanted)) known.first->second = given;
            if (!whole) loose.erase(wanted);
        } else if (list_type(wanted) && list_type(given)) learn(element_type(wanted),element_type(given),false,variables,types,loose);
        else if (map_type(wanted) && map_type(given)) learn(value_type(wanted),value_type(given),false,variables,types,loose);
    }
    string copy_for(const Unit &named, const vector<Argument> &given, const string &contract) {
        std::map<string,string> types;
        std::set<string> loose;
        for (size_t i=0; i<given.size(); ++i) {
            const size_t at = given[i].name.empty() ? i : find_named(given[i],named.inputs,named.name,"input",contract);
            if (at < named.inputs.size()) learn(named.inputs[at].second,given[i].value.type,true,named.variables,types,loose);
        }
        for (const auto &name : named.variables)
            if (!types.count(name)) {
                // A call with too few arguments has a better message.
                if (given.size() == named.inputs.size()) fail(line,"the type " + name + " is not known here, give an empty list its type, such as List[Int](): " + contract);
                types[name] = "Int";
            }
        return program.with(named.name,types,line);
    }
    size_t called = 0; // The name of the unit or record whose arguments are checked.
    // SumInt for a List[Decimal] is SumDecimal, when there is such a unit.
    Fix sibling_fix(const string &owner, const string &given) const {
        static const vector<string> kinds = {"Int","Text","Decimal"};
        for (const auto &kind : kinds) {
            if (owner.size() <= kind.size() || owner.compare(owner.size()-kind.size(),kind.size(),kind) != 0) continue;
            for (const auto &other : kinds) {
                const string name = owner.substr(0,owner.size()-kind.size()) + other;
                auto unit = program.units.find(name);
                if (other != kind && unit != program.units.end() && !unit->second.inputs.empty() && unit->second.inputs[0].second == given)
                    return replaced({{{called,called+1},name}});
            }
        }
        return {};
    }
    Value check_argument(const Value &given, const std::pair<string,string> &field, const string &owner, const string &noun, const Span &span = {}) {
        Value value = convert(given,field.second);
        if (!compatible(value.type,field.second))
            fail(line,owner + " " + noun + " " + field.first + " expects " + field.second + ", got " + value.type,!span.last ? Fix{} : list_type(value.type) || field.second != "Text" ? sibling_fix(owner,value.type) : as_text(span,value.type,field.second));
        return value;
    }
    // Put arguments in declaration order. Those without a name come first and
    // fill the first positions.
    vector<Value> match(const vector<Argument> &given, const Fields &fields, const string &owner,
                        const string &noun, const string &contract) {
        size_t plain = 0;
        while (plain < given.size() && given[plain].name.empty()) ++plain;
        if (plain == given.size() ? plain != fields.size() : plain > fields.size())
            fail(line,owner + " expects " + counted(fields.size(),noun) + ", got " + std::to_string(given.size()) + ": " + contract);
        vector<Value> result(fields.size());
        vector<bool> seen(fields.size());
        for (size_t at=0; at<given.size(); ++at) {
            const Argument &argument = given[at];
            if (at >= plain && argument.name.empty()) fail(line,"name every argument after " + given[plain].name + ": " + contract,
                     at < fields.size() && !seen[at] ? replaced({{{argument.span.first,argument.span.first},fields[at].first + ": "}},false) : Fix{});
            size_t i = at < plain ? at : find_named(argument,fields,owner,noun,contract);
            if (seen[i]) fail(line,noun + " " + argument.name + " is given twice");
            seen[i] = true;
            result[i] = check_argument(argument.value,fields[i],owner,noun,argument.span);
        }
        string missing;
        for (size_t i=0; i<fields.size(); ++i) if (!seen[i]) missing += (missing.empty() ? "" : ", ") + fields[i].first;
        if (!missing.empty()) fail(line,owner + " is missing " + noun + " " + missing + ": " + contract);
        check_order({given.begin(),given.begin() + static_cast<std::ptrdiff_t>(plain)},fields,contract);
        return result;
    }
    // Values named like each other's positions, as in Size(height, width) for
    // Size(width, height), have correct types but are probably swapped.
    void check_order(const vector<Argument> &given, const Fields &fields, const string &contract) {
        auto position = [&](const string &name) {
            for (size_t i=0; i<fields.size(); ++i) if (fields[i].first == name) return i;
            return fields.size();
        };
        for (size_t i=0; i<given.size(); ++i) {
            size_t next = position(given[i].shown);
            if (next == i) continue;
            string names = given[i].shown;
            for (size_t steps=0; next < given.size() && next != i && steps < given.size(); ++steps) {
                names += " and " + given[next].shown;
                next = position(given[next].shown);
            }
            if (next != i) continue;
            vector<std::pair<Span,string>> parts;
            size_t at = i;
            do {
                const size_t to = position(given[at].shown);
                parts.push_back({given[to].span,written(given[at].span)});
                at = to;
            } while (at != i);
            fail(line,names + " look swapped, reorder them or name the arguments: " + contract,replaced(parts,false));
        }
    }
    Value make_record(const string &type, const vector<Value> &values) {
        unit.needs_runtime = true;
        program.used_types.insert(type);
        track_type(unit,type,program);
        vector<string> types;
        string code = "(" + ctype(type) + "){";
        for (size_t i=0; i<values.size(); ++i) {
            types.push_back(program.records.at(type).fields[i].second);
            code += (i ? ", " : "") + values[i].code;
        }
        return {type,code + "}",aggregate_ir(values,types,"record",type)};
    }
    static Value text_value(const string &text) { return {"Text",c_text(text),{{"text",text}}}; }
    // Call a unit that the source does not name, with values of its input types.
    Value invoke(const string &name, const vector<Value> &args) {
        const Unit &target = program.units.at(name);
        string code = "u_" + name + "(";
        vector<Op> ir;
        for (size_t i=0; i<args.size(); ++i) {
            code += (i ? ", " : "") + args[i].code;
            auto part = convert_ir(args[i],target.inputs[i].second);
            ir.insert(ir.end(),part.begin(),part.end());
        }
        ir.push_back({"call",name});
        unit.implied.insert(name);
        unit.needs_runtime = true;
        program.used_types.insert(target.output);
        Value made{target.output,code + ")",ir};
        if (char kind = part_kind(target.code)) made.parts = {{kind,args[0].code}};
        return made;
    }
    // Give a value the expected type where the language converts it. Other values
    // stay as they are, and the caller reports them.
    Value convert(const Value &v, const string &expected) {
        if (compatible(v.type,expected)) return v;
        if (v.literal && list_type(expected)) {
            vector<Value> items;
            for (const auto &item : v.items) {
                items.push_back(convert(item,element_type(expected)));
                if (!compatible(items.back().type,element_type(expected))) return v;
            }
            return make_list(expected,items);
        }
        string maker = program.maker(expected,v.type,line);
        return maker.empty() ? v : invoke(maker,{v});
    }
    // The value that => gives, converted to the output of the unit.
    Value returned(const Value &given, bool otherwise) {
        const string &output = unit.output;
        Value v = convert(given,output);
        if (compatible(v.type,output) || !program.records.count(output)) return v;
        const Fields &fields = program.records.at(output).fields;
        string wanted;
        for (const auto &field : fields) if (field.first == "value") wanted = field.second;
        if (fields.size() != 3 || wanted.empty() || !has_field(program,output,"ok","Bool") || !has_field(program,output,"error","Text")) return v;
        Value value = convert(given,wanted);
        if (!compatible(value.type,wanted)) return v;
        if (otherwise) fail(line,"else after try gives a failure here, write else fail and a text, or a whole " + output);
        if (wanted == "Bool") fail(line,"a Bool could be meant as value or as ok, return a whole " + output + " or use fail");
        vector<Value> values;
        for (const auto &field : fields) {
            if (field.first == "value") values.push_back(value);
            else if (field.first == "ok") values.push_back({"Bool","1",{{"const","1"}}});
            else values.push_back(text_value(""));
        }
        return make_record(output,values);
    }
    Value failure() {
        const string &output = unit.output;
        if (!has_field(program,output,"ok","Bool") || !has_field(program,output,"error","Text"))
            fail(line,"fail needs an output with ok and error, such as core.ResultText, not " + output);
        if (program.records.at(output).broken) give_up(line);
        const string whole = text;
        Value message = evaluate();
        if (trace.on) trace.steps[{line,whole}] = steps + " fail1";
        if (message.type != "Text") fail(line,"fail expects Text, got " + message.type);
        vector<Value> values;
        for (const auto &field : program.records.at(output).fields) {
            if (field.first == "error") values.push_back(message);
            else values.push_back(Expression(field.first == "ok" ? "false" : empty_value(field.second,program),line,env,unit,program).evaluate());
        }
        return make_record(output,values);
    }
    // The value of a whole statement.
    Value statement(const Stmt &s) {
        bool returns = s.kind == "return";
        if (returns && take("fail")) return failure();
        Value v = evaluate();
        if (s.alone) {
            if (!v.ir.empty()) v.ir.back().kind += "-own";
            // Maps are values in C, and lists share their buffer there without an extra step.
            if (v.code.rfind("n_put_",0) == 0 || v.code.rfind("n_remove_",0) == 0) {
                v.code.insert(2,"own_");
                v.code.insert(v.code.find('(') + 1,"&");
            }
        }
        if (returns) v = returned(v,s.name == "else");
        else if (s.kind == "set" && env.count(s.name)) v = convert(v,env.at(s.name));
        if (v.type == empty_list) fail(line,"empty list needs a type, such as List[Int]()");
        if (untyped(v.type)) {
            const string &first = v.items[0].type;
            for (const auto &item : v.items)
                if (!compatible(item.type,first)) fail(line,"list expects " + first + ", got " + item.type);
            fail(line,"this list needs a type, such as List[List[Int]](...)");
        }
        return v;
    }
    Value location() const { return text_value(source_location(line)); }
    // Read the fields without a name from the columns of a row.
    Value from_row(const Record &record, const vector<Argument> &given, const string &contract) {
        vector<Value> values{given[0].value,location()};
        std::set<string> named;
        for (size_t i=1; i<given.size(); ++i) {
            size_t field = find_named(given[i],record.fields,record.name,"field",contract);
            if (!named.insert(given[i].name).second) fail(line,"field " + given[i].name + " is given twice");
            values.push_back(check_argument(given[i].value,record.fields[field],record.name,"field"));
        }
        vector<string> order;
        for (size_t i=1; i<given.size(); ++i) order.push_back(given[i].name);
        return invoke(program.row_reader(record.name,given[0].value.type,order,line),values);
    }
    Value to_json(const Value &v) {
        if (untyped(v.type)) fail(line,"toJson needs a list with a type");
        unit.needs_runtime = true;
        if (v.type == "Int" || v.type == "Bool") {
            Value made{"Text","n_text_" + v.type + "(" + v.code + ")",post_ir(v,"to-text",v.type)};
            if (v.type == "Int") made.parts = {{'1',v.code}};
            return made;
        }
        string type = inner_type(v.type);
        track_type(unit,v.type,program);
        // The JSON shows every field, so the line reads them all.
        vector<string> shown{type};
        for (size_t i=0; i<shown.size(); ++i) {
            auto record = program.records.find(shown[i]);
            if (record == program.records.end()) continue;
            if (record->second.broken) give_up(line);
            program.field_lines[shown[i]].insert(line);
            for (const auto &field : record->second.fields) {
                program.field_lines[shown[i] + "." + field.first].insert(line);
                string inner = inner_type(field.second);
                if (std::find(shown.begin(),shown.end(),inner) == shown.end()) shown.push_back(inner);
            }
        }
        return invoke(program.json_writer(v.type,line),{v});
    }
    Value json_call() {
        vector<Argument> given = arguments();
        if (given.size() == 1 && given[0].name.empty()) return to_json(given[0].value);
        if (given.empty()) fail(line,"toJson needs a value, or names and values for an object");
        Value made;
        std::set<string> names;
        auto add = [&](const Value &part) {
            if (made.type.empty()) { made = part; return; }
            auto parts = joined(made,part);
            made = {"Text",joined_code(parts),raw_ir(made,part,"concat")};
            made.parts = std::move(parts);
        };
        unit.needs_runtime = true;
        for (const auto &argument : given) {
            if (argument.name.empty()) fail(line,"toJson takes one value, or a name for every value to write an object");
            if (!names.insert(argument.name).second) fail(line,"name " + argument.name + " is given twice");
            add(text_value((made.type.empty() ? "{\"" : ",\"") + argument.name + "\":"));
            add(to_json(argument.value));
        }
        add(text_value("}"));
        return made;
    }
    Value construct(const Record &record) {
        const string &t = record.name;
        vector<Argument> given = arguments();
        if (record.broken) give_up(line);
        const Fields &fields = record.fields;
        const string contract = t + signature(fields);
        program.used_types.insert(t);
        track_type(unit,t,program);
        unit.needs_runtime = true;
        vector<string> types;
        for (const auto &field : fields) types.push_back(field.second);
        bool rest_named = !given.empty() && given[0].name.empty()
                       && std::all_of(given.begin()+1,given.end(),[](const Argument &a) { return !a.name.empty(); });
        if (rest_named && given[0].value.type != fields[0].second && given[0].value.type != t && program.reads_rows(given[0].value.type))
            return from_row(record,given,contract);
        bool copy = given.size() > 1 && given[0].name.empty() && given[0].value.type == t
                 && std::all_of(given.begin()+1,given.end(),[](const Argument &a) { return !a.name.empty(); });
        if (!copy) {
            return make_record(t,match(given,fields,t,"field",contract));
        }
        // Copy the first argument with the named fields changed. It is evaluated
        // once and stays on the stack below the new fields until they are stored.
        vector<const Value *> changes(fields.size());
        for (size_t i=1; i<given.size(); ++i) {
            size_t field = find_named(given[i],fields,t,"field",contract);
            if (changes[field]) fail(line,"field " + given[i].name + " is given twice");
            given[i].value = check_argument(given[i].value,fields[field],t,"field");
            changes[field] = &given[i].value;
        }
        const Value &base = given[0].value;
        string old = "g_tmp_old_" + std::to_string(program.temp_id++);
        string code = "__extension__ ({ " + ctype(t) + " " + old + " = " + base.code + "; (" + ctype(t) + "){";
        vector<Op> ir = base.ir;
        bool native = !ir.empty();
        for (size_t i=0; i<fields.size(); ++i) {
            code += (i ? ", " : "") + (changes[i] ? changes[i]->code : old + ".f_" + fields[i].first);
            if (!changes[i]) { ir.push_back({"old-field",std::to_string(i),i}); continue; }
            auto part = convert_ir(*changes[i],types[i]);
            native = native && !part.empty();
            ir.insert(ir.end(),part.begin(),part.end());
        }
        ir.push_back({"record",t,fields.size()});
        ir.push_back({"drop-old",""});
        if (!native) ir.clear();
        return {t,"(" + code + "}; }))",ir};
    }
    Value primary() {
        const size_t start = pos;
        if (++depth > 200) fail(line,"this expression is nested too deeply, name parts of it with let");
        Value v = atom();
        --depth;
        while (true) {
            if (take(".")) {
                string field = peek();
                if (!identifier(field)) fail(line,"expected field name");
                ++pos;
                note("." + field);
                auto record = program.records.find(v.type);
                if (record == program.records.end()) {
                    static const std::set<string> sizes = {"size","length","len","count"};
                    bool measured = sizes.count(field) && (v.type == "Text" || list_type(v.type) || map_type(v.type));
                    if (map_type(v.type) && !measured) fail(line,"a map has no fields or methods, use put, get, has, remove, keys or size",method_fix(start,v.type));
                    fail(line,measured ? "use size(value) for the length of a Text, List or Map" : v.type + " has no fields or methods, call a unit such as Name(value)",method_fix(start,v.type));
                }
                if (record->second.broken) give_up(line);
                program.field_lines[v.type].insert(line);
                bool found = false;
                for (const auto &f : record->second.fields) {
                    if (f.first == field) {
                        program.field_lines[v.type + "." + field].insert(line);
                        auto ir = post_ir(v,"field",v.type + ":" + field);
                        v = {f.second,"(" + v.code + ").f_" + field,ir};
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    string names;
                    vector<string> fields;
                    for (const auto &f : record->second.fields) {
                        names += (names.empty() ? "" : ", ") + f.first;
                        fields.push_back(f.first);
                    }
                    const string near = closest(field,fields);
                    fail(line,"unknown field " + field + ", " + record->first + " has " + names,near.empty() ? Fix{} : replaced({{{pos-1,pos},near}},false));
                }
            } else if (take("[")) {
                const size_t bracket = pos - 1;
                Value index = compare();
                if (map_type(v.type) && peek() == "]") {
                    take("]");
                    note("[]");
                    check_key(v.type,index);
                    program.used_types.insert(v.type);
                    unit.needs_runtime = true;
                    auto ir = raw_ir(v,index,"map-at");
                    if (!ir.empty()) { ir.back().arg = map_kind(v.type); ir.back().count = static_cast<size_t>(line); }
                    v = {value_type(v.type),"n_at_" + mangle(v.type) + "(" + v.code + ", " + key_code(index) + ", " + c_text(source_location(line)) + ")",ir};
                    continue;
                }
                if (peek() == ":") fail(line,"there are no slices, use Slice from std/collections.nave, or from std/text.nave for a Text");
                expect("]");
                note("[]");
                if (!list_type(v.type) || index.type != "Int") fail(line,"indexing requires a List and Int, or a Map and one of its keys",
                    v.type == "Text" && index.type == "Int" ? replaced({{{start,pos},library("text","Slice") + "(" + written({start,bracket}) + ", " + written({bracket+1,pos-1}) + ", 1)"}}) : Fix{});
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
            // The smallest Int has no positive counterpart. Backends read constants without sign.
            if (op == "-" && take("9223372036854775808")) {
                note("9223372036854775808 1-");
                return {"Int","(-9223372036854775807LL - 1)",{{"const","9223372036854775808"}}};
            }
            Value v = primary();
            note("1" + op);
            if (op == "not") {
                if (v.type != "Bool") fail(line,"not requires Bool");
                return {"Bool","(!" + v.code + ")",unary_ir(v,"not")};
            }
            if (v.type != "Int" && v.type != "Decimal") fail(line,"numeric unary operator requires a number");
            return {v.type,"(" + op + "(" + v.code + "))",unary_ir(v,op == "-" ? (v.type == "Decimal" ? "fneg" : "neg") : "pos")};
        }
        string t = peek();
        if (t.empty()) fail(line,pos ? "expected expression after " + tokens[pos-1].text + ", a statement must fit on one line" : "expected expression");
        ++pos;
        const bool leaf = t.front() == '"' || t == "true" || t == "false" || std::isdigit(static_cast<unsigned char>(t[0])) || (t[0] == '.' && t.size() > 1);
        if (leaf) note(t);
        if (t.front() == '"') {
            string value = decode_text(t,line);
            unit.needs_runtime = true;
            return {"Text",c_text(value),{{"text",value}}};
        }
        if (t == "[") {
            vector<Value> items;
            if (!take("]")) {
                do { items.push_back(compare()); } while (take(","));
                expect("]");
            }
            note("[" + std::to_string(items.size()) + "]");
            string elem = items.empty() ? "" : items.front().type, mixed;
            for (const auto &item : items) {
                if ((elem == "Int" && item.type == "Decimal") || (elem == "Decimal" && item.type == "Int")) elem = "Decimal";
                else if (!compatible(item.type,elem) || untyped(item.type)) mixed = item.type;
            }
            Value list;
            if (items.empty()) list.type = empty_list;
            else if (!mixed.empty()) list.type = "a list of " + elem + " and " + mixed;
            else list = make_list("List[" + elem + "]",items);
            list.literal = true;
            list.items = std::move(items);
            return list;
        }
        if (t == "List") {
            --pos;
            const size_t first = pos;
            string type = type_name();
            const string given = trace.on ? between(first) : "";
            expect("(");
            vector<Value> items;
            if (!take(")")) {
                do { items.push_back(compare()); } while (take(","));
                expect(")");
            }
            note(given + "[" + std::to_string(items.size()) + "]");
            const string elem = element_type(type);
            if (items.size() == 1 && list_type(items[0].type) && items[0].type != elem) {
                const string row = element_type(items[0].type);
                if (row != elem && program.reads_rows(row)) return invoke(program.rows_reader(elem,row,line),{items[0],location()});
            }
            for (auto &item : items) item = convert(item,elem);
            return make_list(type,items);
        }
        if (t == "Map") {
            --pos;
            const size_t first = pos;
            string type = type_name();
            const string given = trace.on ? between(first) : "";
            size_t entries = 0;
            expect("(");
            program.used_types.insert(type);
            track_type(unit,type,program);
            unit.needs_runtime = true;
            Value map{type,"(n_map){0}",{{"map-new",""}}};
            if (take(")")) { note(given + "[0]"); return map; }
            do {
                Value key = compare();
                if (!take(":")) fail(line,"write each entry as key: value, as in Map[Text, Int](\"a\": 1)");
                map = map_put(map,key,compare());
                entries += 2;
            } while (take(","));
            expect(")");
            note(given + "[" + std::to_string(entries) + "]");
            return map;
        }
        if (t == "true" || t == "false") return {"Bool",t == "true" ? "1" : "0",{{"const",t == "true" ? "1" : "0"}}};
        if (identifier(t)) {
            if (take("(")) {
                if (t == "splitText" || t == "append" || t == "toText" || t == "toInt") return builtin(t);
                if (t == "toJson") return json_call();
                if (t == "joinText") {
                    Value values = compare();
                    expect(",");
                    Value separator = compare();
                    expect(")");
                    note_call(t,",",2);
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
                    note_call(t,"",1);
                    unit.needs_runtime = true;
                    if (value.type == "Text") return {"Int","n_text_size(" + value.code + ")",post_ir(value,"size",value.type)};
                    if (map_type(value.type)) return {"Int","(" + value.code + ").length",post_ir(value,"size",value.type)};
                    if (list_type(value.type)) return {"Int","(" + value.code + ").len",post_ir(value,"size",value.type)};
                    fail(line,"size requires Text, List or Map");
                }
                static const std::set<string> map_calls = {"put","get","has","remove","keys"};
                if (map_calls.count(t) && !program.units.count(t) && !program.records.count(t)) return map_call(t);
                auto rec = program.records.find(t);
                if (rec != program.records.end()) return construct(rec->second);
                auto it = program.units.find(t);
                if (it == program.units.end()) {
                    if (!unit.reported.insert(t + "(").second) give_up(line);
                    string hint = other_name(t);
                    const Fix fix = call_fix(pos-2,hint);
                    fail(line,with_hint("unknown unit " + t,hint),fix);
                }
                Unit &named = it->second;
                const size_t name_at = pos - 2;
                vector<Argument> given = arguments();
                called = name_at;
                if (named.broken) give_up(line);
                const string contract = t + signature(named.inputs) + " " + uses_text(named) + "out " + named.output;
                const string exact = named.variables.empty() ? t : copy_for(named,given,contract);
                Unit &target = program.units.at(exact);
                auto args = match(given,target.inputs,t,"input",contract);
                if (!target.uses.empty()) ++effects;
                bool missing = false;
                for (const auto &name : target.uses) {
                    unit.used.insert(name);
                    bool absent = std::find(unit.uses.begin(),unit.uses.end(),name) == unit.uses.end();
                    if (absent && unit.reported.insert("uses " + name).second) missing = true;
                }
                if (missing) {
                    Unit wanted;
                    for (const auto &name : capabilities)
                        if (unit.used.count(name) || std::find(unit.uses.begin(),unit.uses.end(),name) != unit.uses.end())
                            wanted.uses.push_back(name);
                    const string message = t + " " + trim(uses_text(target)) + ", so " + unit.name + " needs the line " + trim(uses_text(wanted)) + " before out";
                    const int at = unit.uses_line ? unit.uses_line : unit.out_line;
                    const Fix fix = unit.uses_line ? statement_fix(at,trim(uses_text(wanted))) : inserted(at,trim(uses_text(wanted)),true);
                    if (!at || !fix.line) fail(line,message);
                    // The last message names every capability that is missing.
                    if (fixes.count(at)) { fixes.erase(at); problems.erase(at); }
                    SourceError error(at,readable(at,message));
                    error.fix = fix;
                    report(error);
                    give_up(line);
                }
                string code = "u_" + exact + "(";
                vector<Op> ir;
                vector<string> inputs;
                bool native = true;
                for (size_t i = 0; i < args.size(); ++i) {
                    inputs.push_back(args[i].code);
                    if (i) code += ", ";
                    code += args[i].code;
                    if (args[i].ir.empty()) native = false;
                    auto arg_ir = convert_ir(args[i],target.inputs[i].second);
                    ir.insert(ir.end(),arg_ir.begin(),arg_ir.end());
                }
                if (native) ir.push_back({"call",exact});
                else ir.clear();
                unit.deps.insert(t);
                if (exact != t) {
                    unit.implied.insert(exact);
                    program.used_types.insert(target.output);
                    track_type(unit,target.output,program);
                }
                Value made{target.output,code + ")",ir,exact == unit.name,inputs,target.code.symbol == "range_int" && target.code.kind.empty()};
                if (char kind = part_kind(target.code)) made.parts = {{kind,args[0].code}};
                return made;
            }
            if (t == "fail") fail(line,"fail must follow => or else");
            if (t == "try") fail(line,"try must start the right side of let, var, set or do");
            note(t);
            auto it = env.find(t);
            if (it == env.end()) {
                if (!unit.reported.insert(t).second) give_up(line);
                if (peek() == ".") program.modules.need_import(program.modules.owners.at(static_cast<size_t>(line)-1),t,line);
                string hint = peek() == "." ? "import a file as " + t + " if it is a module" : other_name(t);
                if (hint == "use true" || hint == "use false") fail(line,with_hint("unknown value " + t,hint),replaced({{{pos-1,pos},hint.substr(4)}}));
                vector<string> names;
                for (const auto &value : env) if (value.first.rfind("__nave",0) != 0) names.push_back(value.first);
                const string near = closest(t,names);
                if (!near.empty() && (hint.empty() || peek() == ".")) hint = "use " + near;
                fail(line,with_hint("unknown value " + t,hint),near.empty() ? Fix{} : replaced({{{pos-1,pos},near}},false));
            }
            if (it->second.empty() || it->second[0] == '?') give_up(line); // Its own line has a mistake.
            vector<Op> ir;
            ir.push_back({"load",t});
            return {it->second,"v_" + t,std::move(ir)};
        }
        if (std::isdigit(static_cast<unsigned char>(t[0])) || t[0] == '.') {
            if (t.find_first_of(".eE") != string::npos) {
                double value = std::strtod(t.c_str(),nullptr);
                bool zero = t.substr(0,t.find_first_of("eE")).find_first_not_of("0.") == string::npos;
                if (!std::isfinite(value) || (value == 0 && !zero)) fail(line,"decimal outside Decimal range");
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
        --pos;
        fail(line,with_hint("unexpected token " + t,token_hint()),token_fix());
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
        vector<Span> spans;
        const size_t start = pos - 2;
        if (!take(")")) {
            if (name == "append" && tokens[pos+1].text == "," && unit.untyped.count(peek())) {
                const string list = peek();
                pos += 2;
                settle(unit,list,"[]",compare().type);
                give_up(line);
            }
            do {
                const size_t first = pos;
                args.push_back(compare());
                spans.push_back({first,pos});
            } while (take(","));
            expect(")");
        }
        note_call(name,string(args.empty() ? 0 : args.size() - 1,','),args.size());
        auto is = [&](size_t i, const string &type) { return i < args.size() && args[i].type == type; };
        if (name == "toInt") {
            if (args.size() != 1 || !is(0,"Decimal")) fail(line,with_hint("toInt requires a Decimal",args.size() == 1 && is(0,"Text") ? "use ParseInt from std/text.nave for a Text" : ""),args.size() == 1 && is(0,"Int") ? replaced({{{start,pos},written(spans[0])}}) : Fix{});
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
            Value made{"Text","n_text_" + args[0].type + "(" + args[0].code + ")",
                    post_ir(args[0],"to-text",args[0].type)};
            if (!is(0,"Bool")) made.parts = {{is(0,"Int") ? '1' : '3',args[0].code}};
            return made;
        }
        if (name == "splitText") {
            if (args.size() != 2 || !is(0,"Text") || !is(1,"Text")) fail(line,"splitText requires Text and Text");
            program.used_types.insert("List[Text]");
            return {"List[Text]","n_split_text(" + args[0].code + ", " + args[1].code + ")",
                    raw_ir(args[0],args[1],"split-text")};
        }
        if (args.size() != 2 || !list_type(args[0].type)) fail(line,"append requires a List and a value");
        string element = element_type(args[0].type);
        args[1] = convert(args[1],element);
        if (!compatible(args[1].type,element)) fail(line,"append expects " + element + ", got " + args[1].type,as_text(spans[1],args[1].type,element));
        program.used_types.insert(args[0].type);
        Value value{element,args[1].code,convert_ir(args[1],element)};
        return {args[0].type,"n_append_" + mangle(args[0].type) + "(" + args[0].code + ", " + value.code + ")",
                raw_ir(args[0],value,primitive(element) && element != "Text" ? "append-number" : "append")};
    }
    Value product() {
        Value a = primary();
        while (peek() == "*" || peek() == "/" || peek() == "%") {
            string op = tokens[pos++].text;
            if (op == "/" && peek() == "/") {
                const size_t at = pos++;
                const Value b = primary();
                const bool whole = a.type == "Int" && b.type == "Int";
                fail(line,whole ? "unexpected token /, / between Ints already gives an Int" : "unexpected token /, use Floor from std/math.nave around a / b",whole ? replaced({{{at,at+1},""}}) : Fix{});
            }
            Value b = primary();
            note(op);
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
        const size_t start = pos;
        Value a = product();
        while (peek() == "+" || peek() == "-") {
            string op = tokens[pos++].text;
            const size_t middle = pos;
            Value b = product();
            note(op);
            if (op == "+" && a.type == "Text" && b.type == "Text") {
                unit.needs_runtime = true;
                auto parts = joined(a,b);
                a = {"Text",joined_code(parts),raw_ir(a,b,"concat")};
                a.parts = std::move(parts);
                continue;
            }
            if ((a.type != "Int" && a.type != "Decimal") || (b.type != "Int" && b.type != "Decimal")) fail(line,"expected numeric operands or Text + Text, got " + a.type + " and " + b.type + (a.type == "Text" || b.type == "Text" ? ", use toText for a number" : list_type(a.type) ? ", use append to add one value to a list" : ""),
                op != "+" ? Fix{} : list_type(a.type) && b.literal && b.items.size() == 1 && tokens[middle].text == "[" ? replaced({{{start,pos},"append(" + written({start,middle-1}) + ", " + written({middle+1,pos-1}) + ")"}}) : b.type == "Text" ? as_text({start,middle-1},a.type,"Text") : a.type == "Text" ? as_text({middle,pos},b.type,"Text") : Fix{});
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
        while (take("and")) { Value b = comparison(); note("and"); a = logical(a,b,"and"); }
        return a;
    }
    Value compare() {
        Value a = conjunction();
        while (take("or")) { Value b = conjunction(); note("or"); a = logical(a,b,"or"); }
        return a;
    }
    Value comparison() {
        const size_t start = pos;
        Value a = sum();
        const bool absent = peek() == "not" && tokens[pos+1].text == "in";
        if (peek() == "in" || absent) {
            const size_t middle = pos;
            pos += absent ? 2 : 1;
            const size_t from = pos;
            const string type = sum().type, element = list_type(type) ? element_type(type) : "";
            const string call = map_type(type) ? "has" : type == "Text" ? library("text","Contains") : primitive(element) ? library("collections","Contains") : "";
            fail(line,"unexpected token in, use has(map, key) for a map, or Contains from std/collections.nave",
                 call.empty() ? Fix{} : replaced({{{start,pos},(absent ? "not " : "") + call + "(" + written({from,pos}) + ", " + written({start,middle}) + ")"}}));
        }
        static const std::set<string> ops = {"==","!=","<","<=",">",">="};
        if (ops.count(peek())) {
            string op = tokens[pos++].text;
            if (peek() == "=") fail(line,"unexpected token =, use " + op.substr(0,2),replaced({{{pos-1,pos+1},op.substr(0,2)}}));
            Value b = sum();
            note(op);
            if (a.type == "Text" && b.type == "Text") {
                unit.needs_runtime = true;
                return {"Bool","(strcmp(" + a.code + ", " + b.code + ") " + op + " 0)",raw_ir(a,b,"text" + op)};
            }
            if ((!primitive(a.type) || !primitive(b.type) || a.type == "Text" || b.type == "Text"))
                fail(line,"cannot compare " + a.type + " and " + b.type + (primitive(a.type) && primitive(b.type) ? "" : ", compare their fields or elements"));
            if ((a.type == "Bool" || b.type == "Bool") &&
                !(a.type == b.type && (op == "==" || op == "!="))) fail(line,"cannot compare " + a.type + " and " + b.type + " with " + op);
            return {"Bool","(" + a.code + " " + op + " " + b.code + ")",binary_ir(a,b,op)};
        }
        return a;
    }
    Fix token_fix() const {
        const string &t = tokens[pos].text;
        const bool last = tokens[pos+1].text.empty();
        if (t == "=") return replaced({{{pos,pos+1},"=="}});
        if (t == "!") return replaced({{{pos,pos+1},"not "}});
        if ((t == ":" || t == "then") && last && pos) return swapped(line,text,trim(text.substr(0,tokens[pos].at)));
        return {};
    }
    // Explain a token that other languages allow where it stands.
    string token_hint() const {
        const string &t = tokens[pos].text;
        bool last = tokens[pos+1].text.empty();
        if (t == "=") return "compare with ==";
        if (t == "!") return "use not";
        if (t == ":" && last) return "a block starts without a colon";
        if (t == "in") return "use has(map, key) for a map, or Contains from std/collections.nave";
        if (t == "then") return "a block starts without then";
        if (t == ">" && pos && tokens[pos-1].text == "=") return "there are no lambdas, write a unit";
        if (t == "if") return other_name("if");
        if (t == "?") return "use an if block";
        if (t[0] == '.') return "import std/collections.nave for RangeInt(start, stop)";
        static const std::set<string> comparisons = {"==","!=","<","<=",">",">="};
        if (comparisons.count(t)) return "comparisons do not chain, join two with and";
        if (t == "*" && pos && tokens[pos-1].text == "*") return "use PowInt from std/math.nave for powers";
        return "";
    }
    Value evaluate() {
        Value result = compare();
        if (!peek().empty()) fail(line,with_hint("unexpected token " + peek(),token_hint()),token_fix());
        if (trace.on) trace.steps[{line,text}] = steps;
        if (effects > 1) fail(line,"only one call in a statement may use a capability, so that their order is clear");
        return result;
    }
};
// Position of a word outside text literals that is not a field or argument name, or npos.
size_t find_word(const string &text, const string &word) {
    for (size_t i=0; i<text.size();) {
        if (text[i] == '"') {
            for (++i; i < text.size() && text[i] != '"'; ++i) if (text[i] == '\\') ++i;
            ++i;
        } else if (ident_char(text[i])) {
            size_t start = i++;
            while (i < text.size() && ident_char(text[i])) ++i;
            size_t next = i;
            while (next < text.size() && text[next] == ' ') ++next;
            bool label = next < text.size() && text[next] == ':';
            if (text.substr(start,i-start) == word && !label && (!start || text[start-1] != '.')) return start;
        } else ++i;
    }
    return string::npos;
}
bool tries(const Stmt &s) {
    return s.kind != "if" && s.kind != "for" && s.kind != "while" && s.expr.rfind("try",0) == 0 && (s.expr.size() == 3 || !ident_char(s.expr[3]));
}
string try_failure(const Stmt &s, const string &call, const string &error);
vector<Stmt> expand_check(const Stmt &s, const Env &env, Unit &u, Program &p);
// Replace a statement with try by the let, if and return that it stands for.
vector<Stmt> expand_try(const Stmt &s, const Env &env, Unit &u, Program &p) {
    if (s.kind == "return") fail(s.line,"=> cannot use try, return the result itself or take its value with let first",find_word(s.expr,"else") == string::npos ? swapped(s.line,s.expr,trim(s.expr.substr(3))) : Fix{});
    string call = trim(s.expr.substr(3)), otherwise;
    auto split = find_word(call,"else");
    bool answers = split != string::npos;
    if (answers) {
        otherwise = trim(call.substr(split+4));
        call = trim(call.substr(0,split));
        if (otherwise.empty()) fail(s.line,"else after try needs the value to return");
    }
    if (call.empty()) fail(s.line,"try needs a call that can fail");
    if (trace.on) trace.parts[{s.line,s.expr}] = answers ? vector<string>{call,otherwise,"try2"} : vector<string>{call,"try1"};
    string type = Expression(call,s.line,env,u,p).evaluate().type;
    string test = has_field(p,type,"ok","Bool") ? "ok" : has_field(p,type,"present","Bool") ? "present" : "";
    if (test.empty()) fail(s.line,"try needs a record with an ok or present field, got " + type);
    // No program can declare a name like this.
    string result = "__nave_m_try" + std::to_string(p.temp_id++);
    Stmt check{"if","","not " + result + "." + test,s.line,{},{}};
    bool explains = has_field(p,type,"error","Text");
    if (answers) {
        if (explains && find_word(otherwise,"error") != string::npos)
            check.yes.push_back({"let","error",result + ".error",s.line,{},{}});
        check.yes.push_back({"return","else",otherwise,s.line,{},{}});
    } else if (!u.test.empty()) {
        check.yes.push_back({"return","",try_failure(s,call,explains ? result + ".error" : ""),s.line,{},{}});
    } else {
        if (test != "ok" || !explains) fail(s.line,"try needs else here, because " + type + " has no ok and error to pass on");
        if (!has_field(p,u.output,"ok","Bool") || !has_field(p,u.output,"error","Text"))
            fail(s.line,"try needs else here, because " + u.output + " has no ok and error to pass the failure on");
        if (p.records.at(u.output).broken) give_up(s.line);
        string failure = result;
        if (type != u.output) {
            failure.clear();
            for (const auto &field : p.records.at(u.output).fields)
                failure += (failure.empty() ? "" : ", ") + (field.first == "ok" ? "false" : field.first == "error" ? result + ".error" : empty_value(field.second,p));
            failure = u.output + "(" + failure + ")";
        }
        check.yes.push_back({"return","",failure,s.line,{},{}});
    }
    vector<Stmt> steps{{"let",result,call,s.line,{},{}},check};
    if (s.kind != "do") steps.push_back({s.kind,s.name,result + (has_field(p,type,"value","") ? ".value" : ""),s.line,{},{}});
    return steps;
}
// Find maps and lists that only one name refers to when they change, so that
// changing them in place cannot be noticed. They start as a new value and change
// only by set m = put(m, ...), remove(m, ...) or append(m, ...). Between its first
// value and its last change, a name is otherwise only read.
struct Sharing {
    const Program &p;
    string name;
    int clock = 0;
    bool possible = true;
    struct Loop { bool changes = false, escapes = false; };
    vector<Loop> loops = {};
    int first_escape = -1;
    vector<Stmt *> changes = {};

    static vector<string> split(const string &s) {
        vector<string> out;
        for (size_t i=0; i<s.size();) {
            if (std::isspace(static_cast<unsigned char>(s[i]))) { ++i; continue; }
            size_t start = i++;
            if (s[start] == '"') {
                while (i < s.size() && s[i] != '"') i += s[i] == '\\' ? 2 : 1;
                ++i;
            } else if (ident_char(s[start])) while (i < s.size() && ident_char(s[i])) ++i;
            out.push_back(s.substr(start,i-start));
        }
        return out;
    }
    // The position after the bracket that closes the one at a position.
    static size_t closing(const vector<string> &t, size_t at) {
        int depth = 0;
        for (; at < t.size(); ++at) {
            if (t[at] == "(" || t[at] == "[") ++depth;
            else if ((t[at] == ")" || t[at] == "]") && !--depth) return at + 1;
        }
        return at + 1;
    }
    // A new map or list, which is the whole expression.
    static bool created(const vector<string> &t) {
        if (t.size() > 1 && t[0] == "[") return closing(t,0) == t.size();
        if (t.size() < 4 || (t[0] != "Map" && t[0] != "List") || t[1] != "[") return false;
        size_t open = closing(t,1);
        return open < t.size() && t[open] == "(" && closing(t,open) == t.size() && (t[0] == "Map" || open + 2 == t.size());
    }
    bool built_in(const string &word) const { return !p.units.count(word) && !p.records.count(word); }
    void escape() {
        if (first_escape < 0) first_escape = clock;
        for (auto &loop : loops) loop.escapes = true;
    }
    void look(const vector<string> &t, size_t from) {
        static const std::set<string> readers = {"get","has","keys","size","joinText"};
        for (size_t i=from; i<t.size(); ++i) {
            if (t[i] != name || (i && t[i-1] == ".")) continue;
            if (i + 1 < t.size() && (t[i+1] == ":" || t[i+1] == "[")) continue;
            if (i > 1 && t[i-1] == "(" && readers.count(t[i-2]) && built_in(t[i-2])) continue;
            escape();
        }
    }
    void scan(vector<Stmt> &body, size_t from) {
        for (size_t at=from; at<body.size() && possible; ++at) {
            Stmt &s = body[at];
            ++clock;
            auto t = split(s.expr);
            if (s.kind == "return") continue; // Nothing changes after it.
            if (s.kind == "set" && s.name == name) {
                bool change = t.size() > 4 && (t[0] == "append" || ((t[0] == "put" || t[0] == "remove") && built_in(t[0]))) &&
                    t[1] == "(" && t[2] == name && t[3] == "," && closing(t,1) == t.size();
                if (!change && !created(t)) { possible = false; return; }
                look(t,change ? 3 : 0);
                if (!change) continue;
                changes.push_back(&s);
                for (auto &loop : loops) loop.changes = true;
                if (first_escape >= 0) possible = false;
                continue;
            }
            const bool loop = s.kind == "for" || s.kind == "while";
            // The condition of a while is read again after each round.
            if (s.kind == "while") loops.push_back({});
            if (s.kind != "for" || t.size() != 1 || t[0] != name) look(t,0);
            if (s.kind == "for") loops.push_back({});
            scan(s.yes,0);
            scan(s.no,0);
            if (loop) {
                if (loops.back().changes && loops.back().escapes) possible = false;
                loops.pop_back();
            }
        }
    }
};
void mark_sharing(vector<Stmt> &body, const Program &p) {
    for (size_t at=0; at<body.size(); ++at) {
        Stmt &s = body[at];
        s.alone = false;
        mark_sharing(s.yes,p);
        mark_sharing(s.no,p);
    }
    for (size_t at=0; at<body.size(); ++at) {
        if (body[at].kind != "var" || !Sharing::created(Sharing::split(body[at].expr))) continue;
        Sharing sharing{p,body[at].name};
        sharing.scan(body,at+1);
        if (sharing.possible) for (Stmt *s : sharing.changes) s->alone = true;
    }
}
// The line of the let that gives a name its value before a later line, or 0.
int binding(const vector<Stmt> &body, const string &name, int before) {
    int found = 0;
    for (const auto &s : body) {
        if (s.line >= before) break;
        if (s.kind == "let" && s.name == name) found = s.line;
        for (const auto *inner : {&s.yes, &s.no}) if (int line = binding(*inner,name,before)) found = line;
    }
    return found;
}
// Values do not change in place. Write set r.price = 2 as set r = Item(r, price: 2),
// and set m[key] = 2 as set m = put(m, key, 2).
void suggest_set(const Stmt &s, const Env &env, Unit &u, Program &p) {
    auto known = env.find(s.name);
    if (known != env.end() && known->second == "?{}" && s.part[0] == '[' && s.part.back() == ']' && !s.expr.empty()) {
        // The key and the value show the type of the map.
        try {
            const string key = Expression(trim(s.part.substr(1,s.part.size()-2)),s.line,env,u,p).evaluate().type;
            settle(u,s.name,"{}",key + ", " + Expression(s.expr,s.line,env,u,p).evaluate().type);
        } catch (const SourceError &) {}
        return;
    }
    if (known == env.end() || fixes.count(s.line) || !has_problem(s.line,s.line) || s.expr.empty()) return;
    const string &type = known->second;
    string now;
    if (s.part[0] == '.' && p.records.count(type)) {
        const string field = trim(s.part.substr(1));
        if (has_field(p,type,field,"")) now = type + "(" + s.name + ", " + field + ": " + s.expr + ")";
    } else if (s.part[0] == '[' && s.part.back() == ']' && map_type(type))
        now = "put(" + s.name + ", " + trim(s.part.substr(1,s.part.size()-2)) + ", " + s.expr + ")";
    if (now.empty()) return;
    const Fix fix = statement_fix(s.line,"set " + s.name + " = " + now);
    if (fix.line) fixes[s.line] = fix;
}
string compile_block(vector<Stmt> &body, Env env, Unit &u, Program &p,
                     bool &returned, int depth, std::set<string> mutable_vars = {}) {
    string code, pad(depth * 4,' ');
    returned = false;
    const size_t known = problems.size() + skipped.size();
    for (size_t at = 0; at < body.size(); ++at) {
        if (returned) {
            // After a mistake the statement before may not be what was meant.
            const bool added = !u.test.empty() && body[at].line == u.end; // The end of a test.
            if (!added && !u.cut && !body[at].broken && !body[at-1].broken && problems.size() + skipped.size() == known) report(body[at].line,readable(body[at].line,"unreachable statement"));
            return code;
        }
        try {
            if (body[at].broken && body[at].kind == "set" && !body[at].part.empty()) suggest_set(body[at],env,u,p);
            if (body[at].broken || has_problem(body[at].line,body[at].line)) give_up(body[at].line);
            const bool checks = body[at].kind == "check";
            if (checks || tries(body[at])) {
                auto steps = checks ? expand_check(body[at],env,u,p) : expand_try(body[at],env,u,p);
                body.erase(body.begin() + static_cast<std::ptrdiff_t>(at));
                body.insert(body.begin() + static_cast<std::ptrdiff_t>(at),steps.begin(),steps.end());
            }
            auto &s = body[at];
            if (s.kind == "set" && !s.name.empty() && !env.count(s.name)) fail(s.line,s.name + " has no value yet, use let or var",swapped(s.line,"set " + s.name,"let " + s.name,false));
            // xs + [value] has an exact form here.
            const string joins = s.name + " + [";
            if (s.kind == "set" && s.expr.rfind(joins,0) == 0 && s.expr.back() == ']' && env.count(s.name) && (env.at(s.name) == "?[]" || list_type(env.at(s.name))))
                fail(s.line,"lists are not joined with +, use append",swapped(s.line,s.expr,"append(" + s.name + ", " + trim(s.expr.substr(joins.size(),s.expr.size()-joins.size()-1)) + ")"));
            if (s.kind == "return" && u.untyped.count(s.expr) && list_type(u.output)) settle(u,s.expr,"[]",element_type(u.output));
            if (s.kind == "return" && u.untyped.count(s.expr) && map_type(u.output)) settle(u,s.expr,"{}",u.output.substr(4,u.output.size()-5));
            Expression expression(s.expr,s.line,env,u,p);
            Value v = expression.statement(s);
            p.used_types.insert(v.type);
            track_type(u,v.type,p);
            if (s.kind == "let" || s.kind == "var") {
                if (env.count(s.name)) fail(s.line,"duplicate value " + s.name,swapped(s.line,s.kind + " " + s.name,"set " + s.name,false));
                env[s.name] = v.type;
                if (s.kind == "var") mutable_vars.insert(s.name);
                code += pad + ctype(v.type) + " v_" + s.name + " = " + v.code + ";\n";
            } else if (s.kind == "set") {
                if (!mutable_vars.count(s.name)) {
                    const int first = binding(u.body,s.name,s.line);
                    const Fix fix = first ? swapped(first,"let " + s.name,"var " + s.name) : Fix{};
                    if (fix.line) fail_at(fix,s.name + " is changed below, so it must be a var",s.line);
                    fail(s.line,s.name + " is an input or loop value and cannot be set, give a var another name");
                }
                if (env.at(s.name).empty() || env.at(s.name)[0] == '?') give_up(s.line);
                if (!compatible(v.type,env.at(s.name))) fail(s.line,"cannot assign " + v.type + " to " + env.at(s.name),expression.as_text({0,expression.tokens.size()-1},v.type,env.at(s.name)));
                code += pad + "v_" + s.name + " = " + v.code + ";\n";
            } else if (s.kind == "do") {
                if (!expression.effects) fail(s.line,"do needs a call that uses a capability, this expression has no effect");
                auto record = p.records.find(v.type);
                if (record != p.records.end())
                    for (const auto &field : record->second.fields)
                        if (field.first == "ok" && field.second == "Bool")
                            fail(s.line,"do would ignore a possible failure, use do try to return it or let to check ok",
                                 has_field(p,u.output,"ok","Bool") && has_field(p,u.output,"error","Text") ? swapped(s.line,"do " + s.expr,"do try " + s.expr) : Fix{});
                code += pad + "(void)(" + v.code + ");\n";
            } else if (s.kind == "return") {
                if (!compatible(v.type,u.output)) fail(s.line,"expected " + u.output + ", got " + v.type,expression.as_text({0,expression.tokens.size()-1},v.type,u.output));
                if (v.again) {
                    // Start over instead of calling, so that the stack does not grow.
                    string values, copies;
                    for (size_t i = 0; i < u.inputs.size(); ++i) {
                        string id = std::to_string(p.temp_id++);
                        values += ctype(u.inputs[i].second) + " g_next_" + id + " = " + v.inputs[i] + "; ";
                        copies += "v_" + u.inputs[i].first + " = g_next_" + id + "; ";
                    }
                    code += pad + "{ " + values + copies + "goto g_again; }\n";
                    u.repeats = true;
                } else code += pad + "return " + v.code + ";\n";
                returned = true;
            } else if (s.kind == "for") {
                if (!list_type(v.type)) fail(s.line,map_type(v.type) ? "for requires a List, use keys(map)" : v.type == "Text" ? "for requires a List, use Characters from std/text.nave" : "for requires a List",
                    map_type(v.type) ? swapped(s.line," in " + s.expr," in keys(" + s.expr + ")") : v.type == "Text" ? swapped(s.line," in " + s.expr," in " + expression.library("text","Characters") + "(" + s.expr + ")") : Fix{});
                if (env.count(s.name)) fail(s.line,"duplicate value " + s.name);
                string elem = element_type(v.type), id = std::to_string(p.temp_id++);
                string collection = "g_tmp_list_" + id, index = "g_tmp_index_" + id;
                auto inner = env;
                inner[s.name] = elem;
                bool ignored;
                string loop = compile_block(s.yes,inner,u,p,ignored,depth+2,mutable_vars);
                if (v.counts) {
                    // Count instead of making a list of the numbers.
                    checked.insert(s.line);
                    code += pad + "for (long long v_" + s.name + " = " + v.inputs[0] + ", " + collection + " = " + v.inputs[1] + "; v_" + s.name + " < " + collection + "; ++v_" + s.name + ") {\n" + loop + pad + "}\n";
                    continue;
                }
                code += pad + "{\n" + pad + "    " + ctype(v.type) + " " + collection + " = " + v.code + ";\n";
                code += pad + "    for (long long " + index + " = 0; " + index + " < " + collection + ".len; ++" + index + ") {\n";
                code += pad + "        " + ctype(elem) + " v_" + s.name + " = n_at_" + mangle(v.type) + "(" + collection + ", " + index + ");\n";
                code += loop + pad + "    }\n" + pad + "}\n";
            } else {
                if (v.type != "Bool") {
                    const string test = v.type == "Text" ? s.expr + " != \"\"" : v.type == "Int" ? s.expr + " != 0" : list_type(v.type) || map_type(v.type) ? "size(" + s.expr + ") > 0" : "";
                    fail(s.line,s.kind + " requires Bool, got " + v.type,test.empty() ? Fix{} : swapped(s.line,s.kind + " " + s.expr,s.kind + " " + test,false));
                }
                bool a, b;
                if (s.kind == "while") {
                    code += pad + "while (" + v.code + ") {\n" + compile_block(s.yes,env,u,p,a,depth+1,mutable_vars) + pad + "}\n";
                    returned = s.expr == "true"; // Only a return ends it.
                    checked.insert(s.line);
                    continue;
                }
                string yes = compile_block(s.yes,env,u,p,a,depth+1,mutable_vars);
                string no = compile_block(s.no,env,u,p,b,depth+1,mutable_vars);
                code += pad + "if (" + v.code + ") {\n" + yes + pad + "} else {\n" + no + pad + "}\n";
                returned = a && b;
            }
            checked.insert(body[at].line);
        } catch (const SourceError &e) {
            // Go on with the next statement. A value without a type stands for one that is not known.
            report(e);
            const Stmt &s = body[at];
            bool a = false, b = false;
            auto inner = env;
            if (s.kind == "for") inner.insert({s.name,""});
            compile_block(body[at].yes,inner,u,p,a,depth+1,mutable_vars);
            compile_block(body[at].no,env,u,p,b,depth+1,mutable_vars);
            if (s.kind == "return") returned = true;
            if (s.kind == "if") returned = a && b;
            const string form = s.kind == "let" || s.kind == "var" ? untyped_value(s.expr) : "";
            if (!form.empty() && !env.count(s.name)) u.untyped[s.name] = s.line;
            if ((s.kind == "let" || s.kind == "var" || s.kind == "set") && !s.name.empty() && env.insert({s.name,form.empty() ? "" : "?" + form}).second && s.kind != "let") mutable_vars.insert(s.name);
        }
    }
    return code;
}
#include "heap.hpp"
#include "c_runtime.hpp"

struct Mention { string name; bool called; };
// Names in a line outside text literals, except fields after a dot and names
// before a colon.
vector<Mention> mentions(const string &text) {
    vector<Mention> found;
    for (size_t i=0; i<text.size();) {
        if (text[i] == '"') {
            for (++i; i < text.size() && text[i] != '"'; ++i) if (text[i] == '\\') ++i;
            ++i;
        } else if (ident_start(text[i])) {
            size_t start = i++;
            while (i < text.size() && ident_char(text[i])) ++i;
            size_t next = i;
            while (next < text.size() && std::isspace(static_cast<unsigned char>(text[next]))) ++next;
            bool label = next < text.size() && text[next] == ':';
            if (!label && (!start || text[start-1] != '.'))
                found.push_back({text.substr(start,i-start),next < text.size() && text[next] == '('});
        } else ++i;
    }
    return found;
}
// Dependencies of a unit that was not checked to its end, read from its text.
void scan_dependencies(Program &p, Unit &u) {
    for (const auto &line : p.lines) {
        if (line.number <= u.line || line.number > u.end) continue;
        for (const auto &mention : mentions(line.text)) {
            if (mention.called && p.units.count(mention.name)) u.deps.insert(mention.name);
            if (p.records.count(mention.name)) track_type(u,mention.name,p);
        }
    }
}
// Generate C code. Mistakes are added to problems.
string external_code(const Unit &u, const string &signature) {
    string types, args;
    for (const auto &input : u.inputs) {
        types += (types.empty() ? "" : ", ") + ctype(input.second);
        args += list_type(input.second) ? ", (n_span){v_" + input.first + ".len, (long long *)(void *)v_" + input.first + ".data}" : ", v_" + input.first;
    }
    if (u.code.kind.empty() && list_type(u.output))
        return signature + " {\n    n_span out = n_op_" + u.code.symbol + "(&n_runtime" + args + ");\n    "
             + ctype(u.output) + " list; list.len = out.length; list.data = (void *)out.data; return list;\n}\n\n";
    if (u.code.kind.empty())
        return signature + " {\n    return n_op_" + u.code.symbol + "(&n_runtime" + args + ");\n}\n\n";
    static const std::map<string,string> results = {{"int","int"},{"unsigned","unsigned"},{"long","long long"},
        {"double","double"},{"text","const char *"},{"void","void"}};
    string call = "n_ext_" + u.name + "(" + (args.empty() ? "" : args.substr(2)) + ")";
    if (u.code.kind == "text") call = "n_op_adopt_text(&n_runtime, " + call + ")";
    if (u.output == "Bool" && u.code.kind == "int") call += " != 0";
    return "extern " + results.at(u.code.kind) + " n_ext_" + u.name + "(" + (types.empty() ? "void" : types)
         + ") __asm__(\"" + u.code.symbol + "\");\n" + signature + " {\n    "
         + (u.code.kind == "void" ? call + "; return 1" : "return " + call) + ";\n}\n\n";
}
// The uses line with the capabilities that the unit needs, or nothing.
Fix unused_capability(const Unit &u) {
    Unit wanted;
    for (const auto &name : u.uses) if (u.used.count(name)) wanted.uses.push_back(name);
    return wanted.uses.empty() ? Fix{u.uses_line,{}} : statement_fix(u.uses_line,trim(uses_text(wanted)));
}
bool library_line(const Program &p, int line) {
    std::error_code error;
    return !library_dir.empty() && p.modules.files[p.modules.owners.at(static_cast<size_t>(line)-1)].path.parent_path() == fs::weakly_canonical(library_dir,error);
}
// Say for which type a copy of a generic unit has mistakes. Those in the library are shown at the call.
void explain_copy(const Program &p, const Unit &u, const std::map<int,string> &before) {
    string types;
    for (const auto &type : u.types) types += (types.empty() ? "" : " and ") + type.first + " as " + readable(u.called_line ? u.called_line : u.line,type.second);
    vector<int> added;
    for (auto it=problems.lower_bound(u.line); it != problems.end() && it->first <= u.end; ++it) if (!before.count(it->first)) added.push_back(it->first);
    if (added.empty() || !u.called_line) return;
    if (!library_line(p,u.line)) {
        for (int line : added) problems[line] += " (with " + types + " in the call on line " + source_location(u.called_line) + ")";
        return;
    }
    const string message = problems[added[0]];
    for (int line : added) { problems.erase(line); fixes.erase(line); }
    report(u.called_line,p.units.at(u.original).name + " cannot have " + types + ": " + message);
    problems[u.called_line] = readable(u.called_line,problems[u.called_line]);
    checked.erase(u.called_line);
}
string compile(Program &p) {
    string declarations, bodies;
    bool external = false;
    int parts = 0;
    // Checking a unit can add generated units to the end.
    bool unused = true;
    for (size_t at=0; at<p.order.size() || unused; ++at) {
        if (at == p.order.size()) {
            // Generic units without a call are checked with Int.
            unused = false;
            std::set<string> called;
            for (const auto &item : p.units) called.insert(item.second.original);
            for (const auto &item : vector<string>(p.order)) {
                const Unit &u = p.units.at(item);
                if (u.variables.empty() || called.count(item) || u.broken || library_line(p,u.line)) continue;
                std::map<string,string> types;
                for (const auto &variable : u.variables) types[variable] = "Int";
                p.with(item,types,0);
            }
            if (at == p.order.size()) break;
        }
        const string name = p.order[at];
        Unit &u = p.units.at(name);
        if (!u.variables.empty()) { // Only its copies are compiled.
            u.deps.clear();
            u.type_deps.clear();
            for (const auto &input : u.inputs) track_type(u,input.second,p);
            track_type(u,u.output,p);
            scan_dependencies(p,u);
            continue;
        }
        u.deps.clear();
        u.implied.clear();
        u.type_deps.clear();
        u.untyped.clear();
        u.needs_runtime = u.external;
        u.used.clear();
        track_type(u,u.output,p);
        for (const auto &input : u.inputs) track_type(u,input.second,p);
        string params;
        Env env;
        for (const auto &input : u.inputs) {
            if (!params.empty()) params += ", ";
            params += ctype(input.second) + " v_" + input.first;
            env[input.first] = input.second;
        }
        if (params.empty()) params = "void";
        // A mistake in the body does not hide others, but generated units stand on the line of their caller.
        if (u.broken || (u.generated && has_problem(u.line,u.end))) {
            u.failed = true;
            scan_dependencies(p,u);
            continue;
        }
        string signature = ctype(u.output) + " u_" + name + "(" + params + ")";
        if (u.external) {
            if (has_problem(u.line,u.end)) { u.failed = true; continue; }
            if (u.code.kind.empty() && (u.code.symbol == "json_nodes" || u.code.symbol == "json_places")) {
                string type = element_type(u.code.symbol == "json_nodes" ? u.output : u.inputs[0].second);
                vector<string> types;
                for (const auto &field : p.records.at(type).fields) types.push_back(field.second);
                if (types != vector<string>{"Text","Text","Text","Int"}) { report(SourceError(u.line,u.code.symbol + " needs a record of three Texts and an Int")); continue; }
            }
            declarations += signature + ";\n";
            bodies += external_code(u,signature);
            external = true;
            parts |= operation_part(u);
            continue;
        }
        bool returned;
        string body;
        size_t known = problems.size() + skipped.size();
        const std::map<int,string> before = u.original.empty() ? std::map<int,string>{} : problems;
        try {
            mark_sharing(u.body,p);
            body = compile_block(u.body,env,u,p,returned,1);
            if (u.cut || problems.size() + skipped.size() != known || has_problem(u.line,u.end)) {
                u.failed = true;
                scan_dependencies(p,u);
                if (!u.original.empty()) explain_copy(p,u,before);
                continue;
            }
            if (!returned) fail(u.line,name + " does not return on every path");
            if (u.test.empty() && !u.generated) for (const auto &capability : u.uses)
                if (!u.used.count(capability)) fail(u.uses_line,name + " declares " + capability + " but calls nothing that uses it",unused_capability(u));
        } catch (const SourceError &e) {
            report(e);
            u.failed = true;
            scan_dependencies(p,u);
            continue;
        }
        if (!u.test.empty() && !p.units.count("__nave_tests")) continue; // Only checked.
        declarations += signature + ";\n";
        bodies += signature + " {\n" + (u.repeats ? "g_again:;\n" : "") + body + "}\n\n";
    }
    if (!problems.empty()) return "";
    for (const auto &item : p.units)
        if (item.second.failed) throw Error("internal error: a mistake in " + item.first + " was not reported");
    TypeEmitter types{p};
    try {
        return types.emit_all() + "\n" + (external ? operations_source() : "") + (parts & 1 ? network_source() + crypto_source() : "") + (parts & 2 ? database_source() : "") + declarations + "\n" + bodies;
    } catch (const SourceError &e) {
        report(e);
        return "";
    }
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
string uses_json(const Unit &u) {
    string text;
    for (const auto &name : u.uses) text += (text.empty() ? "" : ",") + json_string(name);
    return text.empty() ? "" : ",\"capabilities\":[" + text + "]";
}
// One line per unit, without the standard library, as an overview of a program.
void overview(const Program &p) {
    size_t shown = p.modules.files.size();
    std::map<size_t,vector<string>> units;
    for (const auto &item : p.order)
        if (!p.units.at(item).generated && p.units.at(item).test.empty()) units[p.modules.owners.at(p.units.at(item).line-1)].push_back(item);
    for (const auto &entry : units) {
        const Module &module = p.modules.files[entry.first];
        if (entry.first && module.path.parent_path().filename() == "std") continue;
        std::cout << (shown == p.modules.files.size() ? "" : "\n") << "# " << module.display << "\n";
        shown = entry.first;
        for (const auto &item : entry.second) {
            const Unit &u = p.units.at(item);
            std::cout << p.modules.local_name(entry.first,item) << "(";
            for (size_t i=0; i<u.inputs.size(); ++i)
                std::cout << (i ? ", " : "") << u.inputs[i].first << ": " << p.modules.local_type(entry.first,u.inputs[i].second);
            std::cout << ") " << uses_text(u) << "out " << p.modules.local_type(entry.first,u.output) << "\n";
        }
    }
}
void context(const Program &p, string name, bool deps, bool source, bool json, bool compact) {
    vector<string> names;
    for (const auto &item : name.empty() ? p.order : vector<string>{name})
        if (!p.units.at(item).generated && p.units.at(item).test.empty()) names.push_back(item);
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
                string t = inner_type(field.second);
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
            std::cout << "}" << uses_json(u) << ",\"output\":" << json_string(p.modules.display_type(u.output)) << ",\"dependencies\":[";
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
            if (!u.uses.empty()) std::cout << trim(uses_text(u)) << "\n";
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
bool calls(const string &text, const string &name) {
    for (const auto &mention : mentions(text)) if (mention.called && mention.name == name) return true;
    return false;
}
// Files that import the module but are not part of this program. They may use the
// declaration too. Searches the directory that contains all loaded modules.
vector<string> outside_importers(const Program &p, size_t owner, bool &complete) {
    fs::path top = p.modules.root_dir;
    for (const auto &file : p.modules.files)
        while (file.path.lexically_relative(top).generic_string().rfind("..",0) == 0) top = top.parent_path();
    vector<string> found;
    const fs::path &target = p.modules.files[owner].path;
    size_t entries = 0;
    std::error_code error;
    fs::recursive_directory_iterator it(top,fs::directory_options::skip_permission_denied,error), end;
    for (; !error && it != end; it.increment(error)) {
        if (++entries > 5000) { complete = false; break; }
        const fs::path &path = it->path();
        std::error_code ignored;
        if (it->is_directory(ignored)) {
            if (path.filename().string()[0] == '.') it.disable_recursion_pending();
            continue;
        }
        if (path.extension() != ".nave" || p.modules.by_path.count(fs::weakly_canonical(path,ignored).string())) continue;
        std::ifstream input(path);
        string line;
        while (std::getline(input,line)) {
            line = trim(strip_comment(line));
            if (line.empty()) continue;
            if (line.rfind("import ",0) != 0) break;
            auto from = line.find('"'), to = line.find('"',from+1);
            if (from == string::npos || to == string::npos) continue;
            if (fs::weakly_canonical(path.parent_path() / line.substr(from+1,to-from-1),ignored) != target) continue;
            found.push_back(p.modules.message_path(path));
            break;
        }
    }
    if (error) complete = false;
    std::sort(found.begin(),found.end());
    return found;
}
struct Use { string owner; int line; };
// What an edit context is about: a unit, a record or a field of a record. Units
// with the same name and the same source in several files are one focus.
struct Focus { vector<string> names; string field; };
// What was printed for earlier names of the same command.
struct Shown { std::set<string> types, units; bool any = false; size_t around = 0; };
// Whether uses are shown as lines, as the whole units around them, or as units when
// these are short enough.
enum class Around { lines, units, fitting };

// Calls each(start,end) for every text and number in a source.
template <class Each> void literals(const string &text, Each each) {
    for (size_t i=0; i<text.size();) {
        size_t start = i;
        if (text[i] == '"') {
            for (++i; i < text.size() && text[i] != '"'; ++i) if (text[i] == '\\') ++i;
            i = std::min(i+1,text.size());
            each(start,i);
        } else if (ident_start(text[i])) {
            while (i < text.size() && ident_char(text[i])) ++i;
        } else if (std::isdigit(static_cast<unsigned char>(text[i]))) {
            while (i < text.size() && (std::isdigit(static_cast<unsigned char>(text[i])) || (text[i] == '.' && i+1 < text.size() && std::isdigit(static_cast<unsigned char>(text[i+1]))))) ++i;
            each(start,i);
        } else ++i;
    }
}
string without_literals(const string &text) {
    string out;
    size_t from = 0;
    literals(text,[&](size_t start, size_t end) { out += text.substr(from,start-from) + "_"; from = end; });
    return out + text.substr(from);
}
// One text for several that only differ in literals, with _ where they do.
string merged(const vector<string> &texts) {
    vector<vector<string>> values;
    for (const auto &text : texts) {
        values.push_back({});
        literals(text,[&](size_t start, size_t end) { values.back().push_back(text.substr(start,end-start)); });
    }
    string out;
    size_t from = 0, at = 0;
    literals(texts[0],[&](size_t start, size_t end) {
        bool same = std::all_of(values.begin(),values.end(),[&](const auto &item) { return item[at] == values[0][at]; });
        out += texts[0].substr(from,start-from) + (same ? values[0][at] : "_");
        from = end;
        ++at;
    });
    return out + texts[0].substr(from);
}
// Places as file:line. A file without a directory is in the one named before it.
string short_places(const vector<string> &places) {
    string out, directory;
    for (const auto &place : places) {
        auto slash = place.rfind('/');
        string own = slash == string::npos ? "" : place.substr(0,slash+1);
        bool same = !out.empty() && own == directory && !own.empty();
        out += (out.empty() ? "" : " ") + (same ? place.substr(slash+1) : !out.empty() && own.empty() && !directory.empty() ? "./" + place : place);
        directory = own;
    }
    return out;
}

// Everything needed to change one unit or record. For a unit: its source, the
// contracts it uses, the record types they mention and the lines that call it.
// For a record: its source, the types of its fields and the lines that use it.
void edit_context(const Program &p, const Focus &focus, bool json, Around around, Shown &shown) {
    const string &name = focus.names.front(), &field_name = focus.field;
    const std::set<string> targets(focus.names.begin(),focus.names.end());
    const Unit *unit = p.units.count(name) ? &p.units.at(name) : nullptr;
    const Record *record = unit ? nullptr : &p.records.at(name);
    const int first = unit ? unit->line : record->line, last = unit ? unit->end : record->end;
    size_t owner = p.modules.owners.at(first-1);
    const Module &module = p.modules.files[owner];
    auto place = [&](int line) {
        return p.modules.files[p.modules.owners.at(line-1)].display + ":" + std::to_string(locations.at(line-1).line);
    };
    auto joined = [&](int line) {
        string text;
        for (const auto &comment : leading_comments(p,line)) text += comment + "\n";
        return text;
    };
    auto source_line = [&](int line) { return trim(strip_comment(p.source.at(line-1))); };
    string source;
    for (int line = first; line <= last; ++line) source += (line == first ? "" : "\n") + p.source.at(line-1);

    vector<string> uses, records;
    std::set<string> seen = shown.types;
    seen.insert(name);
    auto add_type = [&](string type) {
        type = inner_type(type);
        if (p.records.count(type) && seen.insert(type).second) records.push_back(type);
    };
    if (unit) {
        for (const auto &type : unit->type_deps) add_type(type);
        for (const auto &dep : unit->deps) {
            if (dep == name) continue;
            uses.push_back(dep);
            for (const auto &input : p.units.at(dep).inputs) add_type(input.second);
            add_type(p.units.at(dep).output);
        }
    } else for (const auto &field : record->fields)
        if (field_name.empty() || field.first == field_name) add_type(field.second);
    for (size_t i=0; i<records.size(); ++i)
        for (const auto &field : p.records.at(records[i]).fields) add_type(field.second);

    // Lines outside the declaration that refer to it.
    vector<Use> callers, created, read, named;
    auto scan = [&](const string &name, const string &user, int from, int to, bool failed) {
        if (targets.count(user)) return;
        const std::set<int> *reads = nullptr;
        const string read_name = field_name.empty() ? name : name + "." + field_name;
        if (record && p.field_lines.count(read_name)) reads = &p.field_lines.at(read_name);
        bool may_read = failed && unit == nullptr && p.units.count(user) && p.units.at(user).type_deps.count(name);
        auto start = std::lower_bound(p.lines.begin(),p.lines.end(),from,
            [](const Line &line, int number) { return line.number < number; });
        for (; start != p.lines.end() && start->number <= to; ++start) {
            const string &text = start->text;
            if (calls(text,name)) { (unit ? callers : created).push_back({user,start->number}); continue; }
            if (unit) continue;
            bool reads_field = reads && reads->count(start->number);
            // A unit with a mistake has no complete types, so match field names.
            if (may_read && !reads_field)
                for (const auto &field : record->fields) {
                    if (!field_name.empty() && field.first != field_name) continue;
                    size_t at = 0;
                    while ((at = text.find("." + field.first,at)) != string::npos) {
                        at += field.first.size() + 1;
                        if (at == text.size() || !ident_char(text[at])) { reads_field = true; break; }
                    }
                }
            if (reads_field) { read.push_back({user,start->number}); continue; }
            if (!field_name.empty()) continue;
            for (const auto &mention : mentions(text))
                if (mention.name == name) { named.push_back({user,start->number}); break; }
        }
    };
    for (const auto &item : p.order) {
        const Unit &u = p.units.at(item);
        if (u.generated) continue;
        for (const auto &target : targets) if (record || u.deps.count(target)) scan(target,item,u.line+1,u.end,u.failed);
    }
    if (record) for (const auto &item : p.records)
        for (const auto &target : targets) scan(target,item.first,item.second.line+1,item.second.end,false);
    // One line can use several units with the same name.
    if (targets.size() > 1) for (auto *list : {&callers,&created,&read,&named}) {
        std::set<int> lines;
        list->erase(std::remove_if(list->begin(),list->end(),[&](const Use &use) { return !lines.insert(use.line).second; }),list->end());
    }

    // Mistakes inside this declaration and its uses matter most. Others are counted.
    vector<int> mistakes;
    std::set<int> related;
    for (const auto *list : {&callers,&created,&read,&named}) for (const auto &use : *list) related.insert(use.line);
    for (const auto &item : problems)
        if ((item.first >= first && item.first <= last) || related.count(item.first)) mistakes.push_back(item.first);
    size_t others = problems.size() - mistakes.size();
    bool complete = true;
    vector<string> outside;
    for (const auto &target : targets) {
        size_t id = p.modules.owners.at((unit ? p.units.at(target).line : p.records.at(target).line)-1);
        if (!p.modules.files[id].exports.count(p.modules.local_name(id,target))) continue;
        for (const auto &file : outside_importers(p,id,complete))
            if (std::find(outside.begin(),outside.end(),file) == outside.end()) outside.push_back(file);
    }

    struct Section { const char *key, *title; const vector<Use> *uses; };
    const vector<Section> sections = unit ? vector<Section>{{"callers","callers",&callers}}
        : vector<Section>{{"created","created by",&created},{"read","fields read by",&read},{"named","named by",&named}};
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
        std::cout << (unit ? "{\"unit\":" : "{\"record\":") << json_string(p.modules.local_name(owner,name))
                  << ",\"location\":" << json_string(place(first)) << ",\"imports\":{";
        size_t i = 0;
        for (const auto &item : module.imports)
            std::cout << (i++ ? "," : "") << json_string(item.first) << ":" << json_string(p.modules.files[item.second].display);
        std::cout << "}" << comment(first) << ",\"source\":" << json_string(source) << ",\"problems\":[";
        i = 0;
        for (int line : mistakes)
            std::cout << (i++ ? "," : "") << "{\"location\":" << json_string(place(line))
                      << ",\"message\":" << json_string(problems.at(line)) << "}";
        std::cout << "],\"other_problems\":" << others;
        if (unit) {
            std::cout << ",\"uses\":[";
            i = 0;
            for (const auto &dep : uses) {
                const Unit &u = p.units.at(dep);
                std::cout << (i++ ? "," : "") << "{\"unit\":" << json_string(p.modules.local_name(owner,dep))
                          << ",\"inputs\":" << fields(u.inputs) << uses_json(u)
                          << ",\"output\":" << json_string(p.modules.local_type(owner,u.output)) << comment(u.line) << "}";
            }
            std::cout << "]";
        }
        std::cout << ",\"types\":[";
        i = 0;
        for (const auto &type : records) {
            const Record &r = p.records.at(type);
            std::cout << (i++ ? "," : "") << "{\"record\":" << json_string(p.modules.local_name(owner,type))
                      << ",\"fields\":" << fields(r.fields) << comment(r.line) << "}";
        }
        std::cout << "]";
        for (const auto &section : sections) {
            std::cout << ",\"" << section.key << "\":[";
            i = 0;
            for (const auto &use : *section.uses)
                std::cout << (i++ ? "," : "") << (p.units.count(use.owner) ? "{\"unit\":" : "{\"record\":")
                          << json_string(p.modules.display_name(use.owner)) << ",\"location\":" << json_string(place(use.line))
                          << ",\"source\":" << json_string(source_line(use.line)) << "}";
            std::cout << "]";
        }
        std::cout << ",\"not_searched\":[";
        i = 0;
        for (const auto &file : outside) std::cout << (i++ ? "," : "") << json_string(file);
        std::cout << "],\"search_complete\":" << (complete ? "true" : "false") << "}\n";
        return;
    }
    vector<string> places, sources;
    for (const auto &target : focus.names) {
        places.push_back(place(unit ? p.units.at(target).line : p.records.at(target).line));
        sources.push_back(unit ? source_for(p,p.units.at(target)) : record_source(p,p.records.at(target)));
    }
    std::cout << (shown.any ? "\n" : "") << "# edit " << short_places(places) << "\n";
    shown.any = true;
    if (!module.imports.empty()) {
        std::cout << "# imports";
        for (const auto &item : module.imports)
            std::cout << " " << item.first << "=" << p.modules.files[item.second].display;
        std::cout << "\n";
    }
    if (field_name.empty()) std::cout << joined(first) << merged(sources) << "\n";
    else for (const auto &field : record->fields)
        if (field.first == field_name)
            std::cout << "record " << p.modules.local_name(owner,name) << ", field " << field.first << ": " << p.modules.local_type(owner,field.second) << "\n";
    if (!problems.empty()) {
        std::cout << "\n# errors\n";
        for (int line : mistakes) std::cout << place(line) << ": " << problems.at(line) << "\n";
        if (others) std::cout << others << (mistakes.empty() ? "" : " more") << (others == 1 ? " error" : " errors") << " in other code, listed by nave check\n";
    }
    if (!uses.empty()) std::cout << "\n# uses\n";
    for (const auto &dep : uses) {
        const Unit &u = p.units.at(dep);
        std::cout << joined(u.line) << p.modules.local_name(owner,dep) << "(";
        for (size_t i=0; i<u.inputs.size(); ++i)
            std::cout << (i ? ", " : "") << u.inputs[i].first << ": " << p.modules.local_type(owner,u.inputs[i].second);
        std::cout << ") " << uses_text(u) << "out " << (u.output.empty() ? "unknown" : p.modules.local_type(owner,u.output)) << "\n";
    }
    if (!records.empty()) std::cout << "\n# types\n";
    for (const auto &type : records) {
        const Record &r = p.records.at(type);
        shown.types.insert(type);
        // Show a record from the same file as written, so it can be edited.
        string shown = p.modules.local_name(owner,type);
        std::cout << joined(r.line);
        if (p.modules.owners.at(r.line-1) == owner && module.exports.count(shown)) std::cout << "export ";
        std::cout << "record " << shown << "\n";
        for (const auto &field : r.fields)
            std::cout << "    " << field.first << ": " << p.modules.local_type(owner,field.second) << "\n";
        std::cout << "end\n";
    }
    shown.types.insert(targets.begin(),targets.end());
    // The units around the uses, with those that are alike together.
    vector<vector<string>> around_groups;
    vector<string> before;
    size_t around_size = 0;
    {
        std::set<string> seen_users;
        std::map<string,size_t> known;
        for (const auto *list : {&callers,&created,&read}) for (const auto &use : *list) {
            const string &user = use.owner;
            if (!p.units.count(user) || !seen_users.insert(user).second) continue;
            string text = source_for(p,p.units.at(user));
            if (shown.units.count(user)) {
                text = p.modules.local_name(p.modules.owners.at(p.units.at(user).line-1),user);
                if (std::find(before.begin(),before.end(),text) == before.end()) before.push_back(text);
                continue;
            }
            auto added = known.insert({without_literals(text),around_groups.size()});
            if (added.second) { around_groups.push_back({}); around_size += text.size(); }
            around_groups[added.first->second].push_back(user);
        }
    }
    const size_t fitting = 8000, total = 20000, many = 12;
    const bool bodies = around == Around::units || (around == Around::fitting && around_size <= fitting && shown.around + around_size <= total);
    if (bodies) shown.around += around_size;
    // Uses that only differ in their file and literals are shown once.
    auto local = [&](const Use &use) { return p.modules.local_name(p.modules.owners.at(use.line-1),use.owner); };
    for (const auto &section : sections) {
        if (section.uses->empty()) continue;
        if (bodies) continue;
        std::cout << "\n# " << section.title << "\n";
        vector<vector<Use>> groups;
        std::map<string,size_t> known;
        for (const auto &use : *section.uses) {
            string key = local(use) + ":" + without_literals(source_line(use.line));
            auto added = known.insert({key,groups.size()});
            if (added.second) groups.push_back({});
            groups[added.first->second].push_back(use);
        }
        // A large record is mostly asked for to add a field. Its other uses are counted.
        if (around != Around::units && section.uses == &read && field_name.empty() && groups.size() > many) {
            for (const auto &field : record->fields) {
                size_t count = 0;
                for (const auto &target : targets) {
                    auto found = p.field_lines.find(target + "." + field.first);
                    if (found != p.field_lines.end()) count += found->second.size();
                }
                std::cout << field.first << ": " << count << (count == 1 ? " line\n" : " lines\n");
            }
            std::cout << "To see them, ask for a field, such as " << p.modules.local_name(owner,name) << "." << record->fields.front().first << ".\n";
            continue;
        }
        if (around != Around::units && section.uses == &named && groups.size() > many) {
            std::cout << section.uses->size() << " other lines, mostly inputs and outputs of units\n";
            continue;
        }
        for (const auto &group : groups) {
            vector<string> at, lines;
            for (const auto &use : group) { at.push_back(place(use.line)); lines.push_back(source_line(use.line)); }
            if (group.size() == 1) std::cout << at[0] << " " << local(group[0]) << ": " << lines[0] << "\n";
            else std::cout << local(group[0]) << ": " << merged(lines) << "\n    " << short_places(at) << "\n";
        }
    }
    if (bodies) {
        if (!around_groups.empty()) std::cout << "\n# used in\n";
        for (const auto &group : around_groups) {
            vector<string> at, texts;
            for (const auto &user : group) {
                shown.units.insert(user);
                at.push_back(place(p.units.at(user).line)); texts.push_back(source_for(p,p.units.at(user))); }
            std::cout << "# " << short_places(at) << "\n" << merged(texts) << "\n";
        }
        if (!before.empty()) {
            std::cout << "\n# also used in units shown above:";
            for (const auto &item : before) std::cout << " " << item;
            std::cout << "\n";
        }
    }
    if (!outside.empty()) {
        std::cout << "\n# also imported by, add with --also to search\n";
        const size_t limit = 5;
        for (size_t i=0; i<outside.size() && i<limit; ++i) std::cout << outside[i] << "\n";
        if (outside.size() > limit) std::cout << "and " << outside.size() - limit << " more\n";
    }
    if (!complete) std::cout << "\n# other programs were not fully searched\n";
}

#include "native_x64.hpp"

#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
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
// Become a program, so that whoever stops this process stops the program. Only returns when that is not possible.
// The program is opened first, and place is removed if it is not empty.
void become([[maybe_unused]] const fs::path &exe, [[maybe_unused]] const vector<string> &values, [[maybe_unused]] const fs::path &place) {
#ifdef __linux__
    const int file = open(exe.c_str(),O_RDONLY | O_CLOEXEC);
    if (file < 0) return;
    string name = exe.string();
    vector<char *> arguments{name.data()};
    vector<string> copies = values;
    for (auto &value : copies) arguments.push_back(value.data());
    arguments.push_back(nullptr);
    std::cout.flush();
    std::error_code ignored;
    if (!place.empty()) fs::remove_all(place,ignored);
    fexecve(file,arguments.data(),environ);
    if (!place.empty()) throw Error(string("cannot start the program: ") + std::strerror(errno));
    close(file);
#endif
}
int process_id() {
#ifdef _WIN32
    return _getpid();
#else
    return getpid();
#endif
}
struct TempDir {
    fs::path path;
    TempDir() {
#ifndef _WIN32
        // Only this user may look into it.
        string pattern = (fs::temp_directory_path() / "nave-XXXXXX").string();
        if (!mkdtemp(pattern.data())) throw Error("cannot create temporary directory");
        path = pattern;
#else
        auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
        auto pid = _getpid();
        for (int i = 0; i < 100; ++i) {
            path = fs::temp_directory_path() / ("nave-" + std::to_string(pid) + "-" +
                   std::to_string(tick) + "-" + std::to_string(i));
            if (fs::create_directory(path)) return;
        }
        throw Error("cannot create temporary directory");
#endif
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
    throw Error("cannot locate the compiler");
}
// The library is next to the compiler, in the repository, or installed in lib/nave.
void find_library(const string &argv0) {
    try {
        fs::path bin = fs::canonical(compiler_path(argv0)).parent_path();
        for (const char *place : {"std","../std","../lib/nave/std"})
            if (fs::exists(bin / place / "core.nave")) { library_dir = fs::canonical(bin / place); return; }
    } catch (const std::exception &) {} // Imports then only find files beside the program.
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
// Programs built by nave run are kept in a private directory of the user, so that
// running one again without changes needs no compiling. Each file is an executable
// followed by what it was built from, which must still be the same in full.
class RunCache {
    fs::path file;
    string options;
    bool usable = false;
    static constexpr size_t limit = 50;
    static constexpr const char *mark = "nave-run-2";

    static string field(const string &text) { return std::to_string(text.size()) + ":" + text; }
    static bool next(const string &data, size_t &at, string &value) {
        size_t size = 0, digits = 0;
        for (; at < data.size() && data[at] >= '0' && data[at] <= '9' && digits < 12; ++digits) size = size * 10 + (data[at++] - '0');
        if (!digits || at >= data.size() || data[at++] != ':' || size > data.size() - at) return false;
        value = data.substr(at,size);
        at += size;
        return true;
    }
    static bool read(const fs::path &path, string &text) {
        std::ifstream in(path,std::ios::binary);
        if (!in) return false;
        std::ostringstream all;
        all << in.rdbuf();
        text = all.str();
        return !in.bad();
    }
public:
    // The directory, or an empty path when nothing can be stored.
    static fs::path place() {
#ifndef _WIN32
        try {
            const char *own = std::getenv("NAVE_CACHE"), *shared = std::getenv("XDG_CACHE_HOME"), *home = std::getenv("HOME");
            fs::path directory;
            if (own) directory = own;
            else if (shared && *shared) directory = fs::path(shared) / "nave";
            else if (home && *home) directory = fs::path(home) / ".cache" / "nave";
            if (!directory.is_absolute()) return {};
            fs::create_directories(directory.parent_path());
            mkdir(directory.c_str(),0700);
            struct stat info;
            // Nobody else may be able to put a program here.
            if (lstat(directory.c_str(),&info) || !S_ISDIR(info.st_mode) || info.st_uid != geteuid() || info.st_mode & 022) return {};
            return directory;
        } catch (const std::exception &) {}
#endif
        return {};
    }
    RunCache(const string &path, const string &argv0, const string &choices) {
#ifndef _WIN32
        try {
            const fs::path directory = place();
            if (directory.empty()) return;
            options = field(mark) + field(file_fingerprint(compiler_path(argv0))) + field(fs::current_path().string()) + field(path) + field(choices);
            Fingerprint name;
            name.add(fs::current_path().string()); name.add(path); name.add(choices);
            file = directory / (name.str() + ".run");
            usable = true;
        } catch (const std::exception &) {}
#else
        (void)path; (void)argv0; (void)choices;
#endif
    }
    // The stored program, or an empty path when it has to be built.
    fs::path find() const {
#ifndef _WIN32
        string data;
        if (!usable || !read(file,data) || data.size() < 20) return {};
        size_t at = 0, size = 0;
        for (size_t i=data.size()-20; i<data.size(); ++i) {
            if (data[i] < '0' || data[i] > '9') return {};
            size = size * 10 + (data[i] - '0');
        }
        if (size > data.size() - 20) return {};
        string inputs = data.substr(data.size()-20-size,size);
        if (inputs.compare(0,options.size(),options) != 0) return {};
        at = options.size();
        string kind, first, second, now;
        try {
            while (at < inputs.size()) {
                if (!next(inputs,at,kind) || !next(inputs,at,first) || !next(inputs,at,second)) return {};
                if (kind == "none" ? fs::exists(first) : kind == "path" ? fs::weakly_canonical(first).string() != second : !read(first,now) || now != second) return {};
            }
        } catch (const std::exception &) { return {}; }
        if (access(file.c_str(),X_OK)) return {};
        std::error_code ignored;
        fs::last_write_time(file,fs::file_time_type::clock::now(),ignored);
        return file;
#else
        return {};
#endif
    }
    void save(const Program &p, const fs::path &program) const {
#ifndef _WIN32
        if (!usable) return;
        fs::path part = file.string() + "." + std::to_string(getpid()) + ".part";
        std::error_code ignored;
        try {
            string data, inputs = options;
            if (!read(program,data)) return;
            for (const auto &item : p.modules.missing) inputs += field("none") + field(item) + field("");
            for (const auto &item : p.modules.requests) inputs += field("path") + field(item.first) + field(item.second);
            for (const auto &module : p.modules.files) inputs += field("file") + field(module.path.string()) + field(module.text);
            string size = std::to_string(inputs.size());
            {
                std::ofstream out(part,std::ios::binary | std::ios::trunc);
                out << data << inputs << string(20-size.size(),'0') << size;
                out.close();
                if (!out) { fs::remove(part,ignored); return; }
            }
            fs::permissions(part,fs::perms::owner_all);
            fs::rename(part,file);
            vector<std::pair<fs::file_time_type,fs::path>> stored;
            for (const auto &entry : fs::directory_iterator(file.parent_path()))
                if (entry.path().extension() == ".run") stored.push_back({entry.last_write_time(),entry.path()});
            std::sort(stored.begin(),stored.end());
            for (size_t i=0; i+limit < stored.size(); ++i) fs::remove(stored[i].second,ignored);
        } catch (const std::exception &) { fs::remove(part,ignored); }
#else
        (void)p; (void)program;
#endif
    }
};
string executable_source(const string &code, const Unit &entry) {
    string s = "#define _GNU_SOURCE\n#include <stdio.h>\n#include <stdlib.h>\n#include <errno.h>\n#include <string.h>\n";
    s += code + "\nint main(int argc, char **argv) {\nn_start(&n_runtime, __builtin_frame_address(0));\n";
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
    s += "n_print_" + mangle(entry.output) + "(result); putchar(10);\nn_op_finish(&n_runtime);\n";
    return s + "return 0;\n}\n";
}
void build_via_c(const Program &p, const string &source, const fs::path &output, const fs::path &tmp) {
    fs::path c = tmp / "program.c";
    std::ofstream file(c);
    file << source;
    file.close();
    if (!file) throw Error("cannot write temporary C source");
    const char *env = std::getenv("CC");
    string cc = env ? env : "cc";
    string command = shell_arg(cc) + " -std=gnu11 -O2 -w -fwrapv -fno-strict-aliasing " + shell_arg(c.string()) +
                     " -o " + shell_arg(output.string());
    std::set<string> libraries;
    for (const auto &item : p.units) if (!item.second.code.kind.empty()) libraries.insert(item.second.code.library);
    for (const auto &library : libraries) command += " " + shell_arg("-l:" + library);
    if (execute(command)) throw Error("native compilation failed; a GCC/Clang-compatible C compiler is required");
}
// Reject a program whose entry unit declares more than the caller allows.
void check_allowed(const Unit &entry, const string &name, const string &list) {
    std::set<string> allowed;
    std::istringstream items(list);
    for (string item; std::getline(items,item,',');) {
        item = trim(item);
        if (item == "nothing") continue;
        if (std::find(capabilities.begin(),capabilities.end(),item) == capabilities.end())
            throw Error("unknown capability " + item + " in --allow");
        allowed.insert(item);
    }
    for (const auto &capability : entry.uses)
        if (!allowed.count(capability)) throw Error(name + " uses " + capability + ", which --allow does not permit");
}
const char *const version = "0.6.0";
void usage() {
    std::cout << "Nave standalone compiler\n"
              << "  nave --version\n"
              << "  nave check FILE [--fix | --incremental]\n"
              << "  nave edit FILE [--fix] [--test]     Units to replace, add or change on standard input\n"
              << "  nave test FILE [NAME...] [--all] [--backend auto|native|c]\n"
              << "  nave context FILE [--unit NAME] [--deps] [--source] [--json | --compact]\n"
              << "  nave context FILE NAME... [--source | --lines] [--also FILE] [--json]\n"
              << "  nave run FILE [--entry NAME] [--backend auto|native|c] [--allow LIST] [VALUES...]\n"
              << "  nave build FILE -o OUTPUT [--entry NAME] [--backend auto|native|c] [--allow LIST] [--incremental]\n";
}
// The units, records or field that a name given to an edit context means.
vector<Focus> find_focus(const Program &p, const string &name) {
    auto known = [&](const string &item) { return !item.empty() && (p.units.count(item) || p.records.count(item)); };
    auto search = [&](const string &item) {
        vector<string> found;
        string direct = p.modules.select(item);
        if (known(direct)) found.push_back(direct);
        else for (const auto &other : p.modules.elsewhere(item)) {
            string internal = p.modules.select(other);
            if (known(internal)) found.push_back(internal);
        }
        return found;
    };
    vector<string> found = search(name);
    string field;
    auto dot = name.rfind('.');
    if (found.empty() && dot != string::npos) {
        string last = name.substr(dot+1);
        for (const auto &item : search(name.substr(0,dot))) {
            auto record = p.records.find(item);
            if (record == p.records.end()) continue;
            string names;
            for (const auto &entry : record->second.fields) {
                if (entry.first == last) { found.push_back(item); field = last; }
                names += (names.empty() ? "" : ", ") + entry.first;
            }
            if (found.empty()) throw Error("unknown field " + last + ", " + name.substr(0,dot) + " has " + names);
        }
    }
    // A field without its record, when only one record has it.
    if (found.empty() && dot == string::npos) {
        string records;
        for (const auto &item : p.records)
            for (const auto &entry : item.second.fields)
                if (entry.first == name) {
                    found.push_back(item.first);
                    size_t id = p.modules.owners.at(item.second.line-1);
                    records += (records.empty() ? "" : " or ") + p.modules.local_name(id,item.first) + "." + name;
                }
        if (found.size() > 1) throw Error("several records have a field " + name + ", use " + records);
        if (!found.empty()) field = name;
    }
    const size_t limit = 20;
    if (found.empty() || found.size() > limit) {
        const auto others = p.modules.elsewhere(name);
        // A declaration that could not be read has its own message.
        if (others.empty() && !problems.empty()) fail_with_problems();
        string hint;
        for (size_t i=0; i<others.size() && i<5; ++i) hint += (i ? " or " : ", use ") + others[i];
        if (others.size() > 5) hint += " or one of " + std::to_string(others.size()-5) + " more";
        throw Error((found.empty() ? "unknown unit or record " : "too many declarations called ") + name + hint);
    }
    vector<Focus> result;
    std::map<string,size_t> same;
    for (const auto &item : found) {
        string key = field.empty() && p.units.count(item) ? without_literals(source_for(p,p.units.at(item))) : item;
        auto added = same.insert({key,result.size()});
        if (added.second) result.push_back({{},field});
        result[added.first->second].names.push_back(item);
    }
    return result;
}
#include "corrections.hpp"
#include "edit.hpp"
#include "tests.hpp"
#include "syntax.hpp"
// Change declarations as the text on standard input says, without checking them yet.
void edit_program(const string &path) {
    const string text((std::istreambuf_iterator<char>(std::cin)),std::istreambuf_iterator<char>());
    if (!fs::exists(path)) { write_source(path,text,path); return; }
    {
        const Modules modules(path);
        Edits edits(modules);
        edits.apply(text);
        edits.write();
        std::cout << edits.added << std::flush;
    }
    forget();
}
int main(int argc, char **argv) {
    string path;
    vector<string> also;
    bool correct = false, test = false;
    std::function<int()> after; // What follows a check once all mistakes are corrected.
    try {
        if (argc < 2 || string(argv[1]) == "--help" || string(argv[1]) == "-h") {
            usage(); return argc < 2 ? 1 : 0;
        }
        if (string(argv[1]) == "--version") { std::cout << "nave " << version << "\n"; return 0; }
        string command = argv[1];
        if (command != "check" && command != "context" && command != "edit" && command != "test" && command != "run" && command != "build" && command != "syntax")
            throw Error("unknown command " + command);
        if (argc < 3) throw Error("missing file");
        path = argv[2];
        string selected, entry = "Main", output, backend = "auto", allow;
        bool limited = false, all = false;
        bool deps = false, source = false, json = false, compact = false, incremental = false, edit = false, lines = false, long_form = false;
        vector<string> values, wanted;
        for (int i = 3; i < argc; ++i) {
            string a = argv[i];
            auto next = [&]() -> string {
                if (++i >= argc) throw Error("missing value for " + a);
                return argv[i];
            };
            if ((command == "check" || command == "build") && a == "--incremental") incremental = true;
            else if ((command == "check" || command == "edit") && a == "--fix") correct = true;
            else if (command == "edit" && a == "--test") test = true;
            else if (command == "test" && a == "--all") all = true;
            else if (command == "test" && a == "--backend") backend = next();
            else if (command == "test" && !a.empty() && a[0] != '-') wanted.push_back(a);
            else if (command == "context" && a == "--unit") selected = next();
            else if (command == "context" && a == "--deps") deps = true;
            else if (command == "context" && a == "--source") source = true;
            else if (command == "context" && a == "--json") json = true;
            else if (command == "context" && a == "--compact") compact = true;
            else if (command == "context" && a == "--edit") edit = long_form = true;
            else if (command == "context" && a == "--lines") lines = edit = true;
            else if (command == "context" && a == "--also") also.push_back(next());
            else if ((command == "run" || command == "build") && a == "--entry") entry = next();
            else if ((command == "run" || command == "build") && a == "--backend") backend = next();
            else if ((command == "run" || command == "build") && a == "--allow") { allow = next(); limited = true; }
            else if (command == "build" && (a == "-o" || a == "--output")) output = next();
            else if (command == "run") values.push_back(a);
            else if (command == "context" && !a.empty() && a[0] != '-') { wanted.push_back(a); edit = true; }
            else throw Error("unexpected argument " + a);
        }
        try {
            if (!also.empty() && !edit) throw Error("--also requires --edit");
            auto start = [&](const fs::path &exe, const fs::path &place = {}) {
                become(exe,values,place);
                string cmd = shell_arg(exe.string());
                for (const auto &value : values) cmd += " " + shell_arg(value);
                return execute(cmd);
            };
            find_library(argv[0]);
            auto run_all = [&, required = command == "test"](Program &program) {
                const vector<string> tests = add_runner(program);
                const string code = compile(program);
                if (!problems.empty()) fail_with_problems();
                if (backend != "auto" && backend != "native" && backend != "c") throw Error("unknown backend " + backend);
                return test_program(program,code,tests,wanted,all,backend,RunCache::place(),file_fingerprint(compiler_path(argv[0])),required);
            };
            if (command == "syntax") { print_syntax(path); return 0; }
            if (command == "edit") { edit_program(path); command = test ? "test" : "check"; }
            if (command == "test") {
                after = [&, run_all] { forget(); changed_files.clear(); Program program(path); return run_all(program); };
                Program program(path);
                return run_all(program);
            }
            std::optional<RunCache> kept;
            if (command == "run" && backend != "c") {
                kept.emplace(path,argv[0],entry + ":" + backend + (limited ? ":" + allow : ""));
                fs::path stored = kept->find();
                if (!stored.empty()) return start(stored);
            }
            Program program(path,also);
            fs::path cache;
            string cache_key;
            if (incremental) {
                if (command == "build" && output.empty()) throw Error("build requires -o OUTPUT");
                fs::path artifact = command == "build" ? fs::absolute(output) : fs::path(path);
                cache = artifact.string() + ".nave-cache";
                cache_key = project_fingerprint(program,argv[0],command + ":" + entry + ":" + backend + (limited ? ":" + allow : ""));
                if (cache_matches(cache,cache_key,command == "build" ? artifact : fs::path())) {
                    if (command == "check") std::cout << "OK (cached)\n";
                    return 0;
                }
            }
            string code = compile(program);
            // Edit context must stay available while a change is half done.
            if (!problems.empty() && !edit) fail_with_problems();
            if (command == "check") {
                if (incremental) save_cache(cache,cache_key);
                std::cout << "OK\n"; return 0;
            }
            if (command == "context") {
                if (edit) {
                    if (!selected.empty()) wanted.insert(wanted.begin(),selected);
                    if (wanted.empty() || deps || compact || (lines && (source || json)) || (json && (source || wanted.size() > 1)))
                        throw Error("--edit requires --unit and can only be combined with --json, --lines or --source");
                    Shown shown;
                    vector<Focus> all;
                    // A name that is not found does not hide the others.
                    string unknown;
                    for (const auto &item : wanted) {
                        try { for (auto &focus : find_focus(program,item)) all.push_back(std::move(focus)); }
                        catch (const ProblemsError &) { throw; }
                        catch (const Error &e) {
                            if (wanted.size() == 1) throw;
                            unknown += (unknown.empty() ? "" : "\nnave: " + path + ": ") + string(e.what());
                        }
                    }
                    if (json && (all.size() > 1 || !all[0].field.empty())) throw Error("--json requires the name of one unit or record");
                    for (const auto &focus : all)
                        edit_context(program,focus,json,lines || (long_form && !source) ? Around::lines : source ? Around::units : Around::fitting,shown);
                    std::cout.flush();
                    if (!unknown.empty()) throw Error(unknown);
                    return 0;
                }
                if (compact && (!source || json)) throw Error("--compact requires --source and cannot be combined with --json");
                if (selected.empty() && !deps && !source && !json) { overview(program); return 0; }
                string requested = selected;
                if (!selected.empty()) selected = program.modules.resolve_root(selected);
                if (!selected.empty() && !program.units.count(selected)) throw Error("unknown unit " + requested);
                context(program,selected,deps,source,json,compact); return 0;
            }
            string requested = entry;
            entry = program.modules.resolve_root(entry);
            if (!program.units.count(entry)) throw Error("unknown entry unit " + requested);
            if (limited) check_allowed(program.units.at(entry),requested,allow);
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
                    if (kept) kept->save(program,exe);
                } catch (const NativeUnsupported &) {
                    if (backend == "native") throw;
                }
            }
            if (!built) build_via_c(program,executable_source(code,program.units.at(entry)),destination,tmp.path);
            if (command == "build") {
                if (incremental) save_cache(cache,cache_key,destination);
                return 0;
            }
            return start(exe,tmp.path);
        } catch (const SourceError &) { throw; }
          catch (const ProblemsError &) { throw; }
          catch (const Error &e) { throw Error(path + ": " + e.what()); }
    } catch (const ProblemsError &) {
        try {
            const Corrections corrections(path,also);
            if (correct) corrections.apply();
            const bool done = correct && corrections.left.empty();
            (done ? std::cout : std::cerr) << corrections.text(correct) << (done && !test ? "OK\n" : "");
            if (done && test && after) return after();
            return done ? 0 : 1;
        } catch (const std::exception &e) {
            std::cerr << "nave: " << e.what() << "\n";
            return 1;
        }
    } catch (const std::exception &e) {
        std::cerr << "nave: " << e.what() << "\n";
        return 1;
    }
}
