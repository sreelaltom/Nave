// Multi-file loading and name resolution for the standalone frontend.
struct Module {
    fs::path path;
    string display, text;
    std::map<string,size_t> imports;
    std::map<string,string> symbols;
    std::set<string> exports, failed_imports;
    bool loading = true;
    int first_line = 0, import_line = 0; // The first line and the last import.
};
// Files with changes that are checked before anything is written, see corrections.hpp.
std::map<string,string> changed_files;
// The standard library that came with the compiler, or an empty path.
fs::path library_dir;
bool valid_utf8(const string &text) {
    for (size_t i=0; i<text.size();) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        size_t more = c < 0x80 ? 0 : c >= 0xc2 && c < 0xe0 ? 1 : c >= 0xe0 && c < 0xf0 ? 2 : c >= 0xf0 && c < 0xf5 ? 3 : 4;
        if (more == 4 || more >= text.size() - i) return false;
        uint32_t point = more ? c & (0x3fu >> more) : c;
        for (size_t j=1; j<=more; ++j) {
            unsigned char next = static_cast<unsigned char>(text[i+j]);
            if ((next & 0xc0) != 0x80) return false;
            point = point << 6 | (next & 0x3f);
        }
        if ((more == 2 && point < 0x800) || (more == 3 && (point < 0x10000 || point > 0x10ffff)) || (point >= 0xd800 && point < 0xe000)) return false;
        i += more + 1;
    }
    return true;
}
struct Modules {
    vector<Module> files;
    vector<string> source;
    vector<size_t> owners;
    std::map<string,size_t> by_path;
    std::map<string,string> display_names;
    // Paths as they were asked for, with the files they led to.
    std::map<string,string> requests;
    // Files that were looked for first and do not exist.
    std::set<string> missing;
    fs::path root_dir;

    fs::path given_dir;

    // Other programs in also are loaded to find more callers.
    explicit Modules(const string &root, const vector<string> &also = {}) {
        fs::path path = fs::weakly_canonical(fs::absolute(root));
        root_dir = path.parent_path();
        given_dir = fs::path(root).parent_path();
        load(path);
        for (const auto &other : also) load(other);
    }
    // The path shown in messages, relative to the directory the user is in.
    string message_path(const fs::path &path) const {
        std::error_code error;
        fs::path shown = (given_dir / display_path(path)).lexically_normal();
        return fs::weakly_canonical(fs::absolute(shown),error) == path ? shown.generic_string() : path.string();
    }
    string display_path(const fs::path &path) const {
        return path.lexically_relative(root_dir).generic_string();
    }
    // The name of a file in contexts. The library is called std wherever it is.
    string display_name_of(const fs::path &path) const {
        string shown = display_path(path);
        if (library_dir.empty() || shown.rfind("..",0) != 0) return shown;
        string inside = path.lexically_relative(library_dir).generic_string();
        if (inside.rfind("..",0) == 0) return shown;
        inside = "std/" + inside;
        for (const auto &file : files) if (file.display == inside) return shown;
        return inside;
    }
    // Where an import leads. A std folder beside the importing file comes before the library.
    fs::path find(const fs::path &from, const string &target) {
        fs::path local = from.parent_path() / target;
        if (library_dir.empty() || target.rfind("std/",0) != 0 || fs::exists(local)) return local;
        fs::path library = library_dir / target.substr(4);
        if (!fs::exists(library)) return local;
        missing.insert(fs::absolute(local).string());
        return library;
    }
    size_t load(const fs::path &requested) {
        fs::path path = fs::weakly_canonical(fs::absolute(requested));
        string key = path.string();
        requests[fs::absolute(requested).string()] = key;
        auto found = by_path.find(key);
        if (found != by_path.end()) {
            if (files[found->second].loading) throw Error("import cycle involving " + display_path(path));
            return found->second;
        }
        if (fs::is_directory(path)) throw Error(message_path(path) + " is a directory, give the file that has the Main unit");
        std::ifstream file(path,std::ios::binary);
        if (!file) throw Error("cannot read module " + message_path(path));
        std::stringstream input;
        auto changed = changed_files.find(key);
        if (changed != changed_files.end()) input << changed->second;
        else input << file.rdbuf();
        size_t id = files.size();
        by_path[key] = id;
        files.push_back({path,display_name_of(path),input.str(),{},{},{},{},true,0,0});
        struct Import { string alias, target; int line; };
        vector<Import> imports;
        string raw;
        int local = 0;
        const string shown_path = message_path(path);
        bool declared = false;
        std::set<string> tests;
        while (std::getline(input,raw)) {
            if (!raw.empty() && raw.back() == '\r') raw.pop_back();
            if (!local && raw.rfind("\xef\xbb\xbf",0) == 0) raw.erase(0,3); // A byte order mark.
            source.push_back(raw);
            read_lines.push_back(raw);
            owners.push_back(id);
            locations.push_back({shown_path,++local,key});
            int line = static_cast<int>(source.size());
            if (!valid_utf8(raw)) report(line,"this line is not valid UTF-8, save the file as UTF-8");
            string clean = trim(strip_comment(raw));
            if (local == 1) files[id].first_line = line;
            if (clean.rfind("import ",0) == 0) {
                files[id].import_line = line;
                if (declared) report(line,"imports must precede declarations");
                string rest = trim(clean.substr(7));
                if (rest.empty() || rest[0] != '"') { report(line,"expected import \"file\" as name"); continue; }
                auto end = rest.find('"',1);
                if (end == string::npos) { report(line,"invalid import path"); continue; }
                string target = rest.substr(1,end-1), tail = trim(rest.substr(end+1));
                if (target.empty() || fs::path(target).is_absolute() || tail.rfind("as ",0) != 0) {
                    report(line,"expected relative import and alias");
                    continue;
                }
                string alias = trim(tail.substr(3));
                if (!identifier(alias) || reserved.count(alias) || alias.rfind("__nave_m",0) == 0)
                    report(line,"invalid import alias " + alias);
                else if (std::any_of(imports.begin(),imports.end(),[&](const auto &item){ return item.alias == alias; }))
                    report(line,"duplicate import " + alias);
                else imports.push_back({alias,target,line});
                continue;
            }
            bool exported = clean.rfind("export ",0) == 0;
            if (exported) clean = trim(clean.substr(7));
            if (clean.rfind("unit ",0) == 0 || clean.rfind("record ",0) == 0) {
                declared = true;
                auto space = clean.find(' ');
                string name = trim(clean.substr(space+1));
                if (!identifier(name) || reserved.count(name) || name.rfind("__nave_m",0) == 0) {
                    bool contract = clean.rfind("unit ",0) == 0 && name.find('(') != string::npos;
                    report(line,contract ? "write only the name here, then a line for each input and one for out" : "invalid declaration name " + name);
                    if (contract && !fixes.count(line)) { Fix fix = signature_fix(line); if (fix.line) fixes[line] = fix; }
                    continue;
                }
                if (files[id].symbols.count(name)) { report(line,"duplicate name " + name); continue; }
                string internal = id == 0 ? name : "__nave_m" + std::to_string(id) + "_" + name;
                files[id].symbols[name] = internal;
                if (id) display_names[internal] = files[id].display + "::" + name;
                if (exported) files[id].exports.insert(name);
            } else if (exported) report(line,"export requires a unit or record");
            else if (clean.rfind("test \"",0) == 0) {
                declared = true;
                if (!tests.insert(clean).second) report(line,"duplicate " + clean);
            }
        }
        for (const auto &item : imports) {
            if (files[id].symbols.count(item.alias)) report(item.line,"import alias conflicts with declaration " + item.alias);
            try {
                size_t child = load(find(path,item.target));
                files[id].imports[item.alias] = child;
            } catch (const Error &e) {
                report(item.line,e.what());
                files[id].failed_imports.insert(item.alias);
            }
        }
        files[id].loading = false;
        return id;
    }
    // A name for an import of a library file that no value in the file has.
    string free_alias(size_t id, const string &name) const {
        for (size_t i=0; i<source.size(); ++i) {
            if (owners[i] != id) continue;
            const string text = trim(source[i]);
            for (const char *word : {"let ","var ","for ",""}) {
                const string start = word + name;
                if (text.rfind(start,0) != 0) continue;
                const string rest = trim(text.substr(start.size()));
                if (*word ? text.size() > start.size() && !ident_char(text[start.size()]) : rest[0] == ':') return "std_" + name;
            }
        }
        return name;
    }
    // Ask for an import when a name is used like a module and there is such a file.
    void need_import(size_t id, const string &name, int line) const {
        const Module &file = files[id];
        std::error_code error;
        string target;
        const string library = name.rfind("std_",0) == 0 ? name.substr(4) : name;
        if (!library_dir.empty() && fs::exists(library_dir / (library + ".nave"),error)) target = "std/" + library + ".nave";
        else if (fs::exists(file.path.parent_path() / (name + ".nave"),error)) target = name + ".nave";
        if (target.empty() || file.imports.count(name) || file.failed_imports.count(name) || !file.first_line) return;
        const string import = "import \"" + target + "\" as " + name;
        const int at = file.import_line ? file.import_line : file.first_line;
        fail_at(inserted(at,import,!file.import_line),name + " is not imported, add " + import,line);
    }
    string resolve(size_t id, const string &name, int line) const {
        if (name.rfind("__nave_m",0) == 0) fail(line,"reserved module name " + name);
        auto dot = name.find('.');
        if (dot != string::npos) {
            string alias = name.substr(0,dot), member = name.substr(dot+1);
            auto it = files[id].imports.find(alias);
            if (files[id].failed_imports.count(alias)) give_up(line);
            if (it == files[id].imports.end()) {
                need_import(id,alias,line);
                fail(line,"unknown import " + alias);
            }
            const Module &target = files[it->second];
            if (!target.exports.count(member)) {
                string near = closest(member,{target.exports.begin(),target.exports.end()});
                // One unit for every type stands in for SliceText and its like.
                for (const string type : {"Int","Text","Decimal","Bool"}) {
                    const size_t length = member.size() - std::min(member.size(),type.size());
                    if (member.substr(length) == type && target.exports.count(member.substr(0,length))) near = member.substr(0,length);
                }
                // Sort could be SortInt, SortText or SortBy.
                string longer;
                if (near.empty())
                    for (const auto &name : target.exports)
                        if (name.rfind(member,0) == 0) longer += (longer.empty() ? "" : " or ") + alias + "." + name;
                if (!longer.empty()) fail(line,"module " + alias + " does not export " + member + ", use " + longer);
                fail(line,with_hint("module " + alias + " does not export " + member,near.empty() ? "" : "use " + alias + "." + near),
                     near.empty() ? Fix{} : swapped(line,name,alias + "." + near,false));
            }
            return target.symbols.at(member);
        }
        auto it = files[id].symbols.find(name);
        return it == files[id].symbols.end() ? name : it->second;
    }
    // Keep a name that cannot be resolved as written, so the rest of the line
    // still shows what it uses.
    string resolve_or_keep(size_t id, const string &name, int line) const {
        try { return resolve(id,name,line); }
        catch (const SourceError &e) { report(e); return name; }
    }
    string type_name(size_t id, const string &type, int line) const {
        if (list_type(type)) return "List[" + type_name(id,element_type(type),line) + "]";
        if (type.rfind("Map[",0) == 0 && type.back() == ']') {
            auto comma = type.find(',');
            if (comma == string::npos) fail(line,"a map needs the types of its keys and values, as in Map[Text, Int]");
            return "Map[" + type_name(id,trim(type.substr(4,comma-4)),line) + ", " + type_name(id,trim(type.substr(comma+1,type.size()-comma-2)),line) + "]";
        }
        return resolve_or_keep(id,type,line);
    }
    // Rewrite type and call names only. Field names and quoted strings remain unchanged.
    string expression(size_t id, const string &text, int line) const {
        string out;
        for (size_t i=0; i<text.size();) {
            if (text[i] == '"') {
                size_t start = i++;
                while (i < text.size()) {
                    char c = text[i++];
                    if (c == char(92) && i < text.size()) { ++i; continue; }
                    if (c == '"') break;
                }
                out += text.substr(start,i-start);
            } else if (ident_start(text[i])) {
                size_t start = i++;
                while (i < text.size() && ident_char(text[i])) ++i;
                string name = text.substr(start,i-start);
                bool after_dot = start > 0 && text[start-1] == '.';
                bool import = files[id].imports.count(name) || files[id].failed_imports.count(name);
                if (!after_dot && import && i < text.size() && text[i] == '.') {
                    size_t member = ++i;
                    while (i < text.size() && ident_char(text[i])) ++i;
                    if (member == i) fail(line,"expected imported name");
                    out += resolve_or_keep(id,name + "." + text.substr(member,i-member),line);
                } else if (!after_dot && (name == "List" || name == "Map") && i < text.size() && text[i] == '[') {
                    size_t start_type = i+1, depth = 1; ++i;
                    while (i < text.size() && depth) {
                        if (text[i] == '[') ++depth;
                        if (text[i] == ']') --depth;
                        if (depth) ++i;
                    }
                    if (depth) fail(line,"unterminated " + name + " type");
                    out += type_name(id,name + "[" + trim(text.substr(start_type,i-start_type)) + "]",line);
                    ++i;
                } else {
                    size_t next = i;
                    while (next < text.size() && std::isspace(static_cast<unsigned char>(text[next]))) ++next;
                    if (!after_dot && next < text.size() && text[next] == '(') out += resolve_or_keep(id,name,line);
                    else out += name;
                }
            } else out += text[i++];
        }
        return out;
    }
    string rewrite(size_t id, const string &raw, int line) const {
        string clean = trim(strip_comment(raw));
        if (clean.empty() || clean.rfind("import ",0) == 0) return "";
        if (clean.rfind("export ",0) == 0) clean = trim(clean.substr(7));
        if (clean.rfind("test \"",0) == 0) return clean;
        if (clean.rfind("unit ",0) == 0) return "unit " + resolve_or_keep(id,trim(clean.substr(5)),line);
        if (clean.rfind("record ",0) == 0) return "record " + resolve_or_keep(id,trim(clean.substr(7)),line);
        auto colon = clean.find(':');
        // A colon inside an expression names an argument instead.
        if (colon != string::npos && identifier(trim(clean.substr(0,colon))) && clean.find('"') == string::npos)
            return trim(clean.substr(0,colon)) + ": " + type_name(id,trim(clean.substr(colon+1)),line);
        if (clean.rfind("out ",0) == 0) return "out " + type_name(id,trim(clean.substr(4)),line);
        return expression(id,clean,line);
    }
    string display_name(const string &internal) const {
        auto it = display_names.find(internal);
        return it == display_names.end() ? internal : it->second;
    }
    std::set<string> used_imports(size_t id, const string &text) const {
        std::set<string> result;
        for (size_t i=0; i<text.size();) {
            if (text[i] == '"') {
                ++i;
                while (i < text.size()) {
                    char c = text[i++];
                    if (c == char(92) && i < text.size()) { ++i; continue; }
                    if (c == '"') break;
                }
            } else if (text[i] == '#') {
                while (i < text.size() && text[i] != char(10)) ++i;
            } else if (ident_start(text[i])) {
                size_t start = i++;
                while (i < text.size() && ident_char(text[i])) ++i;
                string name = text.substr(start,i-start);
                if ((start == 0 || text[start-1] != '.') && i < text.size() && text[i] == '.' && files[id].imports.count(name))
                    result.insert(name);
            } else ++i;
        }
        return result;
    }
    // Replace internal names in a message with the names the module would use.
    string readable(size_t id, const string &text) const {
        string out;
        for (size_t i=0; i<text.size();) {
            if (!ident_start(text[i])) { out += text[i++]; continue; }
            size_t start = i++;
            while (i < text.size() && ident_char(text[i])) ++i;
            string name = text.substr(start,i-start);
            out += display_names.count(name) ? local_name(id,name) : name;
        }
        return out;
    }
    string display_type(const string &type) const {
        if (list_type(type)) return "List[" + display_type(element_type(type)) + "]";
        if (map_type(type)) return "Map[" + key_type(type) + ", " + display_type(value_type(type)) + "]";
        return display_name(type);
    }
    // Name a declaration the way code in module id would write it. Declarations
    // that the module cannot reference keep their full display name.
    string local_name(size_t id, const string &internal) const {
        for (const auto &symbol : files[id].symbols)
            if (symbol.second == internal) return symbol.first;
        for (const auto &import : files[id].imports)
            for (const auto &symbol : files[import.second].symbols)
                if (symbol.second == internal && files[import.second].exports.count(symbol.first))
                    return import.first + "." + symbol.first;
        return display_name(internal);
    }
    string local_type(size_t id, const string &type) const {
        if (list_type(type)) return "List[" + local_type(id,element_type(type)) + "]";
        if (map_type(type)) return "Map[" + key_type(type) + ", " + local_type(id,value_type(type)) + "]";
        return local_name(id,type);
    }
    // Find a declaration for editing. Private ones can be selected too, because
    // the result is not a reference from the entry file.
    string select(const string &name) const {
        for (const auto &item : display_names) if (item.second == name) return item.first;
        auto dot = name.find('.');
        size_t id = 0;
        string member = name;
        if (dot != string::npos) {
            auto import = files[0].imports.find(name.substr(0,dot));
            if (import == files[0].imports.end()) return "";
            id = import->second;
            member = name.substr(dot+1);
        }
        auto symbol = files[id].symbols.find(member);
        return symbol == files[id].symbols.end() ? "" : symbol->second;
    }
    // Displayed names of declarations called name in imported files. A name such as
    // pricing.Total only matches files called pricing.nave.
    vector<string> elsewhere(const string &name) const {
        vector<string> found;
        auto dot = name.find('.');
        string file = dot == string::npos ? "" : name.substr(0,dot), member = dot == string::npos ? name : name.substr(dot+1);
        for (size_t i=1; i<files.size(); ++i)
            if (files[i].symbols.count(member) && (file.empty() || files[i].path.stem().string() == file))
                found.push_back(files[i].display + "::" + member);
        return found;
    }
    string resolve_root(const string &name) const {
        if (name.find("::") != string::npos) {
            for (size_t i=1; i<files.size(); ++i)
                for (const auto &symbol : files[i].symbols)
                    if (files[i].display + "::" + symbol.first == name && files[i].exports.count(symbol.first))
                        return symbol.second;
        }
        return resolve(0,name,1);
    }
};
