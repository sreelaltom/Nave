// Multi-file loading and name resolution for the standalone frontend.
struct Module {
    fs::path path;
    string display;
    std::map<string,size_t> imports;
    std::map<string,string> symbols;
    std::set<string> exports;
    bool loading = true;
};
struct Modules {
    vector<Module> files;
    vector<string> source;
    vector<size_t> owners;
    std::map<string,size_t> by_path;
    std::map<string,string> display_names;
    fs::path root_dir;

    explicit Modules(const string &root) {
        fs::path path = fs::weakly_canonical(fs::absolute(root));
        root_dir = path.parent_path();
        load(path);
    }
    string display_path(const fs::path &path) const {
        return path.lexically_relative(root_dir).generic_string();
    }
    size_t load(const fs::path &requested) {
        fs::path path = fs::weakly_canonical(fs::absolute(requested));
        string key = path.string();
        auto found = by_path.find(key);
        if (found != by_path.end()) {
            if (files[found->second].loading) throw Error("import cycle involving " + display_path(path));
            return found->second;
        }
        std::ifstream input(path);
        if (!input) throw Error("cannot read module " + path.string());
        size_t id = files.size();
        by_path[key] = id;
        files.push_back({path,display_path(path),{},{},{},true});
        vector<std::pair<string,string>> imports;
        string raw;
        int line = 0;
        bool declared = false;
        while (std::getline(input,raw)) {
            if (!raw.empty() && raw.back() == '\r') raw.pop_back();
            ++line;
            source.push_back(raw);
            owners.push_back(id);
            string clean = trim(strip_comment(raw));
            if (clean.rfind("import ",0) == 0) {
                if (declared) throw Error(path.string() + ":" + std::to_string(line) + ": imports must precede declarations");
                string rest = trim(clean.substr(7));
                if (rest.empty() || rest[0] != '"') throw Error(path.string() + ":" + std::to_string(line) + ": expected import \"file\" as name");
                auto end = rest.find('"',1);
                if (end == string::npos) throw Error(path.string() + ":" + std::to_string(line) + ": invalid import path");
                string target = rest.substr(1,end-1), tail = trim(rest.substr(end+1));
                if (target.empty() || fs::path(target).is_absolute() || tail.rfind("as ",0) != 0)
                    throw Error(path.string() + ":" + std::to_string(line) + ": expected relative import and alias");
                string alias = trim(tail.substr(3));
                if (!identifier(alias) || reserved.count(alias) || alias.rfind("__nave_m",0) == 0)
                    throw Error(path.string() + ":" + std::to_string(line) + ": invalid import alias " + alias);
                if (files[id].imports.count(alias) || std::any_of(imports.begin(),imports.end(),
                    [&](const auto &item){ return item.first == alias; }))
                    throw Error(path.string() + ":" + std::to_string(line) + ": duplicate import " + alias);
                imports.emplace_back(alias,target);
                continue;
            }
            bool exported = clean.rfind("export ",0) == 0;
            if (exported) clean = trim(clean.substr(7));
            if (clean.rfind("unit ",0) == 0 || clean.rfind("record ",0) == 0) {
                declared = true;
                auto space = clean.find(' ');
                string name = trim(clean.substr(space+1));
                if (!identifier(name) || reserved.count(name) || name.rfind("__nave_m",0) == 0)
                    throw Error(path.string() + ":" + std::to_string(line) + ": invalid declaration name " + name);
                if (files[id].symbols.count(name)) throw Error(path.string() + ":" + std::to_string(line) + ": duplicate name " + name);
                string internal = id == 0 ? name : "__nave_m" + std::to_string(id) + "_" + name;
                files[id].symbols[name] = internal;
                if (id) display_names[internal] = files[id].display + "::" + name;
                if (exported) files[id].exports.insert(name);
            } else if (exported) throw Error(path.string() + ":" + std::to_string(line) + ": export requires a unit or record");
        }
        for (const auto &item : imports) {
            if (files[id].symbols.count(item.first)) throw Error("import alias conflicts with declaration " + item.first);
            size_t child = load(path.parent_path() / item.second);
            files[id].imports[item.first] = child;
        }
        files[id].loading = false;
        return id;
    }
    string resolve(size_t id, const string &name, int line) const {
        if (name.rfind("__nave_m",0) == 0) fail(line,"reserved module name " + name);
        auto dot = name.find('.');
        if (dot != string::npos) {
            string alias = name.substr(0,dot), member = name.substr(dot+1);
            auto it = files[id].imports.find(alias);
            if (it == files[id].imports.end()) fail(line,"unknown import " + alias);
            const Module &target = files[it->second];
            if (!target.exports.count(member)) fail(line,"module " + alias + " does not export " + member);
            return target.symbols.at(member);
        }
        auto it = files[id].symbols.find(name);
        return it == files[id].symbols.end() ? name : it->second;
    }
    string type_name(size_t id, const string &type, int line) const {
        if (list_type(type)) return "List[" + type_name(id,element_type(type),line) + "]";
        return resolve(id,type,line);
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
                if (!after_dot && files[id].imports.count(name) && i < text.size() && text[i] == '.') {
                    size_t member = ++i;
                    while (i < text.size() && ident_char(text[i])) ++i;
                    if (member == i) fail(line,"expected imported name");
                    out += resolve(id,name + "." + text.substr(member,i-member),line);
                } else if (!after_dot && name == "List" && i < text.size() && text[i] == '[') {
                    size_t start_type = i+1, depth = 1; ++i;
                    while (i < text.size() && depth) {
                        if (text[i] == '[') ++depth;
                        if (text[i] == ']') --depth;
                        if (depth) ++i;
                    }
                    if (depth) fail(line,"unterminated list type");
                    out += "List[" + type_name(id,trim(text.substr(start_type,i-start_type)),line) + "]";
                    ++i;
                } else {
                    size_t next = i;
                    while (next < text.size() && std::isspace(static_cast<unsigned char>(text[next]))) ++next;
                    if (!after_dot && next < text.size() && text[next] == '(') out += resolve(id,name,line);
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
        if (clean.rfind("unit ",0) == 0) return "unit " + resolve(id,trim(clean.substr(5)),line);
        if (clean.rfind("record ",0) == 0) return "record " + resolve(id,trim(clean.substr(7)),line);
        auto colon = clean.find(':');
        if (colon != string::npos && clean.find('"') == string::npos)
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
    string display_type(const string &type) const {
        if (list_type(type)) return "List[" + display_type(element_type(type)) + "]";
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
        return local_name(id,type);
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
