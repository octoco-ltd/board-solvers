// compare.cpp: two answers of the same solver side by side, such as before and after a change to a board. What --help says is right below.
#include "parts/facts.hpp"
#include "parts/json.hpp"
#include "parts/tool.hpp"
#include <array>
#include <set>
#include <sstream>

static const char* const kOptions = R"help(
compare before.json after.json [--worse 1] [--all] [--answer c.json]

What got better and what got worse from one version of a board to the next. Both files come from --answer of the same program (dc or ac), asked the same question.

It pairs pins, parts and nets by their names, never by where they lie: a part that got another name is one that is gone and one that is new, and it says so.
A number counts as changed only when it moved by more than both answers can be off, and by more than 0.1%. The volts of a pin can be off by as large a part of the most in their net as the heat of that net.
The room of a limit is a part of that limit: from 5% to 4% is 1% worse.
--worse: percent. It ends with 3 when anything got worse by more than this, or when a limit isn't kept that was kept before. Without it 1.
--all: every line. Without it no more than fit on a screen, those that moved most first.

better  pin U3.1  state on  volts -0.12 to -0.081  32.5% less
worse   seen U1.1 to U1.2  state on  hertz 1e+07  ohms 0.031 to 0.035  12.9% more
other   part C4.1 to C4.2  state on  hertz 1e+07  amps 0.62 to 0.71  14.5% more       neither good nor bad by itself
gone    pin C7.1  state on                                                              only in the first one
new     pin C9.1  state on                                                              only in the second one
same    212 numbers

It ends with 0, 1 when it can't compare them (it says why), 2 when it was called in a wrong way, or 3 as above.
)help";

namespace {
struct Measure { const char *what, *off; int good; };  // good: -1 when less of it is better, 1 when more is, 0 when nobody can say
struct Kind { const char* fact; std::vector<const char*> name; std::vector<Measure> measures; };
// What names a fact, and what of it can get better
const std::vector<Kind> kKinds = {
    {"limit", {"from", "to", "state"}, {{"room %", "", 1}}},
    {"net", {"net", "state"}, {{"heat", "off %", -1}}},
    {"pin", {"pin", "net", "state"}, {{"volts", "", -1}}},
    {"part", {"from", "to", "state", "hertz"}, {{"volts", "off volts", 0}, {"amps", "off amps", 0}}},
    {"why", {"pin", "against", "state"}, {{"copper takes", "off", -1}}},
    {"seen", {"from", "to", "state", "hertz"}, {{"ohms", "off ohms", -1}, {"henries", "off henries", -1}, {"size", "off size", -1}}},
    {"meter", {"from", "to", "state", "hertz"}, {{"volts", "off volts", -1}}},
    {"pair", {"from", "to", "with", "and", "hertz"}, {{"henries", "off henries", 0}, {"link %", "off link %", 1}}},
    {"back", {"net", "state", "hertz"}, {{"half within mm", "10%", -1}}},  // it doesn't say how far off that is
    {"farads", {"from", "to"}, {{"farads", "off farads", 0}}},
};
std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("no file " + path);
    std::stringstream s; s << f.rdbuf(); return s.str();
}
using Named = std::map<std::string, const Json*>;
Named named(const Json& facts, const Kind& k) {
    Named all;
    for (const Json& f : facts.all) if (f.str("fact") == k.fact) {
        std::string name = k.fact;
        for (const char* key : k.name) {
            const Json* j = f.get(key);
            if (!j) continue;
            const std::string v = j->kind == Json::number ? printed("%.4g", j->value) : j->word;
            name += (key == std::string("to") ? " to " : key == k.name[0] ? " " : key == std::string("against") ? " against " : "  " + std::string(key) + " ") + v;
        }
        all.try_emplace(name, &f);
    }
    return all;
}
// The most that any track, via, leg or area of a net carries: they have no names of their own
std::map<std::string, std::pair<double, double>> most_loaded(const Json& facts) {
    std::map<std::string, std::pair<double, double>> all;
    for (const Json& f : facts.all) for (const char* what : {"track", "via", "leg", "area"}) if (f.str("fact") == what) {
        const double dense = f.num("A/mm2"), amps = f.num("amps", f.num("amps for each mm")), off = f.num("off", 0);
        auto& m = all[std::string("most loaded ") + what + " of " + f.str("net") + "  state " + f.str("state")];
        if (dense > m.first) m = {dense, amps > 0 ? dense * off / amps : 0};
    }
    return all;
}
// How far off each number of a fact can be
class Unsure {
public:
    explicit Unsure(const Json& facts) {
        for (const Json& f : facts.all) if (f.str("fact") == "pin") { double& m = most[f.str("net") + "\n" + f.str("state")]; m = std::max(m, std::abs(f.num("volts", 0))); }
        for (const Json& f : facts.all) if (f.str("fact") == "net") if (const auto m = most.find(f.str("net") + "\n" + f.str("state")); m != most.end()) m->second *= f.num("off %", 0) / 100;
    }
    double operator()(const Json& f, const Measure& m) const {
        const std::string off = m.off, kind = f.str("fact");
        if (kind == "pin") { const auto v = most.find(f.str("net") + "\n" + f.str("state")); return v == most.end() ? 0 : v->second; }
        if (kind == "limit") return 100 * f.num("off", 0) / std::abs(f.num("allowed"));
        const double by = off == "10%" ? 10 : f.num(off, 0);
        return off.ends_with("%") && off != "off link %" ? by / 100 * std::abs(f.num(m.what)) : by;  // (that one is itself in percent)
    }
private:
    std::map<std::string, double> most;  // of each net and state: volts
};
}  // namespace

int main(int argc, char** argv) try {
    if (helped(argc, argv, {{"options", kOptions}})) return 0;
    std::vector<std::string> files;
    std::string answer_to;
    double allowed = 1;
    bool every = false, wrong = false;
    for (int i = 1; i < argc; i++) {
        const std::string w = argv[i];
        if (w == "--all") every = true;
        else if (w == "--answer" && given(argc, argv, i)) answer_to = argv[++i];
        else if (w == "--worse" && given(argc, argv, i)) { char* end; allowed = strtod(argv[++i], &end); wrong |= *end || !(allowed >= 0); }
        else if (w.starts_with("--")) wrong = true;
        else files.push_back(w);
    }
    if (wrong || files.size() != 2) { fputs("compare before.json after.json [--worse 1] [--all] [--answer c.json]: compare --help says all of it\n", stderr); return 2; }
    if (!answer_to.empty()) may_write(answer_to, files);
    const Json a = Json::read(slurp(files[0])), b = Json::read(slurp(files[1]));
    const Json *x = a.get("facts"), *y = b.get("facts");
    if (!x || !y || x->kind != Json::list || y->kind != Json::list) throw std::runtime_error("one of the two isn't an answer of ours: it has no facts");
    Facts facts;
    if (!every) facts.screen(kScreen, {"worse", "gone", "new", "better", "note", "same", "other"});
    const auto states = [](const Json& j) { std::string t; if (const Json* s = j.get("states")) for (const Json& w : s->all) t += " " + w.word; return t; };
    if (states(a) != states(b)) facts.add("note").s("  ", "text", "the two were asked about other states:" + states(a) + ", and" + states(b)).say();
    bool worse = false;
    size_t same = 0, compared = 0;
    const auto weigh = [&](const std::string& name, const char* what, double was, double is, double unsure, int good) {
        compared++;
        const bool room = std::string(what) == "room %";
        const double from = good < 0 ? std::abs(was) : was, to = good < 0 ? std::abs(is) : is, moved = std::abs(to - from), part = room ? moved / 100 : moved / std::max(std::abs(from), 1e-300);
        if (!(moved > unsure) || !(part > 1e-3)) { same++; return; }
        const bool better = good * (to - from) > 0;
        worse |= good && !better && 100 * part > allowed;
        auto fact = facts.add(good == 0 ? "other" : better ? "better" : "worse");
        fact.rank(part).s("  ", "name", name).s("  ", "what", what).n(" ", "before", was, "%.5g").n(" to ", "after", is, "%.5g");
        if (room) fact.say();  // a part of a part says nothing
        else fact.n("  ", "%", 100 * part, "%.3g").text(to > from ? "% more" : "% less").say();
    };
    const Unsure off_was(*x), off_is(*y);
    for (const Kind& k : kKinds) {
        const Named was = named(*x, k), is = named(*y, k);
        for (const auto& [name, f] : was) {
            const auto g = is.find(name);
            if (g == is.end()) { facts.add("gone").s("  ", "name", name).say(); continue; }
            for (const Measure& m : k.measures) {
                const double u = f->num(m.what), v = g->second->num(m.what);
                if (std::isnan(u) || std::isnan(v)) continue;
                weigh(name, m.what, u, v, off_was(*f, m) + off_is(*g->second, m), m.good);
            }
            if (std::string(k.fact) == "limit") if (const std::string u = f->str("verdict"), v = g->second->str("verdict"); u != v) {
                const bool bad = v != "kept" && v != "accepted";
                worse |= bad && (u == "kept" || u == "accepted");
                facts.add(bad ? "worse" : "better").rank(1e9).s("  ", "name", name).s("  was ", "before", u).s(", is ", "after", v).say();
            }
        }
        for (const auto& [name, f] : is) if (!was.contains(name)) facts.add("new").s("  ", "name", name).say();
    }
    const auto u = most_loaded(*x), v = most_loaded(*y);
    for (const auto& [name, m] : u) if (const auto g = v.find(name); g != v.end()) weigh(name, "A/mm2", m.first, g->second.first, m.second + g->second.second, -1);
    if (!compared) throw std::runtime_error("nothing in the two has the same name");
    facts.add("same").n("  ", "numbers", double(same)).text(" numbers").say();
    if (!answer_to.empty()) {
        std::string all;
        for (const std::string& f : facts.all) all += (all.empty() ? "\n" : ",\n") + f;
        write(answer_to, "{\"before\":" + in_quotes(files[0]) + ",\"after\":" + in_quotes(files[1]) + ",\"facts\":[" + all + "\n]}\n", files);
    }
    facts.out();
    return worse ? 3 : 0;
} catch (const std::exception& e) { fflush(stdout); fprintf(stderr, "can't: %s\n", e.what()); return 1; }
