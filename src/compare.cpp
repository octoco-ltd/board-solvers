// compare.cpp: two answers of the same solver side by side, such as before and after a change to a board. What --help says is right below.
#include "parts/facts.hpp"
#include "parts/json.hpp"
#include "parts/tool.hpp"
#include <array>
#include <set>
#include <sstream>

static const char* const kOptions = R"help(
compare before.json after.json [--worse 1] [--all] [--answer c.json]

What got better and what got worse from one version of a board to the next. Both files come from --answer of the same program (dc, ac or circuit), asked the same question.

It pairs pins, parts and nets by their names, never by where they lie: a part that got another name is one that is gone and one that is new, and it says so. Two facts of one name, such as two limits
in ohms on one pair of pins, are told apart by their order in the file: the second is #2.
Volts of a pin are against the first pin of its net in the question. Where the two answers took other pins there, both are brought to one and the line says which; where that can't be done, a note says so.
When the two were asked with other currents, the first line says so: then better and worse say nothing about the board.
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
    // Of a circuit. Whether more volts are good, only its limits can tell
    {"meas", {"of"}, {{"is", "off", 0}}},
    {"rest", {"of"}, {{"volts", "off", 0}, {"amps", "off", 0}, {"watts", "off", 0}, {"celsius", "off", 0}, {"is", "off", 0}}},
    {"time", {"of"}, {{"highest", "off highest", 0}, {"lowest", "off lowest", 0}, {"ends", "off ends", 0}}},
    {"again", {"of"}, {{"average", "off average", 0}, {"ripple", "off ripple", 0}, {"rms", "off rms", 0}}},
    {"settled", {"of"}, {{"after", "off after", -1}}},
    {"hertz", {"of", "at"}, {{"size", "off size", 0}}},
    {"peak", {"of"}, {{"size", "off size", 0}, {"at", "off at", 0}}},
    {"drops", {"of"}, {{"at", "off at", 0}}},
    {"loses", {"of"}, {{"watts", "off watts", -1}}},
    {"gives", {"of"}, {{"watts", "off watts", -1}}},
    {"loop", {"of"}, {{"degrees left", "off degrees", 1}, {"hertz", "off hertz", 0}}},
    {"noise", {"of", "from", "to"}, {{"rms", "off rms", -1}}},
    {"share", {"of"}, {{"good %", "", 1}}},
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
            std::string v = j->word;
            if (j->kind == Json::number) for (int digits = 4; digits <= 17; digits++) { char format[8]; snprintf(format, sizeof format, "%%.%dg", digits); v = printed(format, j->value); if (strtod(v.c_str(), nullptr) == j->value) break; }  // as it is in the file
            name += (key == std::string("to") ? " to " : key == k.name[0] ? " " : key == std::string("against") ? " against " : "  " + std::string(key) + " ") + v;
        }
        // Several limits can be on one place: in ohms, volts or A/mm2
        if (std::string(k.fact) == "limit") for (const char* of : {"ohms", "volts", "A/mm2"}) if (f.get(of)) name += "  " + std::string(of);
        std::string next = name;  // two of one name are told apart by their order in the file
        for (int i = 2; all.contains(next); i++) next = name + "  #" + std::to_string(i);
        all.emplace(next, &f);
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
// The amps that the question gave: at pins, and of the lines that drive. By name, so that two answers to one question have the same
std::map<std::string, double> asked(const Json& facts) {
    std::map<std::string, double> all;
    for (const Json& f : facts.all) if (const std::string kind = f.str("fact"); f.get("amps")) {
        if (kind == "pin") all["at " + f.str("pin") + " in state " + f.str("state")] = f.num("amps");
        else if (kind == "seen" || kind == "meter" || (kind == "part" && f.get("asked"))) all["from " + f.str("from") + " to " + f.str("to") + " in state " + f.str("state")] = f.num("amps");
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
    Called to("compare", argc, argv);
    const bool every = to.flag("--all");
    const std::string answer_to = to.text("--answer", "a file");
    const double allowed = to.number("--worse", 1, 0, 1e9);
    const std::vector<std::string> files = to.rest(2, "compare before.json after.json [--worse 1] [--all] [--answer c.json]");
    if (to.wrong()) return 2;
    if (!answer_to.empty()) may_write(answer_to, files);
    answer_file() = answer_to;
    const Json a = Json::read(slurp(files[0])), b = Json::read(slurp(files[1]));
    const Json *x = a.get("facts"), *y = b.get("facts");
    if (!x || !y || x->kind != Json::list || y->kind != Json::list) throw std::runtime_error("one of the two isn't an answer of ours: it has no facts");
    Facts facts;
    if (!every) facts.screen(kScreen, {"worse", "gone", "new", "better", "note", "same", "other"});
    const auto states = [](const Json& j) { std::string t; if (const Json* s = j.get("states")) for (const Json& w : s->all) t += " " + w.word; return t; };
    if (states(a) != states(b)) facts.add("note").s("  ", "text", "the two were asked about other states:" + states(a) + ", and" + states(b)).say();
    const auto amps_was = asked(*x), amps_is = asked(*y);
    const auto source = [](const Json& facts) { for (const Json& f : facts.all) if (f.str("fact") == "by") return f.str("program") + " " + f.str("source"); return std::string(); };
    if (const std::string one = source(*x), other = source(*y); !one.empty() && !other.empty() && one != other) facts.add("note").s("  ", "text", "the two were answered by " + one + " and by " + other + ": what differs can come from that, and not from the board").must().say();
    for (const auto& [name, amps] : amps_was) if (const auto other = amps_is.find(name); other != amps_is.end() && other->second != amps) {
        facts.add("note").s("  ", "text", "the two were asked with other currents, such as " + printed("%g", amps) + " and " + printed("%g", other->second) + " A " + name + ": better and worse say nothing about the board").must().say();
        break;
    }
    bool worse = false;
    size_t same = 0, compared = 0;
    const auto weigh = [&](const std::string& name, const char* what, double was, double is, double unsure, int good, const std::string& against = "") {
        compared++;
        const bool room = std::string(what) == "room %";
        const double from = good < 0 ? std::abs(was) : was, to = good < 0 ? std::abs(is) : is, moved = std::abs(to - from), part = room ? moved / 100 : moved / std::max(std::abs(from), 1e-300);
        if (!(moved > unsure) || !(part > 1e-3)) { same++; return; }
        const bool better = good * (to - from) > 0;
        worse |= good && !better && 100 * part > allowed;
        auto fact = facts.add(good == 0 ? "other" : better ? "better" : "worse");
        fact.rank(part).s("  ", "name", name).s("  ", "what", what).n(" ", "before", was, "%.5g").n(" to ", "after", is, "%.5g");
        if (!room) fact.n("  ", "%", 100 * part, "%.3g").text(to > from ? "% more" : "% less");  // a part of a part says nothing
        if (!against.empty()) fact.s("  against ", "against", against);
        fact.say();
    };
    const Unsure off_was(*x), off_is(*y);
    std::map<std::array<std::string, 4>, std::string> apart;  // pins whose volts can't be compared: by net, state, and the pin that each file has them against
    for (const Kind& k : kKinds) {
        const Named was = named(*x, k), is = named(*y, k);
        for (const auto& [name, f] : was) {
            const auto g = is.find(name);
            if (g == is.end()) { facts.add("gone").s("  ", "name", name).say(); continue; }
            // The volts of a pin are against the first pin of its net, which hangs on the order of the question's lines. Where the two answers took different ones, the volts of one come
            // against the pin of the other by taking off those of that pin in the same file: where copper joins the two there
            double less_was = 0, less_is = 0, rounded = 0;
            std::string against;
            if (const std::string one = f->str("against"), other = g->second->str("against"); std::string(k.fact) == "pin" && one != other) {
                const auto named_as = [&](const std::string& pin) { return "pin " + pin + "  net " + f->str("net") + "  state " + f->str("state"); };
                const auto at = [&](const Named& all, const std::string& pin, const std::string& own) -> const Json* {
                    const auto r = all.find(named_as(pin));
                    return r != all.end() && r->second->str("against") == own ? r->second : nullptr;
                };
                // The first file's pin, if the second one has it. It has to be on the same copper there: else the copper was cut between the two
                if (const Json* r = at(is, one, other)) less_is = r->num("volts"), against = one;
                else if (const Json* q = is.contains(named_as(one)) ? nullptr : at(was, other, one)) less_was = q->num("volts"), against = other;
                else { std::string& pins = apart[{f->str("net"), f->str("state"), one, other}]; pins += (pins.empty() ? "" : ", ") + f->str("pin"); continue; }
                rounded = 1e-5 * (std::abs(less_was) + std::abs(less_is));  // the file has six digits
            }
            for (const Measure& m : k.measures) {
                const double u = f->num(m.what), v = g->second->num(m.what);
                if (std::isnan(u) || std::isnan(v)) continue;
                const bool looked_at = g->second->str("verdict") == "accepted";  // somebody looked at it and found it good: less room there is no news
                weigh(name, m.what, u - less_was, v - less_is, off_was(*f, m) + off_is(*g->second, m) + rounded, looked_at ? 0 : m.good, against);
            }
            if (std::string(k.fact) == "limit") if (const std::string u = f->str("verdict"), v = g->second->str("verdict"); u != v) {
                const bool bad = v != "kept" && v != "accepted", found_good = u == "kept" && v == "accepted";  // not kept, but somebody looked at it: neither way
                worse |= bad && (u == "kept" || u == "accepted");
                facts.add(found_good ? "other" : bad ? "worse" : "better").rank(1e9).s("  ", "name", name).s("  was ", "before", u).s(", is ", "after", v).say();
            }
        }
        for (const auto& [name, f] : is) if (!was.contains(name)) facts.add("new").s("  ", "name", name).say();
    }
    const auto grows = [](const Json& all) { for (const Json& f : all.all) if (f.str("fact") == "grows") return true; return false; };
    const auto stays = [](const Json& all) { for (const Json& f : all.all) if (f.str("fact") == "stable") return true; return false; };
    if (stays(*x) && grows(*y)) { compared++; worse = true; facts.add("worse").rank(1e9).s("  ", "name", "stable").s("  was ", "before", "stable").s(", is ", "after", "a swing that grows").say(); }
    if (grows(*x) && stays(*y)) { compared++; facts.add("better").rank(1e9).s("  ", "name", "stable").s("  was ", "before", "a swing that grows").s(", is ", "after", "stable").say(); }
    for (const auto& [of, pins] : apart) facts.add("note").s("  ", "text", "volts of " + pins + " on net " + of[0] + " in state " + of[1] + " aren't compared: the first file has them against " + of[2] + ", the second against " + of[3] + ", and there is no telling what lies between those two").say();
    const auto u = most_loaded(*x), v = most_loaded(*y);
    for (const auto& [name, m] : u) if (const auto g = v.find(name); g != v.end()) weigh(name, "A/mm2", m.first, g->second.first, m.second + g->second.second, -1);
    if (!compared && apart.empty()) throw std::runtime_error("nothing in the two has the same name");
    facts.add("same").n("  ", "numbers", double(same)).text(" numbers").say();
    if (!answer_to.empty()) {
        std::string all;
        for (const std::string& f : facts.all) all += (all.empty() ? "\n" : ",\n") + f;
        write(answer_to, "{\"before\":" + in_quotes(files[0]) + ",\"after\":" + in_quotes(files[1]) + ",\"facts\":[" + all + "\n]}\n", files);
    }
    facts.out();
    return worse ? 3 : 0;
} catch (const std::exception& e) { return cant(e); }
