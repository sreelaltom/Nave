// Tests for nave test and nave edit --test. Each test is compiled as a unit, and a
// generated unit runs the one whose number it gets. So a test that stops the
// program does not stop the others.
const string runner = "__nave_tests", result_mark = "__nave_test ";
const string passed = result_mark + "ok";

string quoted(const string &text) {
    string out = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') out += '\\';
        if (c == '\t') out += "\\t"; else out += c;
    }
    return out + "\"";
}
// A line of a test that must be true becomes an if that returns what was found instead.
vector<Stmt> expand_check(const Stmt &s, const Env &env, Unit &u, Program &p) {
    // Find the comparison, unless and, or or not stands around it.
    const string &text = s.expr;
    size_t at = 0, length = 0;
    int depth = 0;
    for (size_t i=0; i<text.size() && !length; ++i) {
        if (text[i] == '"') for (++i; i < text.size() && text[i] != '"'; ++i) { if (text[i] == '\\') ++i; }
        else if (text[i] == '(' || text[i] == '[') ++depth;
        else if (text[i] == ')' || text[i] == ']') --depth;
        else if (!depth && (text[i] == '<' || text[i] == '>' || ((text[i] == '=' || text[i] == '!') && text[i+1] == '='))) { at = i; length = text[i+1] == '=' ? 2 : 1; }
    }
    string plain;
    for (const auto &mention : mentions(text)) if (!mention.called) plain += " " + mention.name + " ";
    for (const char *word : {" and "," or "," not "}) if (plain.find(word) != string::npos || text.rfind(trim(word) + "(",0) == 0) length = 0;
    const string start = quoted(result_mark + std::to_string(s.line) + " ");
    auto said = [&](const string &part) { return quoted(readable(s.line,part)); };
    vector<Stmt> steps;
    string test = text, message = start + " + " + said(text + " is false");
    if (length) {
        const string left = trim(text.substr(0,at)), sign = text.substr(at,length);
        string right = trim(text.substr(at+length));
        if (left.empty() || right.empty()) fail(s.line,"expected expression beside " + sign);
        if (trace.on) {
            trace.parts[{s.line,text}] = {left,right,sign};
            trace.steps[{s.line,"[]"}] = "[0]"; // It can become List[T]() below.
        }
        const string type = Expression(left,s.line,env,u,p).evaluate().type;
        if (right == "[]" && list_type(type)) right = type + "()";
        const string other = Expression(right,s.line,env,u,p).evaluate().type, id = std::to_string(p.temp_id++);
        const string a = "__nave_m_left" + id, b = "__nave_m_right" + id;
        const bool whole = primitive(type) || primitive(other); // Others are compared by all that is in them.
        if (!whole && (type != other || (sign != "==" && sign != "!="))) fail(s.line,"cannot compare " + type + " and " + other);
        steps = {{"let",a,left,s.line,{},{}},{"let",b,right,s.line,{},{}}};
        test = whole ? a + " " + sign + " " + b : "toJson(" + a + ") " + sign + " toJson(" + b + ")";
        const string both = sign == "==" ? said(left + " is ") + " + toJson(" + a + ") + \", not \" + toJson(" + b + ")"
                          : said(text + " is false, " + left + " is ") + " + toJson(" + a + ")";
        message = start + " + " + both;
    }
    else if (const string type = Expression(text,s.line,env,u,p).evaluate().type; type != "Bool")
        fail(s.line,"a line of a test must be true or false, this is " + type);
    steps.push_back({"if","","not (" + test + ")",s.line,{{"return","",message,s.line,{},{}}},{}});
    return steps;
}
// A test that uses try fails when there is no value.
string try_failure(const Stmt &s, const string &call, const string &error) {
    return quoted(result_mark + std::to_string(s.line) + " " + readable(s.line,call) + " failed" + (error.empty() ? "" : ": ")) + (error.empty() ? "" : " + " + error);
}
bool own_file(const Program &p, int line) { return !Corrections::in_library(p.modules.files[p.modules.owners.at(static_cast<size_t>(line)-1)].path.string()); }
// Add the unit that runs a test by its number.
vector<string> add_runner(Program &p) {
    vector<string> tests;
    for (const auto &name : p.order) if (!p.units.at(name).test.empty() && own_file(p,p.units.at(name).line)) tests.push_back(name);
    if (tests.empty()) return tests;
    Unit u;
    u.name = runner;
    u.output = "Text";
    u.uses = capabilities;
    u.line = u.end = u.out_line = p.units.at(tests[0]).line;
    u.generated = true;
    u.inputs = {{"n","Int"}};
    for (size_t i=0; i<tests.size(); ++i)
        u.body.push_back({"if","","n == " + std::to_string(i),u.line,{{"return","",tests[i] + "()",u.line,{},{}}},{}});
    u.body.push_back({"return","",quoted(passed),u.line,{},{}});
    p.units[runner] = u;
    p.order.push_back(runner);
    return tests;
}
// All that a test depends on. Effects are false when it only depends on the program.
string test_fingerprint(const Program &p, const string &test, const string &compiler, bool &effects) {
    std::set<string> units = {test}, records;
    vector<string> open = {test}, types;
    effects = false;
    while (!open.empty()) {
        const Unit &u = p.units.at(open.back());
        open.pop_back();
        if (u.test.empty() && !u.uses.empty()) effects = true;
        for (const auto *deps : {&u.deps,&u.implied}) for (const auto &dep : *deps) if (units.insert(dep).second) open.push_back(dep);
        for (const auto &type : u.type_deps) if (records.insert(type).second) types.push_back(type);
    }
    while (!types.empty()) {
        const Record &r = p.records.at(types.back());
        types.pop_back();
        for (const auto &field : r.fields) {
            const string type = inner_type(field.second);
            if (p.records.count(type) && records.insert(type).second) types.push_back(type);
        }
    }
    // Two different sums make it unlikely that a change is missed.
    Fingerprint first, second;
    second.value = 0x9e3779b97f4a7c15ull;
    auto add = [&](const string &text) { first.add(text); second.add(text); second.value = second.value * 31 + 7; };
    add(compiler);
    auto source = [&](const string &name, int line, int end, bool generated) {
        const Module &module = p.modules.files[p.modules.owners.at(static_cast<size_t>(line)-1)];
        add(name);
        if (generated) return;
        add(module.path.string());
        // Names lead elsewhere when an import changes.
        for (const auto &item : module.imports) { add(item.first); add(p.modules.files[item.second].path.string()); }
        for (int n=line; n<=end; ++n) { const string text = trim(strip_comment(p.source.at(static_cast<size_t>(n)-1))); if (!text.empty()) add(text); }
    };
    for (const auto &name : units) { const Unit &u = p.units.at(name); source(u.test.empty() ? name : u.test,u.line,u.end,u.generated); }
    for (const auto &name : records) { const Record &r = p.records.at(name); source(name,r.line,r.end,false); }
    return first.str() + "-" + second.str();
}
// The fingerprints of tests that passed, in the same directory as stored programs.
struct Passed {
    fs::path file;
    std::set<string> known;
    vector<string> lines;
    explicit Passed(const fs::path &directory) {
        if (directory.empty()) return;
        file = directory / "tests";
        std::ifstream in(file);
        for (string line; std::getline(in,line);) if (known.insert(line).second) lines.push_back(line);
    }
    void add(const vector<string> &now) {
        if (file.empty() || now.empty()) return;
        for (const auto &line : now) if (known.insert(line).second) lines.push_back(line);
        const size_t limit = 20000, from = lines.size() > limit ? lines.size() - limit : 0;
        const fs::path part = file.string() + "." + std::to_string(process_id()) + ".part";
        std::error_code ignored;
        {
            std::ofstream out(part,std::ios::trunc);
            for (size_t i=from; i<lines.size(); ++i) out << lines[i] << "\n";
            out.close();
            if (!out) { fs::remove(part,ignored); return; }
        }
        fs::rename(part,file,ignored);
    }
};
struct Outcome { string output; int status = 0; bool late = false; };
// Run the program once for each number, a few at the same time.
void run_tests(const fs::path &exe, const vector<size_t> &numbers, size_t together, std::map<size_t,Outcome> &outcomes) {
#ifdef _WIN32
    (void)together;
    for (size_t number : numbers) {
        Outcome &now = outcomes[number];
        FILE *pipe = _popen((shell_arg(exe.string()) + " " + std::to_string(number) + " 2>&1").c_str(),"r");
        if (!pipe) throw Error("cannot run the tests");
        char buffer[4096];
        for (size_t n; (n = fread(buffer,1,sizeof buffer,pipe));) now.output.append(buffer,n);
        now.status = _pclose(pipe);
    }
#else
    struct Child { pid_t pid; int from; size_t number; std::chrono::steady_clock::time_point end; };
    vector<Child> children;
    size_t next = 0;
    while (next < numbers.size() || !children.empty()) {
        while (next < numbers.size() && children.size() < together) {
            int ends[2];
            if (pipe(ends)) throw Error("cannot run the tests");
            const string number = std::to_string(numbers[next]), path = exe.string();
            std::cout.flush();
            const pid_t pid = fork();
            if (pid < 0) throw Error("cannot run the tests");
            if (!pid) {
                setpgid(0,0);
                const int nothing = ::open("/dev/null",O_RDONLY);
                dup2(nothing,0); dup2(ends[1],1); dup2(ends[1],2);
                close(ends[0]); close(ends[1]); close(nothing);
                execl(path.c_str(),path.c_str(),number.c_str(),static_cast<char *>(nullptr));
                _exit(127);
            }
            close(ends[1]);
            fcntl(ends[0],F_SETFD,FD_CLOEXEC);
            children.push_back({pid,ends[0],numbers[next++],std::chrono::steady_clock::now() + std::chrono::seconds(10)});
        }
        vector<pollfd> waiting;
        for (const auto &child : children) waiting.push_back({child.from,POLLIN,0});
        poll(waiting.data(),waiting.size(),100);
        const auto now = std::chrono::steady_clock::now();
        for (size_t i=children.size(); i-- > 0;) {
            Child child = children[i];
            Outcome &outcome = outcomes[child.number];
            bool done = false;
            if (waiting[i].revents) {
                char buffer[65536];
                const ssize_t n = read(child.from,buffer,sizeof buffer);
                if (n > 0) { outcome.output.append(buffer,static_cast<size_t>(n)); if (outcome.output.size() > 4000000) outcome.output.erase(0,2000000); }
                else done = true;
            }
            if (!done && now > child.end) { done = outcome.late = true; kill(-child.pid,SIGKILL); }
            if (!done) continue;
            close(child.from);
            int status = 0;
            waitpid(child.pid,&status,0);
            outcome.status = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
            children.erase(children.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
#endif
}
// Build and run the tests that a change can affect. Returns the exit status.
int test_program(Program &p, const string &code, const vector<string> &tests, const vector<string> &wanted, bool all,
                 const string &backend, const fs::path &store, const string &compiler, bool required) {
    if (tests.empty()) { std::cout << (required ? "no tests, write some as test \"name\" with lines that must be true and end\n" : "OK\n"); return required ? 1 : 0; }
    Passed known(store);
    auto calls = [&](const Unit &u, const string &word) {
        const string selected = p.modules.select(word);
        const auto others = selected.empty() ? p.modules.elsewhere(word) : vector<string>{};
        return std::any_of(u.deps.begin(),u.deps.end(),[&](const string &dep) {
            return dep == selected || std::find(others.begin(),others.end(),p.modules.display_name(dep)) != others.end(); });
    };
    vector<size_t> chosen, alone;
    std::map<size_t,string> sums;
    size_t unchanged = 0;
    for (size_t i=0; i<tests.size(); ++i) {
        const Unit &u = p.units.at(tests[i]);
        if (!wanted.empty() && std::none_of(wanted.begin(),wanted.end(),[&](const string &word) {
                return u.test.find(word) != string::npos || calls(u,word); })) continue;
        bool effects;
        const string sum = test_fingerprint(p,tests[i],compiler + (backend == "c" ? ":c" : ":native"),effects);
        if (!all && !effects && known.known.count(sum)) { ++unchanged; continue; }
        if (!effects) sums[i] = sum;
        (effects ? alone : chosen).push_back(i);
    }
    const size_t count = chosen.size() + alone.size();
    if (!count && !unchanged) throw Error("no test has this in its name or calls it");
    auto tests_of = [](size_t n) { return std::to_string(n) + (n == 1 ? " test" : " tests"); };
    std::map<size_t,Outcome> outcomes;
    if (count) {
        // Only what these tests need is compiled.
        Unit &run = p.units.at(runner);
        run.deps.clear();
        for (const auto *list : {&chosen,&alone}) for (size_t i : *list) run.deps.insert(tests[i]);
        run.body.erase(std::remove_if(run.body.begin(),run.body.end(),[&](const Stmt &s) { return s.kind == "if" && !run.deps.count(s.yes[0].expr.substr(0,s.yes[0].expr.size()-2)); }),run.body.end());
        TempDir tmp;
        const fs::path exe = tmp.path / "tests";
        bool built = false;
        if (backend != "c") {
            try { build_direct(p,runner,exe); built = true; }
            catch (const NativeUnsupported &) { if (backend == "native") throw; }
        }
        if (!built) build_via_c(p,executable_source(code,run),exe,tmp.path);
        run_tests(exe,chosen,std::max(2u,std::min(8u,std::thread::hardware_concurrency())),outcomes);
        run_tests(exe,alone,1,outcomes); // These may use the same files.
    }
    size_t failed = 0;
    vector<string> good;
    for (auto &item : outcomes) {
        const Unit &u = p.units.at(tests[item.first]);
        string &output = item.second.output;
        const size_t mark = output.rfind(result_mark);
        string found = mark == string::npos ? "" : output.substr(mark);
        while (!found.empty() && found.back() == '\n') found.pop_back();
        if (!item.second.status && found == passed) {
            if (sums.count(item.first)) good.push_back(sums[item.first]);
            continue;
        }
        if (++failed > 20) continue;
        auto place = [&](int line) { const auto &at = locations.at(static_cast<size_t>(line)-1); return at.path + ":" + std::to_string(at.line) + ": "; };
        int line = u.line;
        string message;
        if (item.second.late) message = "test " + u.test + " took longer than 10 seconds";
        else if (!item.second.status && !found.empty()) {
            found = found.substr(result_mark.size());
            line = std::stoi(found);
            message = found.substr(found.find(' ')+1);
            output.resize(mark);
        } else message = "test " + u.test + " stopped";
        if (message.size() > 1000) { size_t end = 1000; while (end && (static_cast<unsigned char>(message[end]) & 0xc0) == 0x80) --end; message = message.substr(0,end) + "..."; }
        std::cout << place(line) << message << "\n";
        // What the test printed, and the reason why it stopped.
        if (output.size() > 1000) { size_t from = output.size() - 1000; while (from < output.size() && (static_cast<unsigned char>(output[from]) & 0xc0) == 0x80) ++from; output = "..." + output.substr(from); }
        if (!trim(output).empty()) std::cout << output << (output.back() == '\n' ? "" : "\n");
    }
    if (failed > 20) std::cout << failed - 20 << " more\n";
    known.add(good);
    if (failed) { std::cout << failed << " of " << tests_of(count) << " failed\n"; return 1; }
    std::cout << "OK, " << (count ? tests_of(count) : "") << (count && unchanged ? ", " : "") << (unchanged ? std::to_string(unchanged) + " unchanged" : "") << "\n";
    return 0;
}
