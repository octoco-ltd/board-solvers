// formula.hpp: sums in a netlist, such as {IF(V(a,b)>0.7, LIMIT(V(c)*gm, -1m, 1m), 0)}: what one comes to, and by how much for each volt or amp in it.
//
//   Formula f = Formulas(names).read("v(a,b)*{gain}");     names: what a name stands for (Meaning), asked once while it is read
//   const double v = f.at(x, time, slope);                  x: volts of the nodes, then amps of the branches. slope[k]: of v with f.leaves[k]
//
// The slopes come from the same pass backwards through the sum, so they belong to the value to the last digit, however many volts are in it. Writing slopes by hand is where models of parts go wrong.
// Words as in PSpice, LTspice and ngspice where those agree: log is the natural one, m is milli, ^ and ** are powers, a comparison is 1 or 0.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstring>
#include <cmath>
#include <complex>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

inline std::string small_letters(std::string s) { for (char& c : s) c = char(tolower((unsigned char)c)); return s; }

// 4.7k, 10uF, 2meg, 1e-3, 4k7. Returns how many letters of it are the number, 0 when there is none. Letters after it are a unit and don't count
inline size_t spice_number(const std::string& s, size_t from, double& v) {
    const char* const begin = s.c_str() + from;
    if (!(isdigit((unsigned char)*begin) || (*begin == '.' && isdigit((unsigned char)begin[1])) || ((*begin == '-' || *begin == '+') && (isdigit((unsigned char)begin[1]) || begin[1] == '.')))) return 0;
    char* end;
    // (strtod would read 0x10 and 1e5 alike, and take the d of 1d5 for a unit: only the plain form is a number here)
    std::string plain;
    size_t i = 0;
    while (isdigit((unsigned char)begin[i]) || begin[i] == '.' || (i == 0 && (*begin == '-' || *begin == '+')) || ((begin[i] == 'e' || begin[i] == 'E') && (isdigit((unsigned char)begin[i + 1]) || ((begin[i + 1] == '-' || begin[i + 1] == '+') && isdigit((unsigned char)begin[i + 2]))) && plain.find_first_of("eE") == std::string::npos) || ((begin[i] == '-' || begin[i] == '+') && i > 0 && (begin[i - 1] == 'e' || begin[i - 1] == 'E'))) plain += begin[i++];
    v = strtod(plain.c_str(), &end);
    if (*end) return 0;  // 1.2.3
    const std::string rest = small_letters(std::string(begin + i, strnlen(begin + i, 3)));
    double times = 1;
    if (rest.starts_with("meg")) times = 1e6, i += 3;
    else if (rest.starts_with("mil")) times = 25.4e-6, i += 3;
    else if (rest.starts_with("\xc2\xb5") || rest.starts_with("\xce\xbc")) times = 1e-6, i += 2;  // the letter mu, in both ways to write it
    else if (!rest.empty()) switch (rest[0]) {
        case 't': times = 1e12; i++; break; case 'g': times = 1e9; i++; break; case 'k': times = 1e3; i++; break; case 'm': times = 1e-3; i++; break; case 'u': times = 1e-6; i++; break;
        case 'n': times = 1e-9; i++; break; case 'p': times = 1e-12; i++; break; case 'f': times = 1e-15; i++; break;
    }
    if (times != 1 && isdigit((unsigned char)begin[i])) {  // 4k7
        std::string more;
        size_t j = i;
        while (isdigit((unsigned char)begin[j])) more += begin[j++];
        if (plain.find('.') == std::string::npos && plain.find_first_of("eE") == std::string::npos) { v = strtod((plain + "." + more).c_str(), nullptr); i = j; }
    }
    v *= times;
    while (isalpha((unsigned char)begin[i]) || begin[i] == '%') i++;
    return i;
}

class Formula {
public:
    enum Op : unsigned char { Number, Leaf, Time, Add, Sub, Mul, Div, Pow, Neg, Less, LessEq, Greater, GreaterEq, Equal, Unequal, And, Or, Not, If, Min, Max, Abs, Sqrt, Exp, Log, Log10, Sin, Cos, Tan, Asin, Acos, Atan, Atan2, Sinh, Cosh, Tanh, Mag, Re, Im, Ph, Db, Sgn, Step, Ramp, Pwr, Pwrs, Limit, Table, Floor, Ceil, Int, Asinh, Acosh, Atanh };
    struct Node { Op op; int a = -1, b = -1, c = -1; double v = 0; int tip = -1; };  // tip: which condition it is, of those that tip over
    struct Volts { int plus, minus; char part = 0; };  // of x: which minus which. -1: ground. part: of a small signal its m(agnitude), r(eal), i(maginary), p(hase) or d(ecibel), as in vm(out)
    std::vector<Node> node;             // the last one is the result
    std::vector<Volts> leaves;
    std::vector<double> points;         // of its tables: x, y, x, y
    bool hat = false;                   // it has a ^ in it, which isn't the same in every program

    bool fixed() const { return node.back().op == Number; }
    // Moments at which it gets a corner, as far as it says them itself: the points of a table of time, and a number that time is held against
    void moments(std::vector<double>& all) const {
        for (const Node& n : node) {
            if (n.op == Table && node[size_t(n.a)].op == Time) for (int k = 0; k < n.c; k++) all.push_back(points[size_t(n.b + 2 * k)]);
            else if (n.op == Less || n.op == LessEq || n.op == Greater || n.op == GreaterEq) for (const auto& [t, v] : {std::pair{n.a, n.b}, std::pair{n.b, n.a}}) if (node[size_t(t)].op == Time && node[size_t(v)].op == Number) all.push_back(node[size_t(v)].v);
        }
    }
    bool in_time() const { return std::any_of(node.begin(), node.end(), [](const Node& n) { return n.op == Time; }); }
    double number() const { return node.back().v; }

    // A condition is a step: true or false, and nothing between. Where a circuit can only stay right on its edge (a switch that charges a capacitor while it is below 6 V, with nothing else that holds the volts), neither side is
    // a solution. Then each condition is a slope this wide instead, in the units of what it compares, and what hangs on it is a mixture. 0: a step
    static inline thread_local double soft = 0;
    static inline thread_local int between = 0;  // how many conditions were on their slope
    bool has_steps() const { return std::any_of(node.begin(), node.end(), [](const Node& n) { return condition(n.op) || n.op == Sgn || n.op == Step; }); }
    // Conditions that tip over, each a number of its own: what it is now (0 or 1; a sign: -1, 0 or 1). While `told` is set they stay as it says, whatever their two sides do
    std::vector<int> tips;
    static inline thread_local const double* told = nullptr;
    void find_tips() { tips.clear(); for (size_t i = 0; i < node.size(); i++) if (const Op o = node[i].op; o == Less || o == LessEq || o == Greater || o == GreaterEq || o == Sgn || o == Step) { node[i].tip = int(tips.size()); tips.push_back(int(i)); } }
    // Of each: how far it is from tipping over, below zero when it should have, and what it would be then. With `now` null: only what it is
    void edges(const double* x, double time, const double* now, double* room, double* then) const {
        thread_local std::vector<double> value;
        value.resize(node.size());
        struct Back { const double* was = told; ~Back() { told = was; } } back;
        told = now;
        for (size_t i = 0; i < node.size(); i++) value[i] = one(node[i], value.data(), x, time);
        for (size_t k = 0; k < tips.size(); k++) {
            const Node& n = node[size_t(tips[k])];
            const double A = value[size_t(n.a)], above = n.op == Less || n.op == LessEq ? value[size_t(n.b)] - A : n.op == Greater || n.op == GreaterEq ? A - value[size_t(n.b)] : A, is = value[size_t(tips[k])];
            if (n.op == Sgn) { then[k] = (above > 0) - (above < 0); if (room) room[k] = is == 0 ? (above == 0 ? 1 : -1) : is * above; }
            else { then[k] = room ? 1 - is : is; if (room) room[k] = is != 0 ? above : -above; }
        }
    }
    // What goes into everything in it that has a corner, from both sides
    void corners(const double* x, double time, std::vector<double>& m) const {
        m.clear();
        if (std::none_of(node.begin(), node.end(), [](const Node& n) { return n.op == Min || n.op == Max || n.op == Abs || n.op == Limit || n.op == Table || n.op == Ramp; })) return;
        thread_local std::vector<double> value;
        value.resize(node.size());
        for (size_t i = 0; i < node.size(); i++) {
            const Node& n = node[i];
            value[i] = one(n, value.data(), x, time);
            if (n.op == Min || n.op == Max) { const double d = value[size_t(n.a)] - value[size_t(n.b)]; m.push_back(d); m.push_back(-d); }
            else if (n.op == Abs || n.op == Limit || n.op == Table || n.op == Ramp) { m.push_back(value[size_t(n.a)]); m.push_back(-value[size_t(n.a)]); }
        }
    }
    static bool condition(Op o) { return o == Less || o == LessEq || o == Greater || o == GreaterEq || o == And || o == Or || o == Not; }
    static double truth(double above) { const double t = std::clamp(above / soft + 0.5, 0., 1.); between += t > 0 && t < 1; return t; }

    double at(const double* x, double time, std::vector<double>& slope) const {
        thread_local std::vector<double> value, back;
        const size_t n = node.size();
        value.resize(n);
        for (size_t i = 0; i < n; i++) value[i] = one(node[i], value.data(), x, time);
        slope.assign(leaves.size(), 0);
        if (!leaves.empty()) {
            back.assign(n, 0);
            back[n - 1] = 1;
            for (size_t i = n; i-- > 0;) if (back[i] != 0) give(node[i], value[i], back[i], value.data(), back.data(), slope.data());
        }
        return value[n - 1];
    }
    // The same with volts and amps that swing. Sums and products keep the phase; anything else takes the size
    template <class C> C swinging(const C* x) const {
        thread_local std::vector<C> v;
        v.resize(node.size());
        const auto degrees = [](const C& z) { return std::arg(z) * 57.295779513082320877; };
        const auto db = [](const C& z) { return 20 * std::log10(std::max(std::abs(z), 1e-300)); };
        for (size_t i = 0; i < node.size(); i++) {
            const Node& n = node[i];
            switch (n.op) {
                case Leaf: { const Volts& l = leaves[size_t(n.a)]; const C z = (l.plus < 0 ? C(0) : x[l.plus]) - (l.minus < 0 ? C(0) : x[l.minus]); v[i] = l.part == 'm' ? C(std::abs(z)) : l.part == 'r' ? C(z.real()) : l.part == 'i' ? C(z.imag()) : l.part == 'p' ? C(std::arg(z)) : l.part == 'd' ? C(db(z)) : z; break; }
                case Number: v[i] = n.v; break;
                case Add: v[i] = v[size_t(n.a)] + v[size_t(n.b)]; break; case Sub: v[i] = v[size_t(n.a)] - v[size_t(n.b)]; break; case Mul: v[i] = v[size_t(n.a)] * v[size_t(n.b)]; break; case Div: v[i] = v[size_t(n.a)] / v[size_t(n.b)]; break; case Neg: v[i] = -v[size_t(n.a)]; break;
                case Mag: case Abs: v[i] = std::abs(v[size_t(n.a)]); break; case Re: v[i] = v[size_t(n.a)].real(); break; case Im: v[i] = v[size_t(n.a)].imag(); break; case Ph: v[i] = degrees(v[size_t(n.a)]); break; case Db: v[i] = db(v[size_t(n.a)]); break;
                default: {
                    thread_local std::vector<double> r;
                    r.assign(node.size(), 0);
                    for (int k : {n.a, n.op == Table ? -1 : n.b, n.op == Table ? -1 : n.c}) if (k >= 0) { const C& z = v[size_t(k)]; r[size_t(k)] = z.imag() == 0 ? z.real() : std::abs(z); }
                    v[i] = one(n, r.data(), nullptr, 0);
                }
            }
        }
        return v.back();
    }
private:
    friend class Formulas;
    static constexpr double kMost = 1e30;  // no value is larger, so that no infinity gets into the equations
    static double held(double v) { return std::isnan(v) ? 0 : std::clamp(v, -kMost, kMost); }
    static double e_to(double v) { return v > 60 ? std::exp(60.) * (1 + (v - 60)) : std::exp(v); }  // straight on from there: a first guess can lie far off
    double so(int k, const double* v) const { return condition(node[size_t(k)].op) ? v[k] : v[k] != 0; }  // how true: 0 to 1
    double one(const Node& n, const double* v, const double* x, double time) const {
        const auto A = [&] { return v[n.a]; };
        const auto B = [&] { return v[n.b]; };
        switch (n.op) {
            case Number: return n.v;
            case Leaf: { const Volts& l = leaves[size_t(n.a)]; return (l.plus < 0 ? 0 : x[l.plus]) - (l.minus < 0 ? 0 : x[l.minus]); }
            case Time: return time;
            case Add: return A() + B(); case Sub: return A() - B(); case Mul: return held(A() * B());
            case Div: return held(A() / (B() == 0 ? 1e-30 : B()));
            case Pow: return held(A() < 0 && B() != std::floor(B()) ? -std::pow(-A(), B()) : std::pow(A(), B()));
            case Neg: return -A();
            case Less: case LessEq: if (told && n.tip >= 0) return told[n.tip]; if (soft > 0) return truth(B() - A()); return n.op == Less ? A() < B() : A() <= B();
            case Greater: case GreaterEq: if (told && n.tip >= 0) return told[n.tip]; if (soft > 0) return truth(A() - B()); return n.op == Greater ? A() > B() : A() >= B();
            case Equal: return A() == B(); case Unequal: return A() != B();
            case And: if (soft > 0) return std::min(so(n.a, v), so(n.b, v)); return A() != 0 && B() != 0;
            case Or: if (soft > 0) return std::max(so(n.a, v), so(n.b, v)); return A() != 0 || B() != 0;
            case Not: return soft > 0 ? 1 - so(n.a, v) : A() == 0;
            case If: { const double t = so(n.a, v); return t == 1 ? B() : t == 0 ? v[n.c] : t * B() + (1 - t) * v[n.c]; }
            case Min: return std::min(A(), B()); case Max: return std::max(A(), B()); case Abs: return std::abs(A());
            case Sqrt: return std::sqrt(std::max(A(), 0.)); case Exp: return e_to(A()); case Log: return std::log(std::max(A(), 1e-300)); case Log10: return std::log10(std::max(A(), 1e-300));
            case Sin: return std::sin(A()); case Cos: return std::cos(A()); case Tan: return held(std::tan(A())); case Asin: return std::asin(std::clamp(A(), -1., 1.)); case Acos: return std::acos(std::clamp(A(), -1., 1.));
            case Atan: return std::atan(A()); case Atan2: return std::atan2(A(), B()); case Sinh: return held(std::sinh(A())); case Cosh: return held(std::cosh(A())); case Tanh: return std::tanh(A());
            case Mag: return std::abs(A()); case Re: return A(); case Im: return 0; case Ph: return A() < 0 ? 180 : 0; case Db: return 20 * std::log10(std::max(std::abs(A()), 1e-300));
            case Sgn: if (told && n.tip >= 0) return told[n.tip]; if (soft > 0) return 2 * truth(A()) - 1; return (A() > 0) - (A() < 0); case Step: if (told && n.tip >= 0) return told[n.tip]; if (soft > 0) return truth(A()); return A() > 0; case Ramp: return std::max(A(), 0.);
            case Pwr: return held(std::pow(std::abs(A()), B())); case Pwrs: return held(std::copysign(std::pow(std::abs(A()), B()), A()));
            case Limit: return std::min(std::max(A(), std::min(B(), v[n.c])), std::max(B(), v[n.c]));
            case Table: return in_table(n, A()).first;
            case Floor: return std::floor(A()); case Ceil: return std::ceil(A()); case Int: return std::trunc(A());
            case Asinh: return std::asinh(A()); case Acosh: return std::acosh(std::max(A(), 1.)); case Atanh: return held(std::atanh(std::clamp(A(), -1 + 1e-15, 1 - 1e-15)));
        }
        return 0;
    }
    // A table from points[b] on with c points: its value and its slope. Flat beyond both ends
    int piece_of(const Node& n, double x) const {
        const double* const p = &points[size_t(n.b)];
        if (!(x > p[0])) return 0;
        if (x >= p[2 * n.c - 2]) return n.c;
        int low = 0, high = n.c - 1;
        while (high - low > 1) { const int mid = (low + high) / 2; (p[2 * mid] <= x ? low : high) = mid; }
        return high;
    }
    std::pair<double, double> in_table(const Node& n, double x) const {
        const double* const p = &points[size_t(n.b)];
        const int high = piece_of(n, x), low = high - 1;
        if (high == 0) return {p[1], 0};
        if (high == n.c) return {p[2 * n.c - 1], 0};
        const double slope = (p[2 * high + 1] - p[2 * low + 1]) / (p[2 * high] - p[2 * low]);
        return {p[2 * low + 1] + slope * (x - p[2 * low]), slope};
    }
    void give(const Node& n, double is, double w, const double* v, double* back, double* slope) const {
        const auto a = [&](double d) { back[n.a] += w * d; };
        const auto b = [&](double d) { back[n.b] += w * d; };
        const double A = n.a >= 0 && n.op != Leaf ? v[n.a] : 0, B = n.b >= 0 && n.op != Table ? v[n.b] : 0;
        switch (n.op) {
            case Leaf: slope[n.a] += w; break;
            case Add: a(1); b(1); break; case Sub: a(1); b(-1); break; case Mul: a(B); b(A); break;
            case Div: { const double by = B == 0 ? 1e-30 : B; a(held(1 / by)); b(held(-is / by)); break; }
            case Pow: if (A != 0) { a(held(B * is / A)); if (A > 0) b(held(is * std::log(A))); } else if (B == 1) a(1); break;
            case Neg: a(-1); break;
            case If: { const double t = so(n.a, v); if (t > 0) b(t); if (t < 1) back[n.c] += w * (1 - t); if (t > 0 && t < 1) a(B - v[n.c]); break; }
            case Less: case LessEq: if (is > 0 && is < 1) { a(-1 / soft); b(1 / soft); } break;
            case Greater: case GreaterEq: if (is > 0 && is < 1) { a(1 / soft); b(-1 / soft); } break;
            case And: case Or: if (is > 0 && is < 1) { if (so(n.a, v) == is) a(1); else b(1); } break;
            case Not: if (is > 0 && is < 1) a(-1); break;
            case Sgn: if (is > -1 && is < 1 && soft > 0) a(2 / soft); break;
            case Step: if (is > 0 && is < 1) a(1 / soft); break;
            case Min: if (A <= B) a(1); else b(1); break; case Max: if (A >= B) a(1); else b(1); break; case Abs: a(A >= 0 ? 1 : -1); break;
            case Sqrt: a(A > 0 ? std::min(0.5 / is, 1e15) : 0); break; case Exp: a(A > 60 ? std::exp(60.) : is); break; case Log: a(A > 0 ? held(1 / A) : 0); break; case Log10: a(A > 0 ? held(0.43429448190325182765 / A) : 0); break;
            case Sin: a(std::cos(A)); break; case Cos: a(-std::sin(A)); break; case Tan: a(held(1 + is * is)); break;
            case Asin: a(std::abs(A) < 1 ? 1 / std::sqrt(1 - A * A) : 0); break; case Acos: a(std::abs(A) < 1 ? -1 / std::sqrt(1 - A * A) : 0); break;
            case Atan: a(1 / (1 + A * A)); break; case Atan2: { const double r = A * A + B * B; if (r > 0) { a(B / r); b(-A / r); } break; }
            case Sinh: a(held(std::cosh(A))); break; case Cosh: a(held(std::sinh(A))); break; case Tanh: a(1 - is * is); break;
            case Ramp: a(A > 0); break;
            case Asinh: a(1 / std::sqrt(A * A + 1)); break; case Acosh: a(A > 1 ? held(1 / std::sqrt(A * A - 1)) : 0); break; case Atanh: a(std::abs(A) < 1 ? held(1 / (1 - A * A)) : 0); break;
            case Pwr: if (A != 0) { a(held(B * is / A)); b(held(is * std::log(std::abs(A)))); } break;
            case Pwrs: if (A != 0) { a(held(B * std::abs(is / A))); b(held(is * std::log(std::abs(A)))); } else if (B == 1) a(1); break;
            case Limit: { const double C = v[n.c], low = std::min(B, C), high = std::max(B, C); if (A < low) (B <= C ? back[n.b] : back[n.c]) += w; else if (A > high) (B <= C ? back[n.c] : back[n.b]) += w; else a(1); break; }
            case Table: a(in_table(n, A).second); break;
            default: break;
        }
    }
};

// What a name in a sum can stand for
struct Meaning {
    std::function<const Formula*(const std::string&)> value;                  // a name such as gain: its own sum, or null when nobody gave it one
    std::function<Formula::Volts(const std::string&, const std::string&)> volts;  // V(a,b). "0" when there is only one
    std::function<Formula::Volts(const std::string&)> amps;                   // I(V1)
    std::function<Formula::Volts(const std::string&)> watts = {};             // W(Q1): what the part turns into heat
    std::function<Formula::Volts(const std::string&)> celsius = {};           // T(Q1): how warm it gets inside
    struct Function { std::vector<std::string> names; std::string sum; };
    std::function<const Function*(const std::string&)> function;              // one from .func
};

class Formulas {
public:
    explicit Formulas(const Meaning& m) : means(m) {}
    // (`where`: for what it says when it can't be read)
    Formula read(const std::string& sum) {
        s = sum; braces(); i = 0; out = {};
        const int r = either();
        skip();
        if (i < s.size()) fail(s[i] == ')' ? "one ) too many" : "it doesn't know what to do with \"" + s.substr(i, 20) + "\"");
        if (r != int(out.node.size()) - 1) out.node.push_back({Formula::Add, r, put({Formula::Number})});
        return std::move(out);
    }
    double constant(const std::string& sum) { const Formula f = read(sum); if (!f.fixed()) { i = 0; fail("it hangs on volts, amps or time, and here it has to be a number"); } return f.number(); }
private:
    const Meaning& means;
    std::string s;
    size_t i = 0;
    Formula out;
    std::vector<std::map<std::string, int>> given;  // names of the function that is being written out
    int deep = 0;
    using F = Formula;

    void braces() { for (char& c : s) if (c == '{') c = '('; else if (c == '}') c = ')'; }  // in a sum they hold together what is in them, as brackets do
    [[noreturn]] void fail(const std::string& why) const { throw std::runtime_error("the sum " + (s.size() > 80 ? s.substr(0, 77) + "..." : s) + ": " + why); }
    void skip() { while (i < s.size() && (isspace((unsigned char)s[i]) || s[i] == '\'' || s[i] == '"')) i++; }
    bool next(const char* word) {
        skip();
        const size_t n = strlen(word);
        if (s.compare(i, n, word)) return false;
        i += n;
        return true;
    }
    int put(F::Node n) {  // a sum of numbers is worked out at once
        const bool has = n.op != F::Number && n.op != F::Leaf && n.op != F::Time;
        if (has) {
            const auto number = [&](int k) { return k < 0 || out.node[size_t(k)].op == F::Number; };
            if (number(n.a) && (n.op == F::Table || number(n.b)) && (n.op == F::Table || number(n.c))) {
                std::vector<double> v(out.node.size());
                for (int k : {n.a, n.op == F::Table ? -1 : n.b, n.op == F::Table ? -1 : n.c}) if (k >= 0) v[size_t(k)] = out.node[size_t(k)].v;
                n = {F::Number, -1, -1, -1, out.one(n, v.data(), nullptr, 0)};
            } else if (n.op == F::If && number(n.a)) return out.node[size_t(n.a)].v != 0 ? n.b : n.c;
        }
        out.node.push_back(n);
        return int(out.node.size()) - 1;
    }
    int two(F::Op op, int a, int b) { return put({op, a, b}); }

    int brackets = 0;
    int either() {
        struct In { int& n; ~In() { n--; } } in_it{brackets};
        if (++brackets > 500) fail("more than 500 brackets inside each other");
        int a = or_();
        if (next("?")) { const int b = either(); if (!next(":")) fail("a ? without its :"); const int c = either(); a = put({F::If, a, b, c}); }
        return a;
    }
    int or_() { int a = and_(); while (next("||") || next("|")) a = two(F::Or, a, and_()); return a; }
    int and_() { int a = same(); while (next("&&") || next("&")) a = two(F::And, a, same()); return a; }
    int same() { int a = order(); for (;;) { if (next("==")) a = two(F::Equal, a, order()); else if (next("!=") || next("<>")) a = two(F::Unequal, a, order()); else return a; } }
    int order() { int a = sum(); for (;;) { if (next("<=")) a = two(F::LessEq, a, sum()); else if (next(">=")) a = two(F::GreaterEq, a, sum()); else if (peek("<>")) return a; else if (next("<")) a = two(F::Less, a, sum()); else if (next(">")) a = two(F::Greater, a, sum()); else return a; } }
    bool peek(const char* word) { skip(); return !s.compare(i, strlen(word), word); }
    int sum() { int a = product(); for (;;) { if (next("+")) a = two(F::Add, a, product()); else if (next("-")) a = two(F::Sub, a, product()); else return a; } }
    int product() { int a = sign(); for (;;) { if (peek("**")) return a; if (next("*")) a = two(F::Mul, a, sign()); else if (next("/")) a = two(F::Div, a, sign()); else return a; } }
    int sign() { if (next("-")) return put({F::Neg, sign()}); if (next("+")) return sign(); if (next("!") || next("~")) return put({F::Not, sign()}); return power(); }
    int power() { const int a = atom(); if (next("**")) return two(F::Pow, a, sign()); if (next("^")) { out.hat = true; return two(F::Pow, a, sign()); } return a; }

    std::string name() {
        skip();
        std::string n;
        while (i < s.size() && (isalnum((unsigned char)s[i]) || strchr("_.#$@", s[i]))) n += char(tolower((unsigned char)s[i++]));
        return n;
    }
    std::string inside() {  // the words between ( and the next , or ): a node can be called IN+ or 5
        skip();
        std::string n;
        while (i < s.size() && !strchr(",)", s[i]) ) n += char(tolower((unsigned char)s[i++]));
        while (!n.empty() && isspace((unsigned char)n.back())) n.pop_back();
        return n;
    }
    int leaf(F::Volts v) {
        for (size_t k = 0; k < out.leaves.size(); k++) if (out.leaves[k].plus == v.plus && out.leaves[k].minus == v.minus && out.leaves[k].part == v.part) return put({F::Leaf, int(k)});
        out.leaves.push_back(v);
        return put({F::Leaf, int(out.leaves.size()) - 1});
    }
    int atom() {
        skip();
        if (i >= s.size()) fail("it ends too early");
        if (next("(")) { const int a = either(); if (!next(")")) fail("a ( without its )"); return a; }
        double v;
        if (const size_t n = spice_number(s, i, v); n && s[i] != '-' && s[i] != '+') { i += n; return put({F::Number, -1, -1, -1, v}); }
        const size_t from = i;
        const std::string n = name();
        if (n.empty()) fail("it doesn't know what to do with \"" + s.substr(i, 20) + "\"");
        if (next("(")) return call(n);
        if (!given.empty()) if (const auto g = given.back().find(n); g != given.back().end()) return g->second;
        if (n == "time") return put({F::Time});
        if (const Formula* f = means.value(n)) return in(*f);
        if (n == "pi") return put({F::Number, -1, -1, -1, 3.14159265358979323846});
        if (n == "e") return put({F::Number, -1, -1, -1, 2.71828182845904523536});
        i = from;
        fail("nothing gives " + n + " a value");
    }
    int in(const Formula& f) {  // a sum inside this one
        const int base = int(out.node.size()), first = int(out.points.size());
        std::vector<int> to(f.node.size());
        (void)base;
        for (size_t k = 0; k < f.node.size(); k++) {
            F::Node n = f.node[k];
            if (n.op == F::Leaf) { to[k] = leaf(f.leaves[size_t(n.a)]); continue; }
            if (n.a >= 0) n.a = to[size_t(n.a)];
            if (n.op == F::Table) n.b += first; else { if (n.b >= 0) n.b = to[size_t(n.b)]; if (n.c >= 0) n.c = to[size_t(n.c)]; }
            to[k] = put(n);
        }
        out.points.insert(out.points.end(), f.points.begin(), f.points.end());
        return to.back();
    }
    int call(const std::string& n) {
        if (n == "v") {
            const std::string a = inside();
            std::string b = "0";
            if (next(",")) b = inside();
            if (!next(")")) fail("a V( without its )");
            return leaf(means.volts(a, b));
        }
        static const std::map<std::string, char> of{{"m", 'm'}, {"r", 'r'}, {"i", 'i'}, {"p", 'p'}, {"db", 'd'}};
        if (n.size() > 1 && (n[0] == 'v' || n[0] == 'i') && n != "if" && of.count(n.substr(1))) {
            const std::string a = inside();
            std::string b = "0";
            if (next(",")) b = inside();
            if (!next(")")) fail("a " + n + "( without its )");
            Formula::Volts v = n[0] == 'v' ? means.volts(a, b) : means.amps(a);
            v.part = of.at(n.substr(1));
            return leaf(v);
        }
        if (n == "i") { const std::string a = inside(); if (!next(")")) fail("an I( without its )"); return leaf(means.amps(a)); }
        if (n.size() == 2 && n[0] == 'i' && strchr("abcdegks", n[1])) { const std::string a = inside(); if (!next(")")) fail("an " + n + "( without its )"); return leaf(means.amps(a + ":" + n[1])); }  // into a pin of a transistor, as LTspice has it
        if (n == "t" && means.celsius) { const std::string a = inside(); if (!next(")")) fail("a T( without its )"); return leaf(means.celsius(a)); }
        if (n == "w" && means.watts) { const std::string a = inside(); if (!next(")")) fail("a W( without its )"); return leaf(means.watts(a)); }
        std::vector<int> a;
        if (!next(")")) { do a.push_back(either()); while (next(",")); if (!next(")")) fail(n + "( without its )"); }
        if (const Meaning::Function* f = means.function ? means.function(n) : nullptr) {
            if (f->names.size() != a.size()) fail(n + " takes " + std::to_string(f->names.size()) + " values, and here it has " + std::to_string(a.size()));
            if (++deep > 50) fail(n + " asks for itself");
            std::map<std::string, int> g;
            for (size_t k = 0; k < a.size(); k++) g[f->names[k]] = a[k];
            given.push_back(std::move(g));
            const std::string was = std::exchange(s, f->sum);
            const size_t at = std::exchange(i, 0);
            const int r = either();
            skip();
            if (i < s.size()) fail("it doesn't know what to do with \"" + s.substr(i, 20) + "\"");
            s = was; i = at; given.pop_back(); deep--;
            return r;
        }
        const auto needs = [&](size_t k) { if (a.size() != k) fail(n + " takes " + std::to_string(k) + (k == 1 ? " value" : " values") + ", and here it has " + std::to_string(a.size())); };
        static const std::map<std::string, F::Op> one{{"abs", F::Abs}, {"sqrt", F::Sqrt}, {"exp", F::Exp}, {"ln", F::Log}, {"log", F::Log}, {"log10", F::Log10}, {"sin", F::Sin}, {"cos", F::Cos}, {"tan", F::Tan}, {"asin", F::Asin}, {"arcsin", F::Asin}, {"acos", F::Acos}, {"arccos", F::Acos},
            {"atan", F::Atan}, {"arctan", F::Atan}, {"asinh", F::Asinh}, {"arcsinh", F::Asinh}, {"acosh", F::Acosh}, {"arccosh", F::Acosh}, {"atanh", F::Atanh}, {"arctanh", F::Atanh}, {"sinh", F::Sinh}, {"cosh", F::Cosh}, {"tanh", F::Tanh}, {"sgn", F::Sgn}, {"u", F::Step}, {"stp", F::Step}, {"uramp", F::Ramp}, {"mag", F::Mag}, {"re", F::Re}, {"real", F::Re}, {"im", F::Im}, {"imag", F::Im}, {"ph", F::Ph}, {"phase", F::Ph}, {"db", F::Db}, {"floor", F::Floor}, {"int", F::Int}, {"ceil", F::Ceil}, {"not", F::Not}};
        static const std::map<std::string, F::Op> pairs{{"pwr", F::Pwr}, {"pwrs", F::Pwrs}, {"pow", F::Pow}, {"atan2", F::Atan2}, {"min", F::Min}, {"max", F::Max}};
        if (const auto f = one.find(n); f != one.end()) { needs(1); return put({f->second, a[0]}); }
        if (const auto f = pairs.find(n); f != pairs.end()) { if (a.size() < 2 || (a.size() > 2 && n != "min" && n != "max")) needs(2); int r = a[0]; for (size_t k = 1; k < a.size(); k++) r = two(f->second, r, a[k]); return r; }
        if (n == "if" || n == "ternary_fcn") { needs(3); return put({F::If, a[0], a[1], a[2]}); }
        if (n == "limit") { needs(3); return put({F::Limit, a[0], a[1], a[2]}); }
        if (n == "table" || n == "pwl") {
            if (a.size() < 5 || a.size() % 2 == 0) fail(n + " takes what it looks up and then pairs");
            std::vector<double> p;
            for (size_t k = 1; k < a.size(); k++) { if (out.node[size_t(a[k])].op != F::Number) fail("a table takes numbers"); p.push_back(out.node[size_t(a[k])].v); }
            return table(a[0], p);
        }
        fail("it doesn't know " + n + "()");
    }
public:
    int table(int x, const std::vector<double>& p) {
        for (size_t k = 2; k < p.size(); k += 2) if (!(p[k] > p[k - 2])) fail("the first numbers of a table have to rise");
        const int from = int(out.points.size());
        out.points.insert(out.points.end(), p.begin(), p.end());
        return put({F::Table, x, from, int(p.size() / 2)});
    }
    // TABLE {sum} = (x,y) (x,y) ...
    Formula with_table(const std::string& sum, const std::vector<double>& p) {
        s = sum; braces(); i = 0; out = {};
        const int x = either();
        skip();
        if (i < s.size()) fail("it doesn't know what to do with \"" + s.substr(i, 20) + "\"");
        table(x, p);
        return std::move(out);
    }
};
