// nave syntax FILE, for developing the compiler. It prints how a program was read, as compiler/main.nave does,
// so that tests/nave_parser.py can compare the two. The steps of an expression come from the parser itself, and
// are "?" where a mistake kept it from reading the expression to its end.
struct Reading {
    vector<Unit> units;
    std::map<string,Record> records;
    std::map<int,string> problems;
};
string steps_of(int line, const string &expr) {
    auto split = trace.parts.find({line,expr});
    if (split == trace.parts.end()) {
        auto found = trace.steps.find({line,expr});
        return found == trace.steps.end() ? "?" : found->second;
    }
    string out;
    for (size_t i=0; i+1<split->second.size(); ++i) {
        const string part = steps_of(line,split->second[i]);
        if (part == "?") return part;
        out += part + " ";
    }
    return out + split->second.back();
}
void print_statements(const vector<Stmt> &body, const string &before) {
    for (const auto &s : body) {
        std::cout << before << s.line << " " << s.kind << " " << s.name << " = " << (s.broken ? "?" : steps_of(s.line,s.expr)) << "\n";
        print_statements(s.yes,before + " ");
        if (!s.no.empty()) { std::cout << before << "else\n"; print_statements(s.no,before + " "); }
    }
}
void print_syntax(const string &path) {
    Reading read;
    vector<std::pair<int,string>> files;
    trace.on = true;
    parsed = [&](const Program &p) {
        for (const auto &name : p.order) read.units.push_back(p.units.at(name));
        read.records = p.records;
        read.problems = problems;
        for (const auto &file : p.modules.files) files.emplace_back(file.first_line,file.display);
    };
    std::unique_ptr<Program> program;
    try {
        program = std::make_unique<Program>(path);
        compile(*program);
    } catch (const Error &e) {
        if (files.empty()) { std::cout << "error: " << e.what() << "\n"; return; }
    }
    for (const auto &file : files) std::cout << "file " << file.first << " " << file.second << "\n";
    vector<Record> records;
    for (const auto &item : read.records) records.push_back(item.second);
    std::sort(records.begin(),records.end(),[](const Record &a, const Record &b) { return a.line < b.line; });
    for (const auto &record : records) {
        std::cout << "record " << record.name << " " << record.line << "-" << record.end << "\n";
        for (const auto &field : record.fields) std::cout << " " << field.first << ": " << field.second << "\n";
    }
    for (auto &unit : read.units) {
        std::cout << (unit.test.empty() ? "unit " + unit.name : "test " + unit.test) << " " << unit.line << "-" << unit.end << (unit.cut ? " cut" : "") << "\n";
        if (unit.cut) continue;
        for (const auto &input : unit.inputs) std::cout << " in " << input.first << ": " << input.second << "\n";
        string uses;
        if (unit.test.empty()) for (const auto &name : unit.uses) uses += (uses.empty() ? "" : ", ") + name;
        std::cout << " uses " << uses << "\n out " << unit.output << "\n";
        if (unit.external) std::cout << " from " << unit.code.library << " " << unit.code.kind << " " << unit.code.symbol << "\n";
        if (!unit.test.empty()) unit.body.pop_back(); // The result of a test that passes.
        print_statements(unit.body," ");
    }
    for (const auto &problem : read.problems) std::cout << "problem " << problem.first << ": " << problem.second << "\n";
    for (const auto &problem : problems) if (!read.problems.count(problem.first)) std::cout << "mistake " << problem.first << ": " << problem.second << "\n";
}
