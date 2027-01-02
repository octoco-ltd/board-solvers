// netlist.hpp: a circuit from a SPICE file, in the words of ngspice, LTspice and PSpice where those say the same. Subcircuits are written out, sums are read, and every word is known or refused by name:
// a word that is skipped in silence is how a simulation gives a wrong answer that looks right.
//
//   Netlist n = read_netlist("board.cir");
//   n.parts, n.nodes, n.models      what there is, with the numbers worked out
//   n.runs                          what its own cards ask for: .op, .tran, .ac, .meas
//   n.notes, n.odd                  what it took for granted, and what may be a slip
#pragma once
#include "formula.hpp"
#include "measured.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// What a source does over time
struct Wave {
    enum Kind { Steady, Pulse, Sine, Exponential, Points, Modulated } kind = Steady;
    std::vector<double> a;  // as SPICE has them, with what was left out filled in
    std::vector<char> left_out{};  // which of `a` nobody gave, or gave as 0 s for an edge: those hang on how long a run takes
    double later = 0, again = -1, many = 0;  // points: so much later, and from that moment on over and over; a pulse: so many of them, and then no more. 0: no end
    // What was left out, as SPICE has it: an edge as long as the step of .tran, a sine with one turn in the run. But an edge that nobody gave is never longer than a thousandth of what stands between two of them: who leaves it out means at once
    void fill(double step, double stop) {
        if (left_out.empty()) return;
        const auto set = [&](size_t i, double w) { if (left_out[i]) a[i] = w; };
        const double usual = step > 0 ? step : stop / 1000;
        if (kind == Pulse) {
            set(2, 0); set(6, 0); set(5, stop);
            double room = a[5];
            if (a[6] > 0) room = std::min(room, a[6] - a[5]);
            const double edge = room > 0 ? std::min(usual, room / (step > 0 ? 1000 : 10000)) : usual;
            set(3, edge); set(4, edge);
        } else if (kind == Sine) { set(2, 1 / stop); set(3, 0); set(4, 0); set(5, 0); }
        else if (kind == Exponential) { set(2, 0); set(3, usual); set(4, a[2] + usual); set(5, usual); }
        else if (kind == Modulated) { set(2, 1 / stop); set(3, 0); set(4, 1 / stop); }
    }
    double top() const {  // where it gets furthest from 0, with its sign: what somebody means with "a supply of 5 V" that comes up, or a sine of 325 V
        double most = 0;
        const auto see = [&](double v) { if (std::abs(v) > std::abs(most)) most = v; };
        if (kind == Points) for (size_t i = 1; i < a.size(); i += 2) see(a[i]);
        else if (kind == Sine || kind == Modulated) { see(a[0] + std::abs(a[1])); see(a[0] - std::abs(a[1])); }
        else if (kind != Steady) { see(a[0]); see(a[1]); } else if (!a.empty()) see(a[0]);
        return most;
    }
    double at(double t) const {
        constexpr double turn = 6.28318530717958647693;
        switch (kind) {
            case Steady: return a.empty() ? 0 : a[0];
            case Pulse: {  // low high delay rise fall on period
                if (t < a[2] || (many > 0 && t >= a[2] + many * a[6])) return a[0];
                const double in = a[6] > 0 ? std::fmod(t - a[2] + 1e-12 * a[6], a[6]) - 1e-12 * a[6] : t - a[2];
                if (in < a[3]) return a[0] + (a[1] - a[0]) * std::max(in, 0.) / a[3];
                if (in < a[3] + a[5]) return a[1];
                if (in < a[3] + a[5] + a[4]) return a[1] + (a[0] - a[1]) * (in - a[3] - a[5]) / a[4];
                return a[0];
            }
            case Sine: {  // offset size hertz delay damping degrees
                const double p = a[5] / 360 * turn;
                return t < a[3] ? a[0] + a[1] * std::sin(p) : a[0] + a[1] * std::sin(turn * a[2] * (t - a[3]) + p) * std::exp(-(t - a[3]) * a[4]);
            }
            case Exponential: {  // from to delay1 tau1 delay2 tau2
                double v = a[0];
                if (t > a[2]) v += (a[1] - a[0]) * -std::expm1(-(t - a[2]) / a[3]);
                if (t > a[4]) v += (a[0] - a[1]) * -std::expm1(-(t - a[4]) / a[5]);
                return v;
            }
            case Points: {
                t -= later;
                const double end = a[a.size() - 2];
                if (again >= 0 && t > end) t = again + std::fmod(t - again, end - again);
                if (t <= a[0]) return a[1];
                if (t >= end) return a[a.size() - 1];
                const size_t i = 2 * after(t);
                return a[i - 1] + (a[i + 1] - a[i - 1]) * (t - a[i - 2]) / (a[i] - a[i - 2]);
            }
            case Modulated: return a[0] + a[1] * std::sin(turn * a[2] * t + a[3] * std::sin(turn * a[4] * t));
        }
        return 0;
    }
    size_t after(double t) const { size_t low = 0, high = a.size() / 2; while (low < high) { const size_t m = (low + high) / 2; if (a[2 * m] > t) high = m; else low = m + 1; } return low; }  // of points: the first one after t
    // The next moment after t at which it has a corner: a step in time ends there. Infinity when there is none
    double corner(double t) const {
        const double near = 1e-9 * std::abs(t) + 1e-18;
        double best = INFINITY;
        const auto try_ = [&](double c) { if (c > t + near && c < best) best = c; };
        if (kind == Pulse) {
            const double period = a[6];
            const double k = period > 0 && t > a[2] ? std::floor((t - a[2]) / period) : 0;
            for (double n : {k - 1, k, k + 1}) if (n >= 0 && (n == 0 || period > 0) && (many == 0 || n < many)) for (double c : {0., a[3], a[3] + a[5], a[3] + a[5] + a[4]}) try_(a[2] + n * period + c);
        } else if (kind == Sine) try_(a[3]);
        else if (kind == Exponential) { try_(a[2]); try_(a[4]); }
        else if (kind == Points) {
            const double end = a[a.size() - 2], round = again >= 0 ? end - again : 0;
            double base = later;
            if (round > 0 && t - later > end) base += round * std::floor((t - later - again) / round);
            for (double b : {base - round, base, base + round}) { for (size_t i = after(t + near - b), n = 0; i < a.size() / 2 && n < 2; i++, n++) if (b == later || a[2 * i] >= again) try_(b + a[2 * i]); if (round == 0) break; }
        }
        return best;
    }
    double slowest() const { return kind == Pulse && a[6] > 0 ? a[6] : kind == Sine && a[2] > 0 ? 1 / a[2] : kind == Modulated ? 1 / std::max(a[2], 1e-30) : kind == Points && again >= 0 ? a[a.size() - 2] - again : INFINITY; }  // how long until it does the same again
};

struct Model { std::string name, kind; std::map<std::string, double> has; std::string where; double of(const char* word, double without) const { const auto f = has.find(word); return f == has.end() ? without : f->second; } bool says(const char* word) const { return has.count(word) > 0; } };

struct Part {
    char kind;                 // r c l v i b(volts or amps by a sum) s(witch) d q m j t; coupled coils are in Netlist::couplings
    std::string name, where;
    std::vector<int> at;       // nodes, -1: ground
    double value = 0;
    Formula sum;               // of b; of r when it changes with volts
    bool volts = false;        // b: it sets volts, not amps
    const Model* model = nullptr;
    std::map<std::string, double> has;
    Wave wave;
    double ac = 0, degrees = 0;
    std::optional<double> begins;  // ic=
    std::string watches;       // w: the source whose amps it looks at
    std::string shown;         // its name as it was written
    std::shared_ptr<const Fitted> fit;  // y: a part from a file of S-parameters
};
struct Coupling { std::string name; std::vector<std::string> coils; double k; std::string where; };
struct Measure { std::string run, name; std::vector<std::string> words; std::string line, where; };
struct Runs {
    bool rest = false;
    struct Time { double step, stop, from = 0, most = 0; bool as_given = false; double looks_every() const { return most > 0 ? std::max(most, stop / 1e5) : stop / 1000; } };  // as_given: uic. looks_every: at what moves by a sum of time
    struct Hertz { char by; double points, from, to; };  // d(ecade) o(ctave) l(inear)
    std::optional<Time> time;
    std::optional<Hertz> hertz;
    struct Noisy { std::string of, source; double from, to; std::string where; };  // source: as if all of it came from there. "": nobody asks
    std::vector<Noisy> noisy;
    std::vector<Measure> measures;
};

struct Netlist {
    std::string title;
    std::vector<std::string> nodes;
    std::map<std::string, int> node_of;
    std::map<std::string, std::string> shown;  // of a node: its name as it was first written
    std::vector<Part> parts;
    std::vector<Coupling> couplings;
    std::deque<Model> models;
    Runs runs;
    std::map<std::string, double> begins, guesses;  // .ic and .nodeset: volts of nodes
    double celsius = 27;
    std::map<std::string, double> params;  // .param of the circuit itself
    std::vector<std::string> notes, odd;
    double rshunt = 0;  // ohms from every node to ground, for who asks for them. 0: none
    std::string node_name(int k) const { if (k < 0) return "0"; const auto f = shown.find(nodes[size_t(k)]); return f == shown.end() ? nodes[size_t(k)] : f->second; }
    std::vector<int> alone() const {  // nodes that nothing is joined to and nothing looks at, such as a pin of a model that it doesn't use
        std::vector<char> used(nodes.size(), 0);
        const auto use = [&](int k) { if (k >= 0 && k < int(nodes.size())) used[size_t(k)] = 1; };  // (a sum that looks at amps has other numbers)
        for (const Part& p : parts) { for (int k : p.at) use(k); for (const auto& l : p.sum.leaves) { use(l.plus); use(l.minus); } }
        std::vector<int> all;
        for (size_t k = 0; k < nodes.size(); k++) if (!used[k]) all.push_back(int(k));
        return all;
    }
    const Part* part(const std::string& name) const { for (const Part& p : parts) if (p.name == name) return &p; return nullptr; }
};

namespace spice {
struct Line { std::string text, where; };
struct Sub {
    std::string name;
    std::vector<std::string> pins;
    std::vector<std::pair<std::string, std::string>> with;  // what its parameters are when nobody says
    std::vector<Line> lines;
    std::vector<std::pair<Line, std::string>> begins;  // .ic and .nodeset: of its own nodes
    const Sub* in = nullptr;  // where it was written
    std::map<std::string, std::shared_ptr<Sub>> subs;
    std::map<std::string, Line> models;
    std::map<std::string, std::pair<std::string, std::string>> sums;  // .param: the sum, and where it stands
    std::map<std::string, Meaning::Function> functions;
};

// Words of a line: separated by blanks, commas and brackets. = is a word of its own, and {a sum} or 'a sum' is one word
// `begins`: where in the line each of them begins
inline std::vector<std::string> words(const std::string& s, std::vector<size_t>* begins = nullptr) {
    std::vector<std::string> w;
    std::string now;
    size_t from = 0;
    const auto add = [&](std::string t, size_t at) { w.push_back(std::move(t)); if (begins) begins->push_back(at); };
    const auto end = [&] { if (!now.empty()) add(std::move(now), from); now.clear(); };
    for (size_t i = 0; i < s.size(); i++) {
        const char c = s[i];
        if (c == '{') { end(); from = i; int deep = 0; do { if (s[i] == '{') deep++; if (s[i] == '}') deep--; now += s[i++]; } while (i < s.size() && deep > 0); i--; end(); }
        else if (c == '\'' || c == '"') { end(); from = i; const size_t to = s.find(c, i + 1); now = c == '"' ? s.substr(i, to == std::string::npos ? to : to - i + 1) : "{" + s.substr(i + 1, to == std::string::npos ? to : to - i - 1) + "}"; i = to == std::string::npos ? s.size() : to; end(); }
        else if (isspace((unsigned char)c) || c == ',' || c == '(' || c == ')') end();
        else if (c == '=') { end(); add("=", i); }
        else { if (now.empty()) from = i; now += c; }
    }
    end();
    return w;
}
inline bool like_a_number(const std::string& w) { double v; return !w.empty() && (w[0] == '{' || spice_number(w, 0, v) == w.size()); }

// The one of these that is nearest to a word that isn't among them, or ""
inline std::string nearest(const std::string& word, const std::vector<std::string>& all) {
    std::string best;
    size_t least = word.size() < 4 ? 2 : 3;
    for (const std::string& a : all) {
        std::vector<std::vector<size_t>> d(word.size() + 1, std::vector<size_t>(a.size() + 1));
        for (size_t i = 0; i <= word.size(); i++) for (size_t j = 0; j <= a.size(); j++) {
            d[i][j] = !i ? j : !j ? i : std::min({d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + (word[i - 1] != a[j - 1])});
            if (i > 1 && j > 1 && word[i - 1] == a[j - 2] && word[i - 2] == a[j - 1]) d[i][j] = std::min(d[i][j], d[i - 2][j - 2] + 1);  // two that changed places
        }
        // (the same letters in another order are the likeliest of all: vb for bv)
        const auto sorted = [](std::string t) { std::sort(t.begin(), t.end()); return t; };
        if (const size_t far = 2 * d[word.size()][a.size()] - (sorted(word) == sorted(a)); far < 2 * least) { least = (far + 1) / 2; best = a; if (sorted(word) == sorted(a)) return a; }
    }
    return best;
}

class Reader {
public:
    Netlist out;
    std::string memory;                     // a netlist that is in no file: read("")
    std::map<std::string, double> instead;  // for these names of a .param another value; "celsius": another temperature
    Netlist read(const std::string& path) {
        top.name = "the circuit"; home = std::filesystem::path(path).parent_path();
        std::vector<Line> all = lines_of(path, true);
        sort(all, top, std::filesystem::path(path).parent_path(), 0);
        Scope s{&top, nullptr, "", {}, {}, {}};
        for (const auto& [name, v] : instead) if (name != "celsius") {
            if (!top.sums.count(name)) throw std::runtime_error("there is no .param " + name);
            char t[40]; snprintf(t, sizeof t, "%.17g", v); top.sums[name].first = t;
        }
        out.celsius = celsius.empty() ? 27 : number(celsius, s, "the temperature");
        if (!shunt.first.empty()) out.rshunt = number(shunt.first, s, shunt.second);
        if (const auto f = instead.find("celsius"); f != instead.end()) { out.celsius = f->second; char t[40]; snprintf(t, sizeof t, "%.17g", f->second); celsius = t; }
        for (const auto& [name, sum] : top.sums) try { out.params[name] = number(sum.first, s, sum.second); } catch (const std::exception&) {}  // (one that hangs on volts is no number)
        for (const Line& l : asks) ask(l, s);
        expand(s, 0);
        return std::move(out);
    }
private:
    struct Scope { const Sub* sub; const Scope* from; std::string before; std::map<std::string, int> pins; std::map<std::string, Formula> known; std::set<std::string> asking; };  // before: "x1." for what is inside x1
    std::filesystem::path home;  // where the netlist lies
    std::map<std::string, std::shared_ptr<const Fitted>> files;
    Sub top;
    std::set<std::string> global;
    std::vector<Line> asks;
    std::set<std::string> names;  // of parts
    std::string celsius;
    bool ended = false;

    [[noreturn]] static void fail(const std::string& where, const std::string& why) { throw std::runtime_error(where + ": " + why); }

    // ---- lines
    std::string text_of(const std::string& path) const {
        if (path.empty()) return memory;
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::runtime_error("no file " + path);
        std::stringstream all;
        all << f.rdbuf();
        std::string s = all.str();
        if (s.size() > 1 && (s.starts_with("\xff\xfe") || s.starts_with("\xfe\xff") || (s.size() > 3 && s[1] == 0 && s[3] == 0))) {  // UTF-16, as some makers save theirs
            const bool big = s.starts_with("\xfe\xff");
            std::string t;
            for (size_t i = s[0] == '\xff' || s[0] == '\xfe' ? 2 : 0; i + 1 < s.size(); i += 2) { const unsigned c = (unsigned char)s[i + (big ? 1 : 0)] | (unsigned)(unsigned char)s[i + (big ? 0 : 1)] << 8; if (c < 128) t += char(c); else if (c == 0xb5 || c == 0x3bc) t += "\xc2\xb5"; else t += '?'; }
            return t;
        }
        if (const size_t end = s.find('\x1a'); end != std::string::npos) s.resize(end);  // where old editors say that a file ends
        return s.starts_with("\xef\xbb\xbf") ? s.substr(3) : s;
    }
    std::vector<Line> lines_of(const std::string& path, bool first) {
        const std::string s = text_of(path), file = path.empty() ? "the netlist" : std::filesystem::path(path).filename().string();
        std::vector<Line> all;
        int n = 0;
        bool title = first;
        for (size_t i = 0; i < s.size();) {
            size_t e = s.find('\n', i);
            if (e == std::string::npos) e = s.size();
            std::string l = s.substr(i, e - i);
            i = e + 1; n++;
            while (!l.empty() && (l.back() == '\r' || l.back() == ' ' || l.back() == '\t')) l.pop_back();
            const size_t from = l.find_first_not_of(" \t");
            if (title) {
                title = false; out.title = l;
                if (from != std::string::npos && l[from] == '.') out.odd.push_back(file + " line 1 is the title in SPICE, so \"" + l.substr(from) + "\" isn't read");
                else if (const std::vector<std::string> w = words(l); w.size() > 2 && w.size() < 14 && strchr("rclvid", tolower((unsigned char)w[0][0])) && w[0].size() < 6 && isdigit((unsigned char)w[0].back()) && like_a_number(w.back())) out.odd.push_back(file + " line 1 is the title in SPICE, so \"" + l + "\" isn't read, and it looks like a part");
                continue;
            }
            if (from == std::string::npos || l[from] == '*') continue;
            l = l.substr(from);
            bool quoted = false;
            for (size_t k = 0; k < l.size(); k++) { if (l[k] == '"') quoted = !quoted; if (!quoted && (l[k] == ';' || (l[k] == '$' && k > 0 && isspace((unsigned char)l[k - 1]) && (k + 1 == l.size() || isspace((unsigned char)l[k + 1]))) || (l[k] == '/' && k + 1 < l.size() && l[k + 1] == '/'))) { l.resize(k); break; } }
            while (!l.empty() && isspace((unsigned char)l.back())) l.pop_back();
            if (l.empty()) continue;
            if (l[0] == '+') { if (all.empty()) fail(file + " line " + std::to_string(n), "a + with nothing before it to go on with"); all.back().text += " " + l.substr(1); }
            else all.push_back({l, file + " line " + std::to_string(n)});
        }
        return all;
    }

    // ---- cards: what belongs to which subcircuit
    void sort(const std::vector<Line>& all, Sub& to, const std::filesystem::path& folder, int deep) {
        if (deep > 20) fail(to.name, "its files include each other");
        bool control = false;
        for (size_t i = 0; i < all.size(); i++) {
            const Line& l = all[i];
            if (ended && deep == 0) { out.odd.push_back(l.where + " stands after .end, so it isn't read"); break; }
            const std::vector<std::string> w = words(l.text);
            if (w.empty()) continue;
            const std::string card = small_letters(w[0]);
            if (control) {
                if (card == ".endc") { control = false; continue; }
                if (card == "run" || card == "quit" || card == "exit") continue;
                if (card == "tran" || card == "ac" || card == "op" || card == "noise" || card == "meas" || card == "measure") asks.push_back({"." + l.text, l.where});
                else out.notes.push_back(l.where + ": \"" + w[0] + "\" in the .control block isn't done here");
                continue;
            }
            if (card[0] != '.') {
                if (small_letters(l.text).find("$cdnencstart") != std::string::npos || small_letters(l.text).starts_with("<encrypted")) fail(l.where, "this model is encrypted: only its maker's own program can read it. Ask the maker for a plain one");
                // A file of models often has a few lines of plain text on top, which PSpice passes over there
                static const std::set<std::string> talk{"and", "any", "are", "as", "be", "by", "for", "from", "has", "in", "is", "it", "may", "not", "of", "or", "that", "the", "this", "to", "was", "with"};
                const auto said = std::count_if(w.begin() + 1, w.end(), [&](const std::string& x) { return talk.count(small_letters(x)); });  // two such words in a line, and it is a sentence
                if (deep > 0 && &to == &top && (said > 1 || w.size() < 4 || !strchr("rclkvibegfhswdqjmxty", card[0]) || !(isdigit((unsigned char)card.back()) || w.size() > 4))) { out.notes.push_back(l.where + ": \"" + (l.text.size() > 50 ? l.text.substr(0, 47) + "..." : l.text) + "\" is no part, so it isn't read"); continue; }
                to.lines.push_back(l); continue;
            }
            if (card == ".control") control = true;
            else if (card == ".subckt" || card == ".macro") {
                if (w.size() < 2) fail(l.where, ".subckt needs a name");
                auto sub = std::make_shared<Sub>();
                sub->name = small_letters(w[1]); sub->in = &to;
                size_t k = 2;
                for (; k < w.size() && small_letters(w[k]) != "params:" && !(k + 1 < w.size() && w[k + 1] == "="); k++) if (small_letters(w[k]) != "optional:") sub->pins.push_back(small_letters(w[k])); else { while (k + 1 < w.size() && small_letters(w[k + 1]) != "params:") k++; }
                if (k < w.size() && small_letters(w[k]) == "params:") k++;
                if (k < w.size()) for (const auto& [name, sum] : pairs(l.text, begins_at(l.text, k), l)) sub->with.push_back({name, sum});
                std::vector<Line> in;
                int open = 1;
                for (i++; i < all.size(); i++) {
                    const std::string c = small_letters(words(all[i].text).empty() ? "" : words(all[i].text)[0]);
                    if (c == ".subckt" || c == ".macro") open++;
                    if ((c == ".ends" || c == ".eom") && --open == 0) break;
                    in.push_back(all[i]);
                }
                if (open) fail(l.where, ".subckt " + w[1] + " has no .ends");
                sort(in, *sub, folder, deep + 1);
                to.subs[sub->name] = sub;
            } else if (card == ".ends" || card == ".eom") fail(l.where, ".ends without a .subckt");
            else if (card == ".model") { if (w.size() < 3) fail(l.where, ".model needs a name and a kind"); to.models[small_letters(w[1])] = l; }
            else if (card == ".param" || card == ".params" || card == ".csparam") {
                if (w.size() > 1) for (const auto& [name, sum] : pairs(l.text, begins_at(l.text, 1), l)) {
                    const size_t b = name.find('(');
                    if (b == std::string::npos) { to.sums[name] = {sum, l.where}; continue; }
                    to.functions[name.substr(0, b)] = {words(name.substr(b)), as_sum(sum)};  // .param f(x)={2*x}
                }
            }
            else if (card == ".func" || card == ".function") {
                const size_t a = l.text.find('('), b = l.text.find(')');
                if (a == std::string::npos || b == std::string::npos || b < a) fail(l.where, ".func needs its names in brackets: .func f(x,y) {x*y}");
                Meaning::Function f;
                for (const std::string& n : words(l.text.substr(a + 1, b - a - 1))) f.names.push_back(small_letters(n));
                f.sum = as_sum(l.text.substr(b + 1));
                if (const size_t e = f.sum.find_first_not_of(" \t"); e != std::string::npos && f.sum[e] == '=') f.sum = f.sum.substr(e + 1);
                to.functions[small_letters(words(l.text.substr(0, a)).at(1))] = f;
            } else if (card == ".include" || card == ".inc" || card == ".lib") {
                if (w.size() < 2) fail(l.where, card + " needs a file");
                std::string file = l.text.substr(l.text.find_first_of(" \t") + 1), part;
                file.erase(std::remove(file.begin(), file.end(), '"'), file.end()); file.erase(std::remove(file.begin(), file.end(), '\''), file.end());
                while (!file.empty() && isspace((unsigned char)file[0])) file.erase(0, 1);
                if (card == ".lib") if (const size_t k = file.find_last_of(" \t"); k != std::string::npos && !std::filesystem::exists(folder / file)) { part = small_letters(file.substr(k + 1)); file = file.substr(0, file.find_last_not_of(" \t", k) + 1); }
                const std::filesystem::path p = folder / file;
                if (!std::filesystem::exists(p)) fail(l.where, "no file " + file);
                std::vector<Line> in = lines_of(p.string(), false);
                if (!part.empty()) {
                    std::vector<Line> only;
                    bool on = false, had = false;
                    for (const Line& q : in) { const auto v = words(q.text); const std::string c = v.empty() ? "" : small_letters(v[0]); if (c == ".lib" && v.size() == 2) { on = small_letters(v[1]) == part; had |= on; } else if (c == ".endl") on = false; else if (on) only.push_back(q); }
                    if (!had) fail(l.where, file + " has no part " + part);
                    in = std::move(only);
                }
                sort(in, to, p.parent_path(), deep + 1);
            } else if (card == ".endl" || card == ".title" || card == ".save" || card == ".print" || card == ".plot" || card == ".probe" || card == ".backanno" || card == ".width" || card == ".alias") {}  // only about what gets shown
            else if (card == ".end") { if (deep == 0) ended = true; }
            else if (card == ".global") for (size_t k = 1; k < w.size(); k++) global.insert(small_letters(w[k]));
            else if (card == ".temp") celsius = w.size() > 1 ? w[1] : "27";
            else if (card == ".ic" || card == ".nodeset") to.begins.push_back({l, card});
            else if (card.starts_with(".opt") && std::string(".options").starts_with(card)) options(w, l);
            else if (card == ".op" || card == ".tran" || card == ".ac" || card == ".noise" || card == ".meas" || card == ".measure") asks.push_back(l);
            else if (card == ".dc" || card == ".step" || card == ".four" || card == ".fourier" || card == ".tf" || card == ".sens" || card == ".pz" || card == ".disto" || card == ".wave" || card == ".net" || card == ".mc" || card == ".wcase" || card == ".distribution" || card == ".autoconverge") fail(l.where, card + " isn't here yet");
            else fail(l.where, "it doesn't know the card " + w[0]);
        }
        if (control) fail("the .control block", "it has no .endc");
    }
    void options(const std::vector<std::string>& w, const Line& l) {
        static const std::set<std::string> ours{"reltol", "abstol", "vntol", "chgtol", "trtol", "gmin", "method", "maxord", "itl1", "itl2", "itl3", "itl4", "itl5", "itl6", "pivtol", "pivrel", "cshunt", "rshunt", "noopiter", "gminsteps", "srcsteps", "plotwinsize", "numdgt", "nopage", "acct", "list", "node", "opts", "nomod", "brief", "stepgmt", "savecurrents", "noacct", "acct", "list", "node", "opts", "post", "nomod", "nopage", "notrtol", "interp", "klu", "sparse", "warn", "seed", "filetype", "baudrate", "maxstep", "minstep", "measdgt", "trytocompact", "autostop", "scale", "cptime", "limpts", "lvlcod", "lvltim", "abstolq", "pretol", "ramptime", "convergence", "delmax", "ingold", "probe", "runlvl", "accurate", "limtim"};
        for (size_t k = 1; k < w.size(); k++) {
            const std::string n = small_letters(w[k]);
            const bool value = k + 1 < w.size() && w[k + 1] == "=";
            if (n == "temp" || n == "tnom") { if (!value || k + 2 >= w.size()) fail(l.where, n + " needs a number"); (n == "temp" ? celsius : nominal) = w[k + 2]; }
            else if (!ours.count(n)) { const std::string like = nearest(n, {ours.begin(), ours.end()}); fail(l.where, "it doesn't know the option " + w[k] + (like.empty() ? "" : ". Is it " + like + "?")); }
            else if (n == "scale") fail(l.where, "the option scale isn't here yet");
            else if (n == "rshunt") { if (!value || k + 2 >= w.size()) fail(l.where, n + " needs a number"); shunt = {w[k + 2], l.where}; }
            else if (n == "cshunt") out.notes.push_back(l.where + ": cshunt is left out. It helps other programs to find a solution, and here it would only add ringing that isn't there");
            else if (n == "reltol" || n == "method" || n == "gmin" || n == "abstol" || n == "vntol") out.notes.push_back(l.where + ": " + n + " is for other programs: this one picks its steps by --certain, and says how far off it can be");
            if (value) k += 2;
        }
    }
    std::string nominal = "27";
    std::pair<std::string, std::string> shunt;  // .options rshunt: ohms, where
    bool hat = false;  // somebody wrote a ^

    // a = 1 b={2*a} c=x > 2 ? 3 : 4 f(x)={2*x}, with or without blanks, commas and braces: each name with all that stands behind its = up to the next name. Out of the plain text from `from` on
    static std::vector<std::pair<std::string, std::string>> pairs(const std::string& t, size_t from, const Line& l) {
        std::vector<size_t> name, is;  // where each begins, and its =
        int deep = 0;
        char quote = 0;
        for (size_t i = from; i < t.size(); i++) {
            const char c = t[i];
            if (quote) { if (c == quote) quote = 0; continue; }
            if (c == '\'' || c == '"') { quote = c; continue; }
            if (c == '(' || c == '{') deep++;
            if (c == ')' || c == '}') deep--;
            if (c != '=' || deep > 0) continue;
            if (i + 1 < t.size() && t[i + 1] == '=') { i++; continue; }
            if (i > from && strchr("<>!", t[i - 1])) continue;
            size_t b = i;
            const auto blank = [&] { while (b > from && isspace((unsigned char)t[b - 1])) b--; };
            blank();
            if (b > from && t[b - 1] == ')') { while (b > from && t[b - 1] != '(') b--; if (b > from) b--; blank(); }
            const size_t end = b;
            while (b > from && (isalnum((unsigned char)t[b - 1]) || strchr("_.#$@", t[b - 1]))) b--;
            if (b == end) fail(l.where, "a = without a name before it");
            name.push_back(b); is.push_back(i);
        }
        std::vector<std::pair<std::string, std::string>> all;
        if (name.empty() || name[0] > from) {  // PSpice takes `.param a 5` too
            const std::vector<std::string> w = words(t.substr(from, name.empty() ? std::string::npos : name[0] - from));
            for (size_t k = 0; k < w.size(); k += 2) { if (k + 1 >= w.size() || !like_a_number(w[k + 1])) fail(l.where, "after " + w[k] + " it expects = and a number"); all.push_back({small_letters(w[k]), w[k + 1]}); }
        }
        for (size_t k = 0; k < name.size(); k++) {
            const auto bare = [](std::string q) { const size_t a = q.find_first_not_of(" \t,"), b = q.find_last_not_of(" \t,"); return a == std::string::npos ? std::string() : q.substr(a, b - a + 1); };
            std::string sum = bare(t.substr(is[k] + 1, (k + 1 < name.size() ? name[k + 1] : t.size()) - is[k] - 1));
            if (sum.size() > 1 && sum[0] == '\'' && sum.find('\'', 1) == sum.size() - 1) sum = "{" + sum.substr(1, sum.size() - 2) + "}";
            std::string n = small_letters(bare(t.substr(name[k], is[k] - name[k])));
            std::erase_if(n, [](char c) { return isspace((unsigned char)c); });
            if (sum.empty()) fail(l.where, "after " + n + " it expects = and a number");
            all.push_back({n, sum});
        }
        return all;
    }
    static size_t begins_at(const std::string& t, size_t word) { std::vector<size_t> at; words(t, &at); return word < at.size() ? at[word] : t.size(); }
    static std::string as_sum(std::string t) { for (char& c : t) c = c == '{' ? '(' : c == '}' ? ')' : c == '\'' || c == '"' ? ' ' : c; return t; }  // as it stands within another one

    // ---- sums
    Meaning meaning(Scope& s) {
        Meaning m;
        m.value = [this, &s](const std::string& n) -> const Formula* { return value(n, s); };
        m.volts = [this, &s](const std::string& a, const std::string& b) { return Formula::Volts{node(a, s, "a sum"), node(b, s, "a sum")}; };
        m.amps = [this, &s](const std::string& a) { return Formula::Volts{-2 - amps_of(s.before + a), -1}; };  // its number comes once all parts are there
        m.function = [&s](const std::string& n) -> const Meaning::Function* { for (const Scope* c = &s; c; c = c->from) for (const Sub* u = c->sub; u; u = u->in) if (const auto f = u->functions.find(n); f != u->functions.end()) return &f->second; return nullptr; };
        return m;
    }
public:
    std::vector<std::string> watched;  // the sources and coils whose amps some sum asks for: leaf -2-k stands for the k-th
private:
    int amps_of(const std::string& name) { const auto f = std::find(watched.begin(), watched.end(), name); if (f != watched.end()) return int(f - watched.begin()); watched.push_back(name); return int(watched.size()) - 1; }
    const Formula* value(const std::string& n, Scope& s) {
        if (const auto k = s.known.find(n); k != s.known.end()) return &k->second;
        for (const Sub* u = s.sub; u; u = u->in) if (const auto f = u->sums.find(n); f != u->sums.end()) {
            if (!s.asking.insert(n).second) fail(f->second.second, n + " hangs on itself");
            const Formula v = sum(f->second.first, s, f->second.second);
            s.asking.erase(n);
            return &(s.known[n] = v);
        }
        if (s.from) return value(n, const_cast<Scope&>(*s.from));
        if (n == "temp" || n == "temper") { Formula t; t.node.push_back({Formula::Number, -1, -1, -1, celsius.empty() || !like_a_number(celsius) ? 27 : plain(celsius)}); return &(s.known[n] = t); }
        return nullptr;
    }
    static bool ends_in_a(const std::string& w) { double v; return w.size() > 1 && (w.back() == 'a' || w.back() == 'A') && (isdigit((unsigned char)w[w.size() - 2]) || w[w.size() - 2] == '.') && spice_number(w, 0, v) == w.size(); }  // a number, and then only that letter
    static double plain(const std::string& w) { double v = 0; spice_number(w, 0, v); return v; }
    Formula sum(const std::string& text, Scope& s, const std::string& where) {
        const Meaning m = meaning(s);
        try {
            Formula f = Formulas(m).read(text);
            if (f.hat && !hat) { hat = true; out.odd.push_back(where + ": ^ is taken for a power, as ngspice does. In LTspice and PSpice it is a logical one-or-the-other: ** is a power in all of them"); }
            return f;
        } catch (const std::exception& e) { const std::string why = e.what(); throw std::runtime_error(why.find(" line ") == std::string::npos ? where + ": " + why : why); }
    }
    double number(const std::string& w, Scope& s, const std::string& where) {
        double v;
        if (spice_number(w, 0, v) == w.size()) return v;
        const Formula f = sum(w, s, where);
        if (!f.fixed()) fail(where, w + " has to be a number, and it hangs on volts, amps or time");
        return f.number();
    }

    // ---- nodes
    int node(const std::string& word, Scope& s, const std::string&) {
        const std::string n = small_letters(word);
        if (n == "0") return -1;
        if (const auto p = s.pins.find(n); p != s.pins.end()) return p->second;  // a pin called GND too: it is where the circuit has joined it
        if (n == "gnd") return -1;
        const std::string full = global.count(n) || (n.size() > 2 && n.starts_with("$g_")) ? n : s.before + n;
        const auto [f, is_new] = out.node_of.try_emplace(full, int(out.nodes.size()));
        if (is_new) { out.nodes.push_back(full); out.shown[full] = full == n ? word : s.before + word; }
        return f->second;
    }

    // ---- models
    const Model* model(const std::string& name, Scope& s) {
        for (const Scope* c = &s; c; c = c->from) for (const Sub* u = c->sub; u; u = u->in) if (const auto f = u->models.find(name); f != u->models.end()) return built(name, f->second, const_cast<Scope&>(*c));
        return nullptr;
    }
    std::map<std::string, const Model*> made;
    const Model* built(const std::string& name, const Line& l, Scope& s) {
        const std::string key = s.before + "|" + l.where + "|" + name;
        if (const auto f = made.find(key); f != made.end()) return f->second;
        std::vector<std::string> w = words(l.text);
        Model m;
        m.name = name; m.where = l.where;
        std::string kind = small_letters(w[2]);
        size_t k = 3;
        if (kind.starts_with("ako:") || kind == "ako") {
            const std::string base = kind == "ako" ? small_letters(w.at(k++)) : kind.substr(4);
            const Model* b = model(base, s);
            if (!b) fail(l.where, "no model " + base);
            m.has = b->has; kind = k < w.size() && !(k + 1 < w.size() && w[k + 1] == "=") ? small_letters(w[k++]) : b->kind;
        }
        m.kind = kind;
        static const std::set<std::string> talk{"mfg", "vceo", "icrating", "vpk", "ipk", "type", "ron_max", "iave", "vds", "ron", "qg", "rating", "irms", "manufacturer"};
        for (; k < w.size(); k++) {
            const std::string n = small_letters(w[k]);
            if (k + 1 < w.size() && w[k + 1] == "=") {
                if (k + 2 >= w.size()) fail(l.where, n + " has no number");
                if (kind != "vswitch" && kind != "sw" && kind != "iswitch" && talk.count(n) && n != "mfg" && n != "type" && n != "manufacturer") { k += 2; continue; }  // what a catalogue says of it
                if (n == "mfg" || n == "type" || n == "manufacturer") { k += 2; while (k + 1 < w.size() && !(k + 2 < w.size() && w[k + 2] == "=")) k++; continue; }  // mfg=Some Maker: more than one word
                std::string text = w[k + 2];
                k += 2;
                while (k + 1 < w.size() && text[0] != '{' && !(k + 2 < w.size() && w[k + 2] == "=") && (strchr("+-*/^", text.back()) || (strchr("+*/^", w[k + 1][0])))) text += w[++k];
                m.has[n] = number(text, s, l.where);
                // 1a: one atto, as some makers write for next to nothing (TRS2=1a). Only where a number is in amps it is an amp
                static const std::set<std::string> in_amps{"ik", "ikf", "ikr", "itf", "irb", "ibv", "ion", "ioff", "it", "ih"};
                if (ends_in_a(text)) { if (!in_amps.count(n)) m.has[n] *= 1e-18; else if (text.back() == 'a') out.odd.push_back(l.where + ": " + n + "=" + text + " of the model " + name + " is taken for " + text.substr(0, text.size() - 1) + " amps, not for an atto"); }
            } else if (kind == "res" || kind == "r" || kind == "cap" || kind == "c" || kind == "ind" || kind == "l") m.has[kind] = number(n, s, l.where);
            else if (k + 1 < w.size() && like_a_number(w[k + 1])) m.has[n] = number(w[++k], s, l.where);  // BF 20, as SPICE2 had it
            else if (kind == "vdmos" || kind == "nmos" || kind == "pmos") m.has[n] = 1;  // pchan
            else fail(l.where, "after " + w[k] + " it expects = and a number");
        }
        if (const auto f = m.has.find("ptf"); f != m.has.end() && f->second != 0) out.odd.push_back(l.where + ": PTF of the model " + name + ", the extra phase at high frequency, is ignored");
        if (!m.has.count("tnom")) m.has["tnom"] = m.has.count("t_measured") ? m.has["t_measured"] : plain(nominal);
        m.has.erase("t_measured");
        out.models.push_back(std::move(m));
        return made[key] = &out.models.back();
    }

    // ---- parts
    void expand(Scope& s, int deep) {
        if (deep > 100) fail(s.before, "a subcircuit that holds itself");
        for (const Line& l : s.sub->lines) try { part(l, s, deep); } catch (const std::out_of_range&) { fail(l.where, "\"" + (l.text.size() > 60 ? l.text.substr(0, 57) + "..." : l.text) + "\" ends too early"); }
        for (const auto& [l, card] : s.sub->begins) start(l, card, s);
    }
    Wave wave(const std::string& kind, std::vector<double> a, const Runs& runs, const std::string& where) {
        Wave v;
        if (kind == "pulse" && a.size() == 8) { v.many = a[7]; a.pop_back(); }
        v.a = a;
        static const std::map<std::string, std::pair<Wave::Kind, size_t>> kinds{{"pulse", {Wave::Pulse, 7}}, {"sin", {Wave::Sine, 6}}, {"exp", {Wave::Exponential, 6}}, {"sffm", {Wave::Modulated, 5}}};
        if (const auto f = kinds.find(kind); f != kinds.end()) {
            v.kind = f->second.first;
            if (a.size() < 2) fail(where, kind + " needs 2 numbers or more");
            if (a.size() > f->second.second) fail(where, kind + " takes " + std::to_string(f->second.second) + " numbers, and here are " + std::to_string(a.size()));
            v.left_out.assign(f->second.second, 0);
            for (size_t i = 0; i < v.left_out.size(); i++) v.left_out[i] = i >= a.size() || (v.kind == Wave::Pulse && (i == 3 || i == 4) && !(a[i] > 0));
            v.a.resize(v.left_out.size(), 0.);
            v.fill(runs.time ? runs.time->step : 0, runs.time ? runs.time->stop : 1);
        }
        else if (kind == "pwl") {
            v.kind = Wave::Points;
            if (a.size() < 2 || a.size() % 2) fail(where, "pwl takes pairs of a moment and a value");
            for (size_t i = 2; i < a.size(); i += 2) if (!(a[i] > a[i - 2])) { if (a[i] == a[i - 2]) fail(where, "pwl has two values at one moment, " + w_(a[i]) + " s: give the step a rise time"); fail(where, "pwl goes back in time at " + w_(a[i])); }
        }
        return v;
    }
    static std::string w_(double v) { char t[32]; snprintf(t, sizeof t, "%g", v); return t; }

    void part(const Line& l, Scope& s, int deep) {
        const std::vector<std::string> w = words(l.text);
        const std::string name = s.before + small_letters(w[0]);
        const char kind = char(tolower((unsigned char)w[0][0]));
        Part p{kind, name, l.where, {}, 0, {}, false, nullptr, {}, {}, 0, 0, {}, {}, {}};
        const auto at = [&](size_t i) { return node(w.at(i), s, l.where); };
        const auto value = [&](const std::string& t) { return number(t, s, l.where); };
        // name = number, from word k on. Every one has to be known
        const auto rest = [&](size_t k, const std::vector<std::string>& may) {
            for (; k < w.size(); k++) {
                const std::string n = small_letters(w[k]);
                if (k + 1 < w.size() && w[k + 1] == "=") {
                    if (std::find(may.begin(), may.end(), n) == may.end()) { const std::string like = nearest(n, may); fail(l.where, w[0] + " has no " + w[k] + (like.empty() ? "" : ". Is it " + like + "?")); }
                    p.has[n] = value(w.at(k + 2)); k += 2;
                    while (n == "tc" && k + 1 < w.size() && !(k + 2 < w.size() && w[k + 2] == "=")) p.has["tc2"] = value(w[++k]);
                } else if (n == "off" || n == "on") p.has[n] = 1;
                else if (strchr("dqjm", kind) && like_a_number(w[k]) && !p.has.count("area")) p.has["area"] = value(w[k]);
                else fail(l.where, "it doesn't know what " + w[k] + " does here" + (like_a_number(w[k]) && l.text.find("," + w[k]) != std::string::npos ? ". A comma parts two numbers: 1,000 is 1 and 0" : ""));
            }
        };
        const auto needs_model = [&](size_t i, const std::string& kinds) {
            const std::string n = small_letters(w.at(i));
            p.model = model(n, s);
            if (!p.model) fail(l.where, w[0] + " names the model " + w[i] + ", and there is none of that name");
            if ((" " + kinds + " ").find(" " + p.model->kind + " ") == std::string::npos) fail(l.where, w[0] + " can't be a " + p.model->kind + ", which is what " + w[i] + " is");
        };
        switch (kind) {
            case 'r': case 'c': case 'l': {
                p.at = {at(1), at(2)};
                size_t k = 3;
                const std::string what = kind == 'r' ? "ohms" : kind == 'c' ? "farads" : "henries", word = kind == 'r' ? "r" : kind == 'c' ? "c" : "l";
                std::string text;
                if (k < w.size() && !like_a_number(w[k]) && !(k + 1 < w.size() && w[k + 1] == "=") && model(small_letters(w[k]), s)) needs_model(k++, kind == 'r' ? "res r" : kind == 'c' ? "cap c" : "ind l");
                if (k < w.size() && !(k + 1 < w.size() && w[k + 1] == "=")) text = w[k++];
                else if (k + 2 < w.size() && (small_letters(w[k]) == word || small_letters(w[k]) == "value")) { text = w[k + 2]; k += 3; }
                if (!p.model && k < w.size() && !like_a_number(w[k]) && !(k + 1 < w.size() && w[k + 1] == "=") && model(small_letters(w[k]), s)) needs_model(k++, kind == 'r' ? "res r" : kind == 'c' ? "cap c" : "ind l");
                if (kind != 'r' && (small_letters(text) == "poly" || small_letters(text) == "value" || small_letters(text) == "table")) fail(l.where, w[0] + ": a " + (kind == 'c' ? "capacitor" : "coil") + " by a sum isn't here yet");
                rest(k, {"ic", "tc", "tc1", "tc2", "m", "l", "temp", "dtemp", "noisy", "noise", "rser", "rpar", "lser", "cpar", "esr", "esl", "scale", "ac", "w"});
                for (const char* n : {"rpar", "lser", "cpar", "esl", "scale", "dtemp"}) if (p.has.count(n)) fail(l.where, w[0] + ": " + n + " isn't here yet: draw it as a part of its own");
                static const std::set<std::string> by_size{"tce", "rsh", "cjsw", "cj", "narrow", "defw", "w"};
                if (p.model) for (const auto& [n, v] : p.model->has) if (n != "r" && n != "c" && n != "l" && n != "res" && n != "cap" && n != "ind" && n != "tc1" && n != "tc2" && n != "tnom" && n != "t_abs" && n != "t_rel_global" && n != "dev" && n != "lot" && n != "kf" && n != "af" && !by_size.count(n)) fail(p.model->where, "a model of a " + what + " part has no " + n + " here");
                if (text.empty() && !p.model) fail(l.where, w[0] + " has no value");
                Formula f;
                if (!text.empty()) f = sum(text, s, l.where); else f.node.push_back({Formula::Number, -1, -1, -1, 1});
                double more = 1;  // what the value gets multiplied by: its model, its temperature, how many there are
                if (p.model && text.empty() && kind != 'l' && p.model->says(kind == 'r' ? "rsh" : "cj")) {  // by its size, as on a chip
                    const Model& q = *p.model;
                    const double narrow = q.of("narrow", 0), wide = (p.has.count("w") ? p.has["w"] : q.of("w", q.of("defw", 1e-5))) - narrow, along = (p.has.count("l") ? p.has["l"] : q.of("l", 0)) - narrow;
                    if (!(wide > 0) || !(along > 0)) fail(l.where, w[0] + " needs L= and W=, both more than NARROW of its model");
                    more = kind == 'r' ? q.of("rsh", 0) * along / wide : q.of("cj", 0) * along * wide + 2 * q.of("cjsw", 0) * (along + wide);
                } else if (p.model) more = p.model->of(word.c_str(), p.model->of(kind == 'r' ? "res" : kind == 'c' ? "cap" : "ind", 1));
                if (ends_in_a(text)) more *= 1e-18;  // 1a
                {
                    const double tc1 = p.has.count("tc") ? p.has["tc"] : p.has.count("tc1") ? p.has["tc1"] : p.model ? p.model->of("tc1", 0) : 0, tc2 = p.has.count("tc2") ? p.has["tc2"] : p.model ? p.model->of("tc2", 0) : 0;
                    const double warm = (p.model && p.model->says("t_abs") ? p.model->of("t_abs", 27) : p.has.count("temp") ? p.has["temp"] : out.celsius) - (p.model ? p.model->of("tnom", 27) : plain(nominal));
                    if (!(p.model && p.model->says("t_abs"))) more *= p.model && p.model->says("tce") ? std::pow(1.01, p.model->of("tce", 0) * warm) : 1 + tc1 * warm + tc2 * warm * warm;
                    if (p.has.count("m")) more *= kind == 'c' ? p.has["m"] : 1 / p.has["m"];
                }
                if (f.fixed()) p.value = f.number() * more;
                else {
                    if (kind != 'r') fail(l.where, w[0] + ": its " + what + " hang on volts, amps or time, and that isn't here yet");
                    if (more != 1) { const int last = int(f.node.size()) - 1; f.node.push_back({Formula::Number, -1, -1, -1, more}); f.node.push_back({Formula::Mul, last, last + 1}); }
                    p.sum = f; p.value = 1;
                }
                if (p.has.count("ac") && kind == 'r') p.ac = p.has["ac"] * more;  // for small signals it has other ohms
                if (p.has.count("ic")) p.begins = p.has["ic"];
                if (const double own = p.has.count("rser") ? p.has["rser"] : p.has.count("esr") ? p.has["esr"] : 0; own > 0) {  // as LTspice draws it: a resistor inside
                    const int mid = node("." + w[0], s, l.where);
                    Part r{'r', name + ".rser", l.where, {mid, p.at[1]}, own, {}, false, nullptr, {}, {}, 0, 0, {}, {}, {}};
                    p.at[1] = mid;
                    out.parts.push_back(r);
                }
                if (p.sum.node.empty()) {
                    if (kind == 'r' && p.value == 0) { p.kind = 'v'; out.notes.push_back(l.where + ": " + w[0] + " of 0 ohms is taken as a wire"); break; }
                    if (p.value < 0 && deep == 0) out.odd.push_back(l.where + ": " + w[0] + " has a negative value");
                    if (kind == 'c' && p.value == 0) return;
                    if (kind == 'l' && !(std::abs(p.value) > 0)) { p.kind = 'v'; break; }
                    const double size = std::abs(p.value);
                    if (deep == 0 && kind == 'r' && size < 1e-3 && small_letters(text).find_last_of("m") == text.size() - 1 && text.find('M') != std::string::npos) out.odd.push_back(l.where + ": " + w[0] + " is " + text + ", which is " + w_(size) + " ohms in SPICE: M is milli, and meg is mega");
                    else if (deep == 0 && kind == 'r' && text.find('M') != std::string::npos && text.find("Meg") == std::string::npos && text.find("MEG") == std::string::npos && size < 1) out.odd.push_back(l.where + ": " + w[0] + " is " + text + ", which is " + w_(size) + " ohms in SPICE: M is milli, and meg is mega");
                    if (deep == 0 && kind == 'c' && size > 0.5) out.odd.push_back(l.where + ": " + w[0] + " is " + w_(size) + " farads, and only a supercapacitor has that");
                    if (deep == 0 && kind == 'c' && size < 1e-14 && isalpha((unsigned char)text.back()) && tolower((unsigned char)text.back()) == 'f' && (text.size() < 2 || !isalpha((unsigned char)text[text.size() - 2]))) out.odd.push_back(l.where + ": " + w[0] + " is " + text + ", and F is femto in SPICE, not farad");
                    if (deep == 0 && kind == 'l' && size > 1000) out.odd.push_back(l.where + ": " + w[0] + " is " + w_(size) + " henries");
                }
                break;
            }
            case 'v': case 'i': {
                p.at = {at(1), at(2)};
                static const std::set<std::string> waves{"pulse", "sin", "sine", "exp", "pwl", "sffm", "am"};
                bool dc = false;
                double times = 1;  // m=: so many of them side by side
                for (size_t k = 3; k < w.size(); k++) {
                    const std::string n = small_letters(w[k]);
                    if (n == "dc") { if (k + 1 < w.size() && w[k + 1] == "=") k++; p.value = value(w.at(++k)); dc = true; }
                    else if (n == "ac") { if (k + 1 < w.size() && w[k + 1] == "=") k++; p.ac = k + 1 < w.size() && like_a_number(w[k + 1]) ? value(w[++k]) : 1; if (k + 1 < w.size() && like_a_number(w[k + 1])) p.degrees = value(w[++k]); }
                    else if (n == "distof1" || n == "distof2") { while (k + 1 < w.size() && like_a_number(w[k + 1])) k++; }  // only for .disto
                    else if (n == "pwl" && k + 1 < w.size() && small_letters(w[k + 1]) == "file") {  // PWL file=ramp.txt, or PWL FILE "ramp.txt"
                        k += k + 2 < w.size() && w[k + 2] == "=" ? 3 : 2;
                        if (k >= w.size()) fail(l.where, "pwl file= needs a name");
                        std::string file = w[k];
                        std::erase(file, '"');
                        std::ifstream f(home / file);
                        if (!f) fail(l.where, "no file " + file);
                        std::stringstream all; all << f.rdbuf();
                        std::vector<double> a;
                        for (const std::string& q : words(all.str())) a.push_back(value(q));
                        p.wave = wave("pwl", a, out.runs, l.where);
                    }
                    else if (waves.count(n)) {
                        std::vector<double> a;
                        while (k + 1 < w.size() && (like_a_number(w[k + 1]) || (!waves.count(small_letters(w[k + 1])) && small_letters(w[k + 1]) != "ac" && small_letters(w[k + 1]) != "dc" && !(k + 2 < w.size() && w[k + 2] == "=")))) a.push_back(value(w[++k]));
                        if (n == "am") fail(l.where, "am isn't here yet");
                        p.wave = wave(n == "sine" ? "sin" : n, a, out.runs, l.where);
                    } else if (k + 1 < w.size() && w[k + 1] == "=") {
                        if (n == "rser" && kind == 'v') {
                            const double own = value(w.at(k + 2));
                            if (own > 0) { const int mid = node("." + w[0], s, l.where); out.parts.push_back({'r', name + ".rser", l.where, {p.at[0], mid}, own, {}, false, nullptr, {}, {}, 0, 0, {}, {}, {}}); p.at[0] = mid; }
                        } else if (n == "r" && p.wave.kind == Wave::Points) { p.wave.again = value(w.at(k + 2)); if (!(p.wave.again >= 0 && p.wave.again < p.wave.a[p.wave.a.size() - 2])) fail(l.where, "r= is the moment from which pwl repeats: from 0 to less than its last one"); }
                        else if (n == "td" && p.wave.kind == Wave::Points) p.wave.later = value(w.at(k + 2));
                        else if (n == "m" && kind == 'i') times = value(w.at(k + 2));
                        else if (n == "value" ) { p.kind = 'b'; p.volts = kind == 'v'; p.sum = sum(after(l.text, "="), s, l.where); k = w.size(); break; }
                        else fail(l.where, w[0] + " has no " + w[k] + " here");
                        k += 2;
                    } else if (like_a_number(w[k]) || !dc) { if (dc) fail(l.where, "it doesn't know what " + w[k] + " does here"); p.value = value(w[k]); dc = true; }
                    else fail(l.where, "it doesn't know what " + w[k] + " does here");
                }
                if (p.wave.kind == Wave::Steady) p.wave.a = {p.value}; else if (!dc) p.value = p.wave.at(0);
                if (times != 1) { p.value *= times; p.ac *= times; for (size_t k = p.wave.kind == Wave::Points ? 1 : 0; k < p.wave.a.size(); k += p.wave.kind == Wave::Points ? 2 : 1) if (p.wave.kind == Wave::Points || k < 2) p.wave.a[k] *= times; }
                if (deep == 0) {
                    double most = std::abs(p.value);
                    if (p.wave.kind != Wave::Steady) for (size_t k = p.wave.kind == Wave::Points ? 1 : 0; k < p.wave.a.size(); k += p.wave.kind == Wave::Points ? 2 : 1) if (p.wave.kind == Wave::Points || k < 2) most = std::max(most, std::abs(p.wave.a[k]));
                    if (kind == 'i' && most >= 50) out.odd.push_back(l.where + ": " + w[0] + " gives " + w_(most) + " A. Is that meant in mA?");
                    if (kind == 'v' && most > 2000) out.odd.push_back(l.where + ": " + w[0] + " gives " + w_(most) + " V");
                }
                break;
            }
            case 'b': {
                p.at = {at(1), at(2)};
                const std::string n = small_letters(w.at(3));
                if ((n != "v" && n != "i") || w.at(4) != "=") fail(l.where, w[0] + " needs V= or I= and a sum");
                p.volts = n == "v";
                p.sum = sum(after(l.text, "="), s, l.where);
                break;
            }
            case 'e': case 'g': case 'f': case 'h': {
                p.at = {at(1), at(2)};
                p.volts = kind == 'e' || kind == 'h'; p.kind = 'b';
                const std::string n = small_letters(w.at(3));
                const bool by_amps = kind == 'f' || kind == 'h';
                if (n == "value" || n == "vol" || n == "cur") { const std::string t = after(l.text, w[3]); const size_t e = t.find_first_not_of(" \t"); p.sum = sum(e != std::string::npos && t[e] == '=' ? t.substr(e + 1) : t, s, l.where); }
                else if (n == "table") {
                    std::vector<double> v;
                    size_t k = 4;
                    if (w.at(k) == "=") k++;
                    const std::string of = w.at(k++);
                    for (; k < w.size(); k++) if (w[k] != "=") v.push_back(value(w[k]));
                    if (v.size() < 2 || v.size() % 2) fail(l.where, "a TABLE takes pairs");
                    if (v.size() == 2) { v.push_back(v[0] + 1); v.push_back(v[1]); }
                    const Meaning m = meaning(s);
                    try { p.sum = Formulas(m).with_table(of, v); } catch (const std::exception& e) { fail(l.where, e.what()); }
                } else if (n == "laplace" || n == "freq" || n == "chebyshev") fail(l.where, w[0] + " by " + w[3] + " isn't here yet");
                else {  // c0 + c1 a + c2 b + c11 a a + c12 a b ...
                    size_t k = 3;
                    int many = 1;
                    const bool poly = n == "poly";
                    if (poly) { many = int(value(w.at(4))); k = 5; }
                    std::vector<std::string> x;
                    for (int i = 0; i < many; i++) { if (by_amps) x.push_back("i(" + small_letters(w.at(k++)) + ")"); else { x.push_back("v(" + w.at(k) + "," + w.at(k + 1) + ")"); k += 2; } }
                    std::vector<double> c;
                    for (; k < w.size() && !(k + 1 < w.size() && w[k + 1] == "="); k++) c.push_back(value(w[k]));
                    if (c.empty()) fail(l.where, w[0] + " has no gain");
                    std::string t;
                    const auto add = [&](double v, const std::string& of) { char b[40]; snprintf(b, sizeof b, "%s(%.17g)", t.empty() ? "" : "+", v); if (v != 0) t += b + of; };
                    if (!poly || (c.size() == 1 && many == 1)) { if (c.size() > 1) fail(l.where, "it doesn't know what the last number does here"); add(c[0], "*" + x[0]); }
                    else {
                        add(c[0], "");
                        size_t at_ = 1;
                        for (int degree = 1; at_ < c.size(); degree++) {
                            std::vector<int> i(size_t(degree), 0);
                            for (bool more = true; more && at_ < c.size(); at_++) {
                                std::string of;
                                for (int q : i) of += "*" + x[size_t(q)];
                                add(c[at_], of);
                                int q = degree - 1;
                                while (q >= 0 && i[size_t(q)] == many - 1) q--;
                                if (q < 0) more = false; else { const int v = i[size_t(q)] + 1; for (; q < degree; q++) i[size_t(q)] = v; }
                            }
                        }
                    }
                    p.sum = sum(t.empty() ? "0" : t, s, l.where);
                }
                break;
            }
            case 's': case 'w': {
                p.kind = 's';
                if (kind == 's') { p.at = {at(1), at(2), at(3), at(4)}; needs_model(5, "vswitch sw"); rest(6, {}); }
                else { p.at = {at(1), at(2)}; p.watches = s.before + small_letters(w.at(3)); amps_of(p.watches); needs_model(4, "iswitch csw"); rest(5, {}); }
                static const std::vector<std::string> may{"ron", "roff", "von", "voff", "vt", "vh", "ion", "ioff", "it", "ih", "tnom", "td", "vser", "lser", "ilimit", "epsilon", "level"};
                for (const auto& [n, v] : p.model->has) { if (std::find(may.begin(), may.end(), n) == may.end()) { const std::string like = nearest(n, may); fail(p.model->where, "a switch has no " + n + (like.empty() ? "" : ". Is it " + like + "?")); } if (n == "vser" || n == "lser" || n == "ilimit" || n == "epsilon" || (n == "level" && v != 1) || (n == "td" && v != 0)) fail(p.model->where, n + " of a switch isn't here yet"); }
                break;
            }
            case 'd': p.at = {at(1), at(2)}; needs_model(3, "d"); rest(4, {"area", "m", "pj", "ic", "temp", "dtemp", "n"}); if (p.has.count("dtemp")) fail(l.where, w[0] + ": dtemp isn't here yet"); break;
            case 'j': p.at = {at(1), at(2), at(3)}; needs_model(4, "njf pjf"); rest(5, {"area", "m", "ic", "temp"}); break;
            case 'q': {
                size_t k = 4;
                for (; k < w.size() && k < 7 && !model(small_letters(w[k]), s); k++) {}
                if (k >= w.size() || k == 7) { const size_t guess = w.size() > 5 && !like_a_number(w[5]) ? 5 : 4; needs_model(std::min(guess, w.size() - 1), "npn pnp"); }
                for (size_t i = 1; i < k; i++) p.at.push_back(i == 4 && w[i].size() > 2 && w[i][0] == '[' && w[i].back() == ']' ? node(w[i].substr(1, w[i].size() - 2), s, l.where) : at(i));  // PSpice puts its substrate in square brackets
                needs_model(k, "npn pnp"); rest(k + 1, {"area", "areab", "areac", "m", "ic", "temp"});
                break;
            }
            case 'm': {
                size_t k = 4;
                for (; k < w.size() && k < 6 && !model(small_letters(w[k]), s); k++) {}
                if (k >= w.size() || k == 6) needs_model(std::min(size_t(5), w.size() - 1), "nmos pmos vdmos");
                for (size_t i = 1; i < k; i++) p.at.push_back(at(i));
                needs_model(k, "nmos pmos vdmos"); rest(k + 1, {"w", "l", "ad", "as", "pd", "ps", "nrd", "nrs", "m", "ic", "temp", "nrg", "nrb"});
                if (p.at.size() == 3) { if (p.model->kind != "vdmos") fail(l.where, w[0] + " needs four nodes: drain, gate, source and bulk"); p.at.push_back(p.at[2]); }
                break;
            }
            case 't': {
                p.at = {at(1), at(2), at(3), at(4)};
                rest(5, {"z0", "zo", "td", "f", "nl", "ic"});
                if (p.has.count("zo")) p.has["z0"] = p.has["zo"];
                if (!p.has.count("z0")) fail(l.where, w[0] + " needs Z0=");
                if (!p.has.count("td")) { if (!p.has.count("f")) fail(l.where, w[0] + " needs TD=, or F= and NL="); p.has["td"] = (p.has.count("nl") ? p.has["nl"] : 0.25) / p.has["f"]; }
                break;
            }
            case 'y': {  // Y1 in out 0 cable.s2p: one node for each port, and the one that all of them share
                const std::string file = w.back();
                if (small_letters(file).find(".s") == std::string::npos) fail(l.where, w[0] + " needs a file of S-parameters at its end: " + w[0] + " in out 0 cable.s2p");
                const std::string path = (home / file).string();
                if (!files.count(path)) {
                    try { files[path] = fitted(path); } catch (const std::exception& e) { fail(l.where, e.what()); }
                    const Fitted& f = *files[path];
                    out.notes.push_back(l.where + ": " + file + " has " + std::to_string(f.ports) + " ports from " + w_(f.from) + " to " + w_(f.to) + " Hz. " + std::to_string(f.pole.size()) + " poles follow it within " + w_(f.off) + " in S" + (f.held > 1 ? ", made " + w_(100 * (f.held - 1)) + "% smaller so that it gives no energy of its own" : "") + ". Outside of those frequencies it is a guess");
                    if (f.off > 0.05) out.odd.push_back(l.where + ": " + file + " is followed only within " + w_(f.off) + " in S");
                }
                p.fit = files[path];
                if (int(w.size()) != p.fit->ports + 3) fail(l.where, w[0] + " has " + std::to_string(w.size() - 2) + " nodes, and " + file + " needs " + std::to_string(p.fit->ports + 1) + ": one for each port, and the one that all share");
                for (size_t i = 1; i + 1 < w.size(); i++) p.at.push_back(at(i));
                break;
            }
            case 'k': {
                Coupling c{name, {}, 1, l.where};
                size_t k = 1;
                for (; k < w.size() && tolower((unsigned char)w[k][0]) == 'l'; k++) c.coils.push_back(s.before + small_letters(w[k]));
                if (k < w.size()) c.k = value(w[k + (k + 2 < w.size() && w[k + 1] == "=" ? 2 : 0)]);
                if (c.coils.size() < 2) fail(l.where, w[0] + " needs two coils or more");
                if (!(std::abs(c.k) <= 1)) fail(l.where, w[0] + " couples by " + w_(c.k) + ", and it can't be more than 1");
                out.couplings.push_back(c);
                return;
            }
            case 'x': {
                size_t end = w.size();
                for (size_t k = 1; k < w.size(); k++) if (small_letters(w[k]) == "params:" || (k + 1 < w.size() && w[k + 1] == "=")) { end = k; break; }
                if (end < 2) fail(l.where, w[0] + " names no subcircuit");
                const std::string n = small_letters(w[end - 1]);
                const Sub* sub = nullptr;
                for (const Scope* c = &s; c && !sub; c = c->from) for (const Sub* u = c->sub; u && !sub; u = u->in) if (const auto f = u->subs.find(n); f != u->subs.end()) sub = f->second.get();
                if (!sub) fail(l.where, w[0] + " is a " + w[end - 1] + ", and there is no subcircuit of that name");
                Scope in{sub, &s, name + ".", {}, {}, {}};
                if (end - 2 != sub->pins.size()) fail(l.where, w[0] + " has " + std::to_string(end - 2) + " pins, and " + sub->name + " has " + std::to_string(sub->pins.size()));
                for (size_t k = 0; k < sub->pins.size(); k++) in.pins[sub->pins[k]] = at(k + 1);
                std::map<std::string, std::string> with;
                if (end < w.size()) { const size_t k = end + (small_letters(w[end]) == "params:"); if (k < w.size()) for (const auto& [key, t] : pairs(l.text, begins_at(l.text, k), l)) with[key] = t; }
                for (const auto& [key, t] : with) {
                    const bool has = std::any_of(sub->with.begin(), sub->with.end(), [&, &k = key](const auto& d) { return d.first == k; }) || sub->sums.count(key) || key == "m";
                    if (!has && deep > 0) { out.notes.push_back(l.where + ": " + w[0] + " gives " + key + " to " + sub->name + ", which has no use for it"); continue; }  // (its maker's own slip. In the circuit itself it is ours)
                    if (!has) { std::vector<std::string> may; for (const auto& d : sub->with) may.push_back(d.first); const std::string like = nearest(key, may); fail(l.where, sub->name + " has no " + key + (like.empty() ? "" : ". Is it " + like + "?")); }
                    if (key == "m") fail(l.where, "m= on a subcircuit isn't here yet");
                    in.known[key] = sum(t, s, l.where);
                }
                for (const auto& [key, t] : sub->with) if (!with.count(key)) in.known[key] = sum(t, in, l.where);
                expand(in, deep + 1);
                return;
            }
            default: fail(l.where, "it doesn't know parts that begin with " + std::string(1, w[0][0]) + ", such as " + w[0]);
        }
        if (!names.insert(name).second && deep == 0) fail(l.where, w[0] + " is there twice");
        p.shown = s.before + w[0];
        out.parts.push_back(std::move(p));
    }
    static std::string after(const std::string& s, const std::string& word) { const std::string a = small_letters(s), b = small_letters(word); const size_t k = a.find(b); return k == std::string::npos ? "" : s.substr(k + b.size()); }

    // ---- what is asked
    void ask(const Line& l, Scope& s) {
        const std::vector<std::string> w = words(l.text);
        const std::string card = small_letters(w[0]);
        const auto value = [&](size_t i) { if (i >= w.size()) fail(l.where, card + " ends too early"); return number(w[i], s, l.where); };
        if (card == ".op") out.runs.rest = true;
        else if (card == ".tran") {
            Runs::Time t{};
            std::vector<double> a;
            for (size_t k = 1; k < w.size(); k++) { const std::string n = small_letters(w[k]); if (n == "uic") t.as_given = true; else if (n == "startup" || n == "steady" || n == "nodiscard" || n == "step") fail(l.where, ".tran " + n + " isn't here yet"); else a.push_back(value(k)); }
            if (a.empty()) fail(l.where, ".tran needs how long");
            if (a.size() == 1) { t.stop = a[0]; t.step = 0; } else { t.step = a[0]; t.stop = a[1]; }  // LTspice takes the end alone
            if (a.size() > 2) t.from = a[2];
            if (a.size() > 3) t.most = a[3];
            if (!(t.stop > 0)) fail(l.where, ".tran has to end after 0 s");
            out.runs.time = t;
        } else if (card == ".ac") {
            const std::string by = small_letters(w.at(1));
            if (by != "dec" && by != "oct" && by != "lin") fail(l.where, ".ac needs dec, oct or lin");
            out.runs.hertz = Runs::Hertz{by[0], value(2), value(3), value(4)};
            if (!(out.runs.hertz->from > 0) || !(out.runs.hertz->to >= out.runs.hertz->from)) fail(l.where, ".ac goes from a frequency above 0 to a higher one");
        } else if (card == ".noise") {  // .noise V(out,ref) V1 dec 10 1 100k
            const size_t a = l.text.find('('), b = l.text.find(')');
            if (a == std::string::npos || b == std::string::npos || w.size() < 7) fail(l.where, ".noise V(out) V1 dec 10 10 100k");
            const std::vector<std::string> v = words(l.text.substr(b + 1));
            if (v.size() < 5) fail(l.where, ".noise V(out) V1 dec 10 10 100k");
            out.runs.noisy.push_back({l.text.substr(a - 1, b - a + 2), small_letters(v[0]), number(v[3], s, l.where), number(v[4], s, l.where), l.where});
            if (!(out.runs.noisy.back().from > 0) || !(out.runs.noisy.back().to > out.runs.noisy.back().from)) fail(l.where, ".noise goes from a frequency above 0 to a higher one");
        } else {
            size_t k = 1;
            std::string run = k < w.size() ? small_letters(w[k]) : "";
            if (run == "tran" || run == "ac" || run == "op" || run == "dc" || run == "noise") k++; else run = "";
            if (k >= w.size()) fail(l.where, ".meas needs a name");
            for (const Measure& m : out.runs.measures) if (m.name == small_letters(w[k])) fail(l.where, "there is a .meas called " + w[k] + " already (" + m.where + "): give each a name of its own");
            out.runs.measures.push_back({run, small_letters(w[k]), {w.begin() + std::ptrdiff_t(k) + 1, w.end()}, l.text, l.where});
        }
    }
    void start(const Line& l, const std::string& card, Scope& s) {  // .ic v(a)=1 v(b)=2
        std::vector<std::string> w = words(l.text);
        for (size_t k = 1; k < w.size();) {
            if (small_letters(w[k]) == "v" && k + 2 < w.size() && w[k + 2] != "=") w.insert(w.begin() + std::ptrdiff_t(k) + 2, "=");  // PSpice takes it without
            if (small_letters(w[k]) == "v" && k + 3 < w.size()) {
                const std::string n = small_letters(w[k + 1]);
                const auto p = s.pins.find(n);
                const std::string full = p != s.pins.end() ? (p->second < 0 ? "0" : out.nodes[size_t(p->second)]) : global.count(n) ? n : s.before + n;
                if (full == "0") { k += 4; continue; }
                if (!out.node_of.count(full)) { std::vector<std::string> may; for (const auto& q : out.node_of) if (q.first.starts_with(s.before)) may.push_back(q.first.substr(s.before.size())); const std::string like = nearest(n, may); fail(l.where, "there is no node " + n + (like.empty() ? "" : ". Is it " + like + "?")); }
                (card == ".ic" ? out.begins : out.guesses)[full] = number(w[k + 3], s, l.where); k += 4;
            } else fail(l.where, card + " takes V(node)=volts" + (small_letters(w[k]) == "i" ? ": for a coil write ic= on the coil itself" : ""));
        }
    }
};
}

struct Circuit { Netlist net; std::vector<std::string> watched; };
inline Circuit read_netlist(const std::string& path, const std::map<std::string, double>& instead = {}) { spice::Reader r; r.instead = instead; Netlist n = r.read(path); return {std::move(n), std::move(r.watched)}; }
inline Circuit read_text(const std::string& text) { spice::Reader r; r.memory = text; Netlist n = r.read(""); return {std::move(n), std::move(r.watched)}; }
