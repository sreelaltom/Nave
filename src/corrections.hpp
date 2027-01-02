// Corrections for reported mistakes. The places that find a mistake propose a
// new text for its line. A proposal is shown only when the whole program was
// checked with it, the line has no mistake left and no new one appeared that
// has no correction itself.
struct Place {
    string file; // The full path.
    int line;    // In the file as it is on disk.
    bool operator<(const Place &other) const { return file != other.file ? file < other.file : line < other.line; }
    bool operator==(const Place &other) const { return file == other.file && line == other.line; }
};
struct Mistake {
    Place place;
    size_t part; // Which of the new lines of a changed line.
    string shown, message;
    Fix fix;
    Place unit; // Where the unit around it begins.
};
struct Change {
    vector<string> lines;
    string messages;
    Place unit;
    bool sure;
    size_t steps;
};
// Write a file. Line ends and a byte order mark stay as they were.
void write_source(const string &file, string text, const string &shown) {
    std::ifstream input(file,std::ios::binary);
    std::stringstream old;
    old << input.rdbuf();
    const string before = old.str();
    input.close();
    if (before.find("\r\n") != string::npos) {
        string converted;
        for (char c : text) converted += c == '\n' ? string("\r\n") : string(1,c);
        text = converted;
    }
    if (before.rfind("\xef\xbb\xbf",0) == 0 && text.rfind("\xef\xbb\xbf",0) != 0) text = "\xef\xbb\xbf" + text;
    // Replace the file at once, so that a full disk cannot leave half of it.
    std::error_code bad;
    fs::path target = fs::weakly_canonical(file,bad), part = target.string() + ".nave-part";
    if (!bad && fs::exists(target) && !fs::exists(part)) {
        bool whole = false, opened = false;
        {
            std::ofstream output(part,std::ios::binary);
            opened = bool(output);
            whole = opened && output << text && output.flush();
        }
        if (whole) fs::permissions(part,fs::status(target).permissions(),bad);
        if (whole && !bad) fs::rename(part,target,bad);
        if (whole && !bad) return;
        fs::remove(part,bad);
        if (opened && !whole) throw Error("cannot write " + shown);
    }
    std::ofstream output(file,std::ios::binary | std::ios::trunc);
    output << text;
    if (!output.flush()) throw Error("cannot write " + shown);
}
// Forget the program that was read last.
void forget() {
    locations.clear();
    read_lines.clear();
    problems.clear();
    fixes.clear();
    skipped.clear();
    statements.clear();
    checked.clear();
}
struct Corrections {
    string path;
    vector<string> also;
    std::map<string,vector<string>> files; // The lines on disk.
    std::map<string,string> shown;         // The paths in messages.
    vector<string> order;                  // The files as they were first read.
    std::map<Place,Change> changes;
    std::map<Place,string> left; // The mistakes that have no correction.

    // The mistakes of the last check are in problems, with the lines it read.
    Corrections(const string &path, const vector<string> &also) : path(path), also(also) {
        for (size_t i=0; i<locations.size(); ++i) {
            auto &lines = files[locations[i].file];
            if (lines.empty()) {
                order.push_back(locations[i].file);
                shown[locations[i].file] = locations[i].path;
            }
            lines.push_back(read_lines[i]);
        }
        const vector<Mistake> first = collect({});
        std::set<Place> known, given_up;
        for (const auto &item : first) known.insert(item.place);
        vector<Mistake> now = first;
        bool settled = false;
        for (int round=0; round<40 && !settled; ++round) {
            settled = true;
            auto drop = [&](const Place &place) {
                changes.erase(place);
                given_up.insert(place);
                settled = false;
            };
            // A line that is still wrong may only wait for the correction of another.
            vector<Place> wrong;
            for (const auto &item : now) {
                auto change = changes.find(item.place);
                if (change != changes.end()) {
                    // The new line has another mistake.
                    vector<string> lines = change->second.lines;
                    if (!item.fix.line || change->second.steps > 5 || item.part >= lines.size()) { wrong.push_back(item.place); continue; }
                    lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(item.part));
                    lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(item.part),item.fix.lines.begin(),item.fix.lines.end());
                    if (lines == change->second.lines) { wrong.push_back(item.place); continue; }
                    Change &c = change->second;
                    c.lines = lines;
                    c.sure = c.sure && item.fix.sure;
                    ++c.steps;
                    if (c.messages.find(item.message) == string::npos) c.messages += "; " + item.message;
                    settled = false;
                } else if (item.fix.line && !given_up.count(item.place) && !in_library(item.place.file)) {
                    changes[item.place] = {item.fix.lines,item.message,item.unit,item.fix.sure,0};
                    settled = false;
                }
            }
            if (!settled) { now = check(); continue; }
            for (const auto &place : wrong) drop(place);
            if (!settled) { now = check(); continue; }
            // A guess that causes a mistake elsewhere in its unit is probably wrong.
            for (const auto &item : now) {
                if (known.count(item.place) || changes.count(item.place)) continue;
                wrong.clear();
                for (const auto &change : changes)
                    if (!change.second.sure && change.second.unit == item.unit) wrong.push_back(change.first);
                for (const auto &place : wrong) drop(place);
            }
            // A line that could not be checked says nothing about its correction.
            if (settled) {
                vector<Place> open;
                for (const auto &change : changes) if (unchecked.count(change.first)) open.push_back(change.first);
                for (const auto &place : open) drop(place);
            }
            if (!settled) now = check();
        }
        if (!settled) {
            changes.clear();
            now = first;
        }
        for (const auto &item : now) left[item.place] = item.message;
    }

    std::set<Place> unchecked; // Statements that the last check did not find right.

    static bool in_library(const string &file) {
        if (library_dir.empty()) return false;
        std::error_code error;
        fs::path library = fs::weakly_canonical(library_dir,error);
        return !error && fs::path(file).parent_path() == library;
    }
    static Place unit_around(size_t at, const std::function<Place(size_t)> &place) {
        for (size_t i=at+1; i-- > 0 && locations[i].file == locations[at].file;) {
            string text = trim(read_lines[i]);
            if (text.rfind("unit ",0) == 0 || text.rfind("export unit ",0) == 0 || text.rfind("test \"",0) == 0) return place(i);
        }
        return {locations[at].file,0};
    }
    // Lines of changed files are traced to the lines on disk.
    vector<Mistake> collect(const std::map<string,vector<std::pair<int,size_t>>> &origins) {
        auto place = [&](size_t i) {
            auto origin = origins.find(locations[i].file);
            return Place{locations[i].file,origin == origins.end() ? locations[i].line : origin->second.at(static_cast<size_t>(locations[i].line)-1).first};
        };
        vector<Mistake> found;
        for (const auto &problem : problems) {
            size_t at = static_cast<size_t>(problem.first) - 1;
            if (at >= locations.size()) continue;
            auto origin = origins.find(locations[at].file);
            size_t part = origin == origins.end() ? 0 : origin->second.at(static_cast<size_t>(locations[at].line)-1).second;
            auto fix = fixes.find(problem.first);
            found.push_back({place(at),part,locations[at].path,problem.second,fix == fixes.end() ? Fix{} : fix->second,unit_around(at,place)});
        }
        unchecked.clear();
        for (int line : statements) if (!checked.count(line) && static_cast<size_t>(line) <= locations.size()) unchecked.insert(place(static_cast<size_t>(line)-1));
        return found;
    }
    // Check the program again with the changes, without writing them.
    vector<Mistake> check() {
        std::map<string,vector<std::pair<int,size_t>>> origins;
        changed_files.clear();
        for (const auto &change : changes) origins[change.first.file];
        for (auto &file : origins) changed_files[file.first] = text_of(file.first,&file.second);
        forget();
        try {
            Program program(path,also);
            compile(program);
            return collect(origins);
        } catch (const Error &) { return collect(origins); }
    }
    string text_of(const string &file, vector<std::pair<int,size_t>> *origins = nullptr) const {
        string text;
        const auto &lines = files.at(file);
        for (size_t i=0; i<lines.size(); ++i) {
            int line = static_cast<int>(i+1);
            auto change = changes.find({file,line});
            const vector<string> now = change == changes.end() ? vector<string>{lines[i]} : change->second.lines;
            for (size_t part=0; part<now.size(); ++part) {
                text += now[part] + "\n";
                if (origins) origins->push_back({line,part});
            }
        }
        return text;
    }
    // The corrected line shows what the hint of a message says, and what the steps to it were.
    static string brief(const string &messages) {
        const string message = messages.substr(0,messages.find("; "));
        size_t end = message.size();
        for (const char *hint : {", use ",", copy the record ",", create a record ",", such as ",", multiply an ",", compare with ",", / between ",", a statement ends ",", import ",
                                 ", call a unit ",", a block starts ",", so ",", add ",", start the line ",", a Text needs ",", leave out ",", check for "}) {
            const size_t found = message.find(hint);
            if (found != string::npos && found) end = std::min(end,found);
        }
        return message.substr(0,end);
    }
    // Each mistake as file:line: message, and below it the line as a diff.
    string text(bool applied, size_t limit = 20) const {
        std::map<Place,string> all = left;
        for (const auto &change : changes) all[change.first] = change.second.messages;
        string result;
        size_t count = 0;
        for (const auto &file : order) {
            int moved = 0; // By the changes above, once they are in the file.
            for (auto it = all.lower_bound({file,0}); it != all.end() && it->first.file == file; ++it) {
                auto change = changes.find(it->first);
                int line = it->first.line + (applied ? moved : 0);
                if (change != changes.end()) moved += static_cast<int>(change->second.lines.size()) - 1;
                if (count++ >= limit) continue;
                const string &old = files.at(file)[static_cast<size_t>(it->first.line)-1];
                result += (applied && change != changes.end() ? "fixed " : "") + shown.at(file) + ":" + std::to_string(line) + ": " + (change == changes.end() ? it->second : brief(it->second)) + "\n";
                if (change == changes.end()) {
                    if (!trim(old).empty()) result += " " + (old.size() > 400 ? old.substr(0,400) + "..." : old) + "\n";
                    continue;
                }
                // New lines beside the old one leave it as it is.
                const auto &lines = change->second.lines;
                if (std::find(lines.begin(),lines.end(),old) == lines.end()) result += "-" + old + "\n";
                for (const auto &now : lines) result += (now == old ? " " : "+") + now + "\n";
            }
        }
        if (count > limit) result += std::to_string(count-limit) + " more\n";
        return result;
    }
    // Write the changed files.
    void apply() const {
        std::set<string> touched;
        for (const auto &change : changes) touched.insert(change.first.file);
        for (const auto &file : touched) {
            write_source(file,text_of(file),shown.at(file));
        }
    }
};
