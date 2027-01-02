// Edits by name, for nave edit. The text holds whole declarations, or the first
// line of one with the lines to take out and put in as -old and +new.
struct Edits {
    struct Part { // A declaration in the text.
        vector<string> comments, lines;
        string word, name; // Such as unit and pricing.nave::Total.
        bool exported = false, diff = false;
    };
    const Modules &modules;
    std::map<size_t,vector<string>> texts; // The lines of each file.
    std::set<size_t> changed;
    size_t last = 0;     // The file of the declaration before.
    string after;        // The name of the declaration before.
    string added;        // What to say about new ones, which may be a mistyped name.

    explicit Edits(const Modules &modules) : modules(modules) {
        for (size_t i=0; i<modules.source.size(); ++i) texts[modules.owners[i]].push_back(modules.source[i]);
    }
    static bool comment(const string &line) { return trim(line).rfind('#',0) == 0; }
    // The name in a line that starts a declaration, and what stands before it.
    static string header(const string &line, string *word = nullptr, bool *exported = nullptr) {
        string text = trim(strip_comment(line));
        const bool open = text.rfind("export ",0) == 0;
        if (open) text = trim(text.substr(7));
        for (const char *start : {"unit ","record "}) if (text.rfind(start,0) == 0) {
            if (word) *word = trim(start);
            if (exported) *exported = open;
            return trim(text.substr(string(start).size()));
        }
        if (text.rfind("test \"",0) == 0) {
            if (word) *word = "test";
            return trim(text.substr(5));
        }
        return "";
    }
    struct Range { size_t comments, first, end; }; // End is the line after it.
    static std::optional<Range> find(const vector<string> &lines, const string &name) {
        size_t first = 0;
        while (first < lines.size() && header(lines[first]) != name) ++first;
        if (first == lines.size()) return {};
        size_t next = first + 1, end = 0;
        while (next < lines.size() && header(lines[next]).empty() && lines[next].rfind("import ",0) != 0) ++next;
        for (size_t i=first+1; i<next; ++i) if (trim(strip_comment(lines[i])) == "end") end = i + 1;
        if (!end) { // Without its end, all up to the comments of the next one belongs to it.
            end = next;
            while (end > first+1 && (trim(lines[end-1]).empty() || lines[end-1].rfind('#',0) == 0)) --end;
        }
        size_t comments = first;
        while (comments && lines[comments-1].rfind('#',0) == 0) --comments;
        return Range{comments,first,end};
    }
    // The file of a declaration, which may be written as Total, pricing.Total or pricing.nave::Total.
    std::optional<size_t> file_of(const string &name, string &member) const {
        const bool test = name.find('"') != string::npos; // Its title can contain anything.
        const auto colons = test ? name.find("::\"") : name.find("::");
        const auto dot = test ? string::npos : colons == string::npos ? name.rfind('.') : string::npos;
        const string file = colons != string::npos ? name.substr(0,colons) : dot != string::npos ? name.substr(0,dot) : "";
        member = colons != string::npos ? name.substr(colons+2) : dot != string::npos ? name.substr(dot+1) : name;
        if (!test && !identifier(member)) throw Error("invalid declaration name " + name);
        vector<size_t> fit, found;
        for (size_t i=0; i<modules.files.size(); ++i) {
            const Module &item = modules.files[i];
            if (colons != string::npos ? item.display != file : !file.empty() && item.path.stem().string() != file) continue;
            if (i && Corrections::in_library(item.path.string())) continue;
            fit.push_back(i);
            if (find(texts.at(i),member)) found.push_back(i);
        }
        if (found.size() == 1) return found[0];
        if (found.size() > 1) {
            string all;
            for (size_t i=0; i<found.size() && i<5; ++i) all += (i ? " or " : "") + modules.files[found[i]].display + "::" + member;
            throw Error(member + " is in several files, use " + all);
        }
        if (file.empty()) return {};
        if (fit.size() != 1) throw Error((fit.empty() ? "no file of this program is called " : "several files of this program are called ") + file);
        return fit[0];
    }
    static bool same(const string &a, const string &b) { return trim(a) == trim(b); }
    // Take out and put in the lines of a diff.
    static void patch(vector<string> &lines, Range range, const Part &part, const string &member) {
        struct Group { vector<string> before, old, now; };
        vector<Group> groups(1);
        bool added = false;
        for (const auto &line : part.lines) {
            if (trim(line).empty() || line.rfind("@@",0) == 0) { if (!groups.back().old.empty()) { groups.emplace_back(); added = false; } continue; }
            const string text = line.substr(1);
            if (line[0] == '+') {
                (groups.back().old.empty() ? groups.back().before : groups.back().now).push_back(text);
                added = true;
                continue;
            }
            if (added && !groups.back().old.empty()) groups.emplace_back();
            added = false;
            groups.back().old.push_back(line);
        }
        size_t from = range.first;
        for (const auto &group : groups) {
            if (group.old.empty()) {
                if (group.before.empty()) continue;
                throw Error("start the change of " + member + " with a line that stands there, as -old or with a space before it");
            }
            vector<size_t> fit;
            for (size_t at=from; at + group.old.size() <= range.end; ++at) {
                size_t i = 0;
                while (i < group.old.size() && same(lines[at+i],group.old[i].substr(1))) ++i;
                if (i == group.old.size()) fit.push_back(at);
            }
            const string shown = trim(group.old[0].substr(1));
            if (fit.empty()) for (const auto &old : group.old) {
                const string line = trim(old.substr(1));
                if (std::none_of(lines.begin() + static_cast<std::ptrdiff_t>(from),lines.begin() + static_cast<std::ptrdiff_t>(range.end),[&](const string &item) { return same(item,line); }))
                    throw Error("not in " + member + (from > range.first ? " after the change before" : "") + ": " + line);
            }
            if (fit.empty()) throw Error("these lines do not follow each other in " + member + ", start at: " + shown);
            if (fit.size() > 1 && !(fit[0] == from && from > range.first)) throw Error("more than once in " + member + ", add the line before it: " + shown);
            // New lines are moved with the old ones when those were given with less space before them.
            const string given = group.old[0].substr(1);
            const size_t stands = lines[fit[0]].find_first_not_of(" \t"), written = given.find_first_not_of(" \t");
            const string space = stands > written ? lines[fit[0]].substr(0,stands-written) : "";
            vector<string> now;
            for (const auto &line : group.before) now.push_back(space + line);
            for (size_t i=0; i<group.old.size(); ++i) if (group.old[i][0] != '-') now.push_back(lines[fit[0]+i]);
            for (const auto &line : group.now) now.push_back(space + line);
            const auto at = lines.begin() + static_cast<std::ptrdiff_t>(fit[0]);
            lines.erase(at,at + static_cast<std::ptrdiff_t>(group.old.size()));
            lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(fit[0]),now.begin(),now.end());
            range.end = range.end + now.size() - group.old.size();
            from = fit[0] + now.size();
        }
    }
    void remove(const string &name) {
        string member;
        const auto file = file_of(name,member);
        auto range = file ? find(texts.at(*file),member) : std::nullopt;
        if (!range) throw Error("unknown unit or record " + name);
        auto &lines = texts.at(*file);
        size_t end = range->end;
        while (end < lines.size() && trim(lines[end]).empty()) ++end;
        lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(range->comments),lines.begin() + static_cast<std::ptrdiff_t>(end));
        changed.insert(*file);
    }
    void put(const Part &part, const vector<string> &imports) {
        string member;
        const auto known = file_of(part.name,member);
        const size_t file = known ? *known : last;
        auto &lines = texts[file];
        const auto range = find(lines,member);
        if (part.diff) {
            if (!range) throw Error("unknown unit or record " + part.name);
            patch(lines,*range,part,member);
        } else {
            vector<string> now = part.comments;
            bool exported = part.exported;
            if (range) {
                if (now.empty()) now.assign(lines.begin() + static_cast<std::ptrdiff_t>(range->comments),lines.begin() + static_cast<std::ptrdiff_t>(range->first));
                string word;
                bool open = false;
                header(lines[range->first],&word,&open);
                exported = exported || open;
            }
            now.push_back((exported ? "export " : "") + part.word + " " + member);
            now.insert(now.end(),part.lines.begin(),part.lines.end());
            size_t at = lines.size();
            if (range) {
                lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(range->comments),lines.begin() + static_cast<std::ptrdiff_t>(range->end));
                at = range->comments;
            } else { // A new one follows the one before it in the text.
                added += string(part.word == "test" ? "added test " : "added ") + member + " to " + modules.files[file].display + "\n";
                const auto before = file == last && !after.empty() ? find(lines,after) : std::nullopt;
                if (before) at = before->end;
                else while (at && trim(lines[at-1]).empty()) --at;
                if (at) now.insert(now.begin(),"");
            }
            lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(at),now.begin(),now.end());
        }
        size_t at = 0;
        for (size_t i=0; i<lines.size(); ++i) if (lines[i].rfind("import ",0) == 0) at = i + 1;
        for (const auto &line : imports) {
            if (std::any_of(lines.begin(),lines.end(),[&](const string &item) { return same(item,line); })) continue;
            vector<string> now = {line};
            if (!at) now.push_back("");
            lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(at ? at++ : 0),now.begin(),now.end());
            if (!at) at = 1;
        }
        changed.insert(file);
        last = file;
        after = member;
    }
    void apply(const string &text) {
        std::istringstream input(text);
        vector<string> comments, imports;
        vector<Part> parts;
        string line;
        auto finish = [&] {
            if (parts.empty()) return;
            put(parts.back(),imports);
            parts.clear();
            imports.clear();
        };
        bool open = false; // Inside a declaration.
        while (std::getline(input,line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            string word;
            bool exported = false;
            const string name = header(line,&word,&exported);
            const bool outer = !line.empty() && line[0] != ' ' && line[0] != '\t';
            if (outer && !name.empty()) {
                finish();
                parts.push_back({comments,{},word,name,exported,false});
                comments.clear();
                open = true;
            } else if (outer && (line.rfind("import ",0) == 0 || line.rfind("delete ",0) == 0)) {
                finish();
                open = false;
                if (line[0] == 'd') { const string name = header(line.substr(7)); remove(name.empty() ? trim(line.substr(7)) : name); } else imports.push_back(trim(line));
            } else if (open) {
                Part &part = parts.back();
                const bool mark = line[0] == '-' || line[0] == '+' || line.rfind("@@",0) == 0;
                if (!line.empty() && mark) part.diff = true;
                if (part.diff && outer && !mark) {
                    if (comment(line)) comments.push_back(line);
                    else if (trim(line) != "end") throw Error("start each line of the change of " + part.name + " with -, + or a space: " + line);
                    open = false;
                    continue;
                }
                part.lines.push_back(line);
                if (!part.diff && outer && trim(strip_comment(line)) == "end") open = false;
            } else if (comment(line)) comments.push_back(line);
            else if (!trim(line).empty()) throw Error("expected unit, record, test, import or delete: " + line);
        }
        if (open && !parts.back().diff) throw Error(parts.back().name + " has no end at the start of a line");
        finish();
        if (!imports.empty()) throw Error("write imports above the unit that needs them");
        if (changed.empty()) throw Error("nothing to change, give units, records or tests on standard input");
    }
    void write() const {
        for (size_t file : changed) {
            string text;
            for (const auto &line : texts.at(file)) text += line + "\n";
            write_source(modules.files[file].path.string(),text,modules.files[file].display);
        }
    }
};
