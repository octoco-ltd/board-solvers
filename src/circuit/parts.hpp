// parts.hpp: what each kind of part does. One that isn't linear looks at a few differences of volts (or amps), its `sees`, and says which amps and which charge go along its `flows`, with their slopes.
// It never knows who asks: the circuit at rest, small signals and steps in time all use the same answer. The slopes come along with the value (Slopes), so they can't be wrong.
//
// The equations are those of SPICE (Nagel 1975; Antognetti and Massobrio, Semiconductor Device Modeling with SPICE), with what PSpice added to the diode.
#pragma once
#include "netlist.hpp"

// A number and its slopes with what the part sees
template <int N> struct Slopes {
    double v = 0, d[N] = {};
    Slopes() = default;
    Slopes(double x) : v(x) {}
    Slopes of(double value, double slope) const { Slopes r; r.v = value; for (int i = 0; i < N; i++) r.d[i] = slope * d[i]; return r; }
    friend Slopes operator+(Slopes a, const Slopes& b) { a.v += b.v; for (int i = 0; i < N; i++) a.d[i] += b.d[i]; return a; }
    friend Slopes operator-(Slopes a, const Slopes& b) { a.v -= b.v; for (int i = 0; i < N; i++) a.d[i] -= b.d[i]; return a; }
    friend Slopes operator-(Slopes a) { return a.of(-a.v, -1); }
    friend Slopes operator*(const Slopes& a, const Slopes& b) { Slopes r; r.v = a.v * b.v; for (int i = 0; i < N; i++) r.d[i] = a.d[i] * b.v + a.v * b.d[i]; return r; }
    friend Slopes operator/(const Slopes& a, const Slopes& b) { Slopes r; const double u = 1 / b.v; r.v = a.v * u; for (int i = 0; i < N; i++) r.d[i] = (a.d[i] - r.v * b.d[i]) * u; return r; }
    friend Slopes operator+(Slopes a, double b) { a.v += b; return a; }
    friend Slopes operator+(double b, Slopes a) { a.v += b; return a; }
    friend Slopes operator-(Slopes a, double b) { a.v -= b; return a; }
    friend Slopes operator-(double b, const Slopes& a) { return a.of(b - a.v, -1); }
    friend Slopes operator*(const Slopes& a, double b) { return a.of(a.v * b, b); }
    friend Slopes operator*(double b, const Slopes& a) { return a.of(a.v * b, b); }
    friend Slopes operator/(const Slopes& a, double b) { return a.of(a.v / b, 1 / b); }
    friend Slopes operator/(double b, const Slopes& a) { return a.of(b / a.v, -b / (a.v * a.v)); }
};
template <int N> Slopes<N> exp(const Slopes<N>& a) { if (a.v > 80) { const double e = std::exp(80.); return a.of(e * (a.v - 79), e); } const double e = std::exp(a.v); return a.of(e, e); }
template <int N> Slopes<N> log(const Slopes<N>& a) { return a.of(std::log(a.v), 1 / a.v); }
template <int N> Slopes<N> sqrt(const Slopes<N>& a) { const double r = std::sqrt(a.v); return a.of(r, r > 0 ? 0.5 / r : 0); }
template <int N> Slopes<N> pow(const Slopes<N>& a, double p) { const double r = std::pow(a.v, p); return a.of(r, a.v != 0 ? p * r / a.v : 0); }
template <int N> Slopes<N> tanh(const Slopes<N>& a) { const double t = std::tanh(a.v); return a.of(t, 1 - t * t); }
template <int N> Slopes<N> atan(const Slopes<N>& a) { return a.of(std::atan(a.v), 1 / (1 + a.v * a.v)); }
template <int N> Slopes<N> tan(const Slopes<N>& a) { const double t = std::tan(a.v); return a.of(t, 1 + t * t); }

namespace parts {
constexpr double kBoltzmann = 1.380649e-23, kCharge = 1.602176634e-19, kZero = 273.15, kGmin = 1e-12;
inline double thermal(double celsius) { return kBoltzmann * (celsius + kZero) / kCharge; }
inline double gap(double kelvin) { return 1.16 - 7.02e-4 * kelvin * kelvin / (kelvin + 1108); }

// How far a junction may go in one round: its amps rise e times in 26 mV, so a step that is right for a straight line can be absurd for it
inline double held_back(double now, double before, double vt, double critical) {
    if (now <= critical || std::abs(now - before) <= 2 * vt) return now;
    if (before > 0) { const double a = (now - before) / vt; return a > 0 ? before + vt * (2 + std::log(a - 1 > 1e-3 ? a - 1 : 1e-3)) : before - vt * (2 + std::log(2 - a)); }
    return now > 0 ? vt * std::log(now / vt) : before;
}
inline double critical(double is, double vt) { return vt * std::log(vt / (1.41421356237309505 * std::max(is, 1e-300))); }
// The charge of a junction with a gap that gets wider: c / (1 - v/vj)^m up to fc vj, and straight on from there
template <class S> S depleted(const S& v, double c, double vj, double m, double fc) {
    if (c == 0) return S(0);
    if (v.v < fc * vj) return c * vj / (1 - m) * (1 - pow(1 - v / vj, 1 - m));
    const double f1 = vj / (1 - m) * (1 - std::pow(1 - fc, 1 - m)), f2 = std::pow(1 - fc, 1 + m), f3 = 1 - fc * (1 + m);
    return c * (f1 + (f3 * (v - fc * vj) + m / (2 * vj) * (v * v - fc * fc * vj * vj)) / f2);
}

struct See { int plus, minus; double times = 1; };  // times * (x[plus] - x[minus]); -1: ground
struct Flow { int from, to; };                      // amps that leave `from` and arrive at `to`

class Device {
public:
    std::string name;
    std::vector<See> sees;
    std::vector<Flow> flows;
    std::vector<double> last;    // what it saw in the round before, after it was held back
    virtual ~Device() = default;
    // amps and charge of each flow, and their slopes: [flow * sees.size() + see]. Returns true when it was held back: then this round can't be the last
    virtual bool at(const double* u, double* amps, double* charge, double* g, double* c, double time) = 0;
    virtual bool stores() const { return true; }
    // How much each flow hisses at this frequency, in A2 for each Hz, from its amps and slopes at rest (g as from at()). Thermal where it is a resistance, shot noise where charges jump a junction, 1/f where the model has it
    virtual void hiss(const double* amps, const double* g, double hertz, double kelvin, double* out) const { (void)amps; (void)g; (void)hertz; (void)kelvin; for (size_t f = 0; f < flows.size(); f++) out[f] = 0; }
    virtual std::string says(const double*) const { return ""; }
    // For a switch that flips at once, and for conditions in a sum: how far each is from tipping over (below zero: it has to), and then does it
    virtual void edges(const double*, double, std::vector<double>& room) { room.clear(); }
    // Numbers that could make it do something where they get higher between two points of a step than at any point, and nobody would see it: by how many times e its amps have grown, or how far it is over a corner. `least`: a rise
    // that is worth a look, and 0 where that hangs on how large they are
    virtual double rises(const double*, double, std::vector<double>& m) const { m.clear(); return 0.5; }
    virtual void freeze(const double*, double, bool) {}  // conditions stay from now on as they are here, or are free again
    virtual bool flips_at_once() const { return false; }  // a switch
    virtual bool tips() const { return false; }   // something in it tips over: a condition, or a table from one of its pieces to the next
    virtual bool steps() const { return false; }  // it has a condition in it: true or false, and nothing between
    virtual void flip(size_t) {}
    virtual std::vector<double> state() const { return {}; }
    virtual void state(const std::vector<double>&) {}
protected:
    // From what it got at the place where it was held back, along the slopes to where it was asked
    template <int N> static void tell(const Slopes<N>& v, const double* ask, const double* had, double& out, double* slope) { double all = v.v; for (int i = 0; i < N; i++) { all += v.d[i] * (ask[i] - had[i]); slope[i] = v.d[i]; } out = all; }
    template <int N> static Slopes<N> seen(double v, int i) { Slopes<N> s(v); s.d[i] = 1; return s; }
};

inline const std::vector<std::string> kDiode{"is", "n", "rs", "cjo", "cj0", "cj", "vj", "pb", "m", "mj", "tt", "bv", "ibv", "nbv", "ikf", "ik", "isr", "nr", "fc", "eg", "xti", "tnom", "af", "kf", "level", "trs1", "trs2", "tbv1", "tbv2", "tikf", "ibvl", "nbvl", "area", "pj", "jsw", "cjp", "cjsw", "php", "vjsw", "mjsw", "allow_noopt", "dev", "lot", "trs", "tcv", "ikr"};
inline const std::vector<std::string> kBipolar{"is", "bf", "nf", "vaf", "va", "ikf", "ik", "ise", "c2", "ne", "br", "nr", "var", "vb", "ikr", "isc", "c4", "nc", "rb", "irb", "rbm", "re", "rc", "cje", "vje", "pe", "mje", "me", "tf", "xtf", "vtf", "itf", "ptf", "cjc", "vjc", "pc", "mjc", "mc", "xcjc", "tr", "cjs", "ccs", "vjs", "ps", "mjs", "ms", "xtb", "eg", "xti", "fc", "tnom", "kf", "af", "level", "nk", "subs", "iss", "ns", "trb1", "trb2", "tre1", "tre2", "trc1", "trc2", "trm1", "trm2", "rco", "vo", "gamma", "qco", "quasimod", "nepi", "dev", "lot"};
inline const std::vector<std::string> kField{"level", "vto", "vt0", "kp", "gamma", "phi", "lambda", "rd", "rs", "rg", "rb", "rds", "cbd", "cbs", "is", "js", "pb", "cgso", "cgdo", "cgbo", "rsh", "cj", "mj", "cjsw", "mjsw", "jssw", "tox", "nsub", "nss", "nfs", "tpg", "xj", "ld", "wd", "uo", "u0", "ucrit", "uexp", "utra", "vmax", "neff", "kf", "af", "fc", "delta", "theta", "eta", "kappa", "tnom", "l", "w", "n", "tt", "pbsw", "xqc", "dev", "lot", "nlev", "gdsnoi"};
inline const std::vector<std::string> kVertical{"vto", "kp", "lambda", "theta", "rd", "rs", "rg", "rb", "rds", "cgs", "cgdmax", "cgdmin", "a", "cjo", "cj0", "is", "n", "vj", "m", "fc", "tt", "bv", "ibv", "nbv", "eg", "xti", "ksubthres", "mtriode", "subthres", "phi", "tnom", "pchan", "nchan", "level", "ksub", "subslope", "subshift", "rq", "vq", "texp0", "texp1", "trd1", "trd2", "trs1", "trs2", "trg1", "trg2", "trb1", "trb2", "tcvth", "mu", "bex", "qg", "ron", "vds", "l", "w", "kf", "af"};
inline const std::vector<std::string> kJunction{"vto", "vt0", "beta", "lambda", "rd", "rs", "cgs", "cgd", "pb", "is", "fc", "kf", "af", "tnom", "b", "level", "n", "m", "xti", "eg", "betatce", "vtotc", "isr", "nr", "alpha", "vk", "dev", "lot", "nlev", "gdsnoi"};

inline void only(const Model& m, const std::vector<std::string>& may, const std::vector<std::pair<const char*, double>>& not_yet) {
    for (const auto& [n, v] : m.has) if (std::find(may.begin(), may.end(), n) == may.end() && n != "t_abs" && n != "t_rel_global" && n != "t_rel_local") { const std::string like = spice::nearest(n, may); throw std::runtime_error(m.where + ": the model " + m.name + " has " + n + ", and a " + m.kind + " has no such number" + (like.empty() ? "" : ". Is it " + like + "?")); }
    for (const auto& [n, usual] : not_yet) if (m.says(n) && m.of(n, usual) != usual) throw std::runtime_error(m.where + ": " + n + " of the model " + m.name + " isn't here yet");
}

// ---- diode. Sees: anode minus cathode, behind its resistor
struct Junction { double is, n, vt, crit, cj, vj, m, fc, tt, bv, ibv, nbv, ikf, isr, nr, kf = 0, af = 1, ibvl = 0, nbvl = 1, csw = 0, vsw = 1, msw = 0.33; };  // csw: what its side walls hold
inline double flicker(double kf, double af, double amps, double hertz) { return kf > 0 ? kf * std::pow(std::max(std::abs(amps), 1e-38), af) / hertz : 0; }
template <class S> S held_by(const Junction& j, const S& v) { const S q = depleted(v, j.cj, j.vj, j.m, j.fc); return j.csw > 0 ? q + depleted(v, j.csw, j.vsw, j.msw, j.fc) : q; }
inline Junction diode_of(const Model& m, double area, double celsius, double round = 0) {  // round: its edge, PJ
    const double t = celsius + kZero, t0 = m.of("tnom", 27) + kZero, r = t / t0, vt = thermal(celsius), eg = m.of("eg", 1.11), n = m.of("n", 1), xti = m.of("xti", 3), vj0 = m.of("vj", m.of("pb", 1)), mj = m.of("m", m.of("mj", 0.5));
    Junction j{};
    j.vt = vt; j.n = n; j.m = mj; j.fc = std::min(m.of("fc", 0.5), 0.9999); j.tt = m.of("tt", 0);
    j.is = m.of("is", 1e-14) * area * std::exp((r - 1) * eg / (n * vt)) * std::pow(r, xti / n);
    j.vj = vj0 * r - 3 * vt * std::log(r) - gap(t0) * r + gap(t);
    if (std::abs(r - 1) < 1e-12) j.vj = vj0;
    j.cj = m.of("cjo", m.of("cj0", m.of("cj", 0))) * area * (1 + mj * (4e-4 * (t - t0) + 1 - j.vj / vj0));
    j.bv = m.says("bv") ? std::abs(m.of("bv", 0)) * (1 + m.of("tbv1", 0) * (t - t0) + m.of("tbv2", 0) * (t - t0) * (t - t0)) : 0; j.ibv = std::abs(m.of("ibv", 1e-3)) * area; j.nbv = m.of("nbv", 1); j.ibvl = std::abs(m.of("ibvl", 0)) * area; j.nbvl = m.of("nbvl", 1);
    j.ikf = m.of("ikf", m.of("ik", 0)) * area * (1 + m.of("tikf", 0) * (t - t0)); j.nr = m.of("nr", 2); j.isr = m.of("isr", 0) * area * std::exp((r - 1) * eg / (j.nr * vt)) * std::pow(r, xti / j.nr);
    if (round > 0) { const double vsw = m.of("vjsw", m.of("php", 1)), msw = m.of("mjsw", 0.33); j.is += m.of("jsw", 0) * round * std::exp((r - 1) * eg / (n * vt)) * std::pow(r, xti / n); j.msw = msw; j.vsw = std::abs(r - 1) < 1e-12 ? vsw : vsw * r - 3 * vt * std::log(r) - gap(t0) * r + gap(t); j.csw = m.of("cjsw", m.of("cjp", 0)) * round * (1 + msw * (4e-4 * (t - t0) + 1 - j.vsw / vsw)); }
    j.crit = critical(j.is, n * vt); j.kf = m.of("kf", 0); j.af = m.of("af", 1);
    return j;
}
template <class S> S amps_of(const Junction& j, const S& v) {
    S i = j.is * (exp(v / (j.n * j.vt)) - 1);
    if (j.ikf > 0 && i.v > 0) i = i * sqrt(j.ikf / (j.ikf + i));
    if (j.isr > 0) { const S w = 1 - v / j.vj; i = i + j.isr * (exp(v / (j.nr * j.vt)) - 1) * pow(w * w + 0.005, j.m / 2); }
    if (j.bv > 0) i = i - j.ibv * exp(-(v + j.bv) / (j.nbv * j.vt));
    if (j.ibvl > 0 && j.bv > 0) i = i - j.ibvl * exp(-(v + j.bv) / (j.nbvl * j.vt));  // what leaks before it breaks down
    return i + kGmin * v;
}
inline double hold(const Junction& j, double v, double before) {
    if (j.bv > 0 && v < std::min(0., -j.bv + 10 * j.nbv * j.vt)) return -j.bv - held_back(-(v + j.bv), -(before + j.bv), j.nbv * j.vt, critical(j.ibv, j.nbv * j.vt));
    return held_back(v, before, j.n * j.vt, j.crit);
}
class Diode : public Device {
public:
    Junction j;
    double rises(const double* u, double, std::vector<double>& m) const override { m.assign(1, u[0] / (j.n * j.vt)); if (j.bv > 0) m.push_back(-(u[0] + j.bv) / (j.nbv * j.vt)); return 0.5; }
    bool at(const double* u, double* amps, double* charge, double* g, double* c, double) override {
        const double v = hold(j, u[0], last[0]);
        last[0] = v;
        const Slopes<1> s = seen<1>(v, 0), i = amps_of(j, s);
        tell(i, u, &v, *amps, g);
        tell(held_by(j, s) + j.tt * i, u, &v, *charge, c);
        return std::abs(v - u[0]) > 1e-9 + 1e-6 * std::abs(v);
    }
    bool stores() const override { return j.cj != 0 || j.csw != 0 || j.tt != 0; }
    void hiss(const double* amps, const double*, double hertz, double, double* out) const override { out[0] = 2 * kCharge * std::abs(amps[0]) + flicker(j.kf, j.af, amps[0], hertz); }
};

// ---- bipolar transistor, Gummel and Poon. Sees: base-emitter, base-collector and substrate-collector inside, the outer base to the collector, and base to inner base
class Bipolar : public Device {
public:
    double is, bf, nf, vaf, ikf, ise, ne, br, nr, var, ikr, isc, nc, rb, irb, rbm, cje, vje, mje, tf, xtf, vtf, itf, cjc, vjc, mjc, xcjc, tr, cjs, vjs, mjs, fc, vt, crit_f, crit_r, nk = 0.5, kf = 0, af = 1;
    double rises(const double* u, double, std::vector<double>& m) const override { m = {u[0] / (nf * vt), u[1] / (nr * vt)}; return 0.5; }
    void hiss(const double* amps, const double* g, double hertz, double kelvin, double* out) const override {
        const double base = amps[0] + amps[1];
        out[0] = 2 * kCharge * std::abs(base) + flicker(kf, af, base, hertz); out[1] = 0; out[2] = 2 * kCharge * std::abs(amps[2] - amps[1]); out[3] = 4 * kBoltzmann * kelvin * std::abs(g[3 * 5 + 4]); out[4] = out[5] = 0;
    }
    bool at(const double* u, double* amps, double* charge, double* g, double* c, double) override {
        constexpr int N = 5;
        double v[N] = {held_back(u[0], last[0], nf * vt, crit_f), held_back(u[1], last[1], nr * vt, crit_r), u[2], u[3], u[4]};
        bool held = false;
        for (int i = 0; i < N; i++) { held |= std::abs(v[i] - u[i]) > 1e-9 + 1e-6 * std::abs(v[i]); last[size_t(i)] = v[i]; }
        using S = Slopes<N>;
        const S be = seen<N>(v[0], 0), bc = seen<N>(v[1], 1), sc = seen<N>(v[2], 2), xc = seen<N>(v[3], 3), bb = seen<N>(v[4], 4);
        const S f = is * (exp(be / (nf * vt)) - 1), r = is * (exp(bc / (nr * vt)) - 1);
        const S early = 1 / (1 - (vaf > 0 ? bc / vaf : S(0)) - (var > 0 ? be / var : S(0)));
        const S high = (ikf > 0 ? f / ikf : S(0)) + (ikr > 0 ? r / ikr : S(0));
        const S square = S(std::max(1 + 4 * high.v, 1e-12)) + (high - high.v) * 4;
        const S qb = early * (1 + (nk == 0.5 ? sqrt(square) : pow(square, nk))) / 2;
        const S forward = f / qb, back = r / qb;
        const S ibe = f / bf + ise * (exp(be / (ne * vt)) - 1) + kGmin * be, ibc = r / br + isc * (exp(bc / (nc * vt)) - 1) + kGmin * bc;
        S rbb = S(rb);
        if (rb > 0) {
            const double least = rbm > 0 ? rbm : rb;
            if (irb > 0) {  // the base current crowds at the edge of the emitter: rbm + 3 (rb - rbm) (tan z - z) / (z tan2 z). Both differences are written so that no digits get lost at small currents
                const S ib = ibe + ibc, w = (S(std::max(ib.v, 1e-18)) + (ib.v > 1e-18 ? ib - ib.v : S(0))) / irb, x = 14.59025 * w, z = x / (sqrt(1 + x) + 1) / (2.4317 * sqrt(w));
                if (z.v < 0.03) rbb = least + (rb - least) * (1 - z * z * (4. / 15)); else { const S t = tan(z); rbb = least + 3 * (rb - least) * (t - z) / (z * t * t); }
            }
            else rbb = least + (rb - least) / qb;
        }
        S tff = S(tf);
        if (tf > 0 && xtf > 0) { const S w = S(std::max(f.v, 0.)).of(std::max(f.v, 0.), 1) + (f.v > 0 ? f - f.v : S(0)); const S a = itf > 0 ? w / (w + itf) : S(1); tff = tf * (1 + xtf * a * a * (vtf > 0 ? exp(bc / (1.44 * vtf)) : S(1))); }
        // Flows: inner base to inner emitter and collector, collector to emitter, along the base resistor, outer base to collector, substrate to collector
        const S i[6] = {ibe, ibc, forward - back, rb > 0 ? bb / rbb : S(0), S(0), S(0)};
        const S q[6] = {tff * forward + depleted(be, cje, vje, mje, fc), tr * r + depleted(bc, cjc * xcjc, vjc, mjc, fc), S(0), S(0), depleted(xc, cjc * (1 - xcjc), vjc, mjc, fc), depleted(sc, cjs, vjs, mjs, 0.)};
        for (int k = 0; k < 6; k++) { tell(i[k], u, v, amps[k], g + k * N); tell(q[k], u, v, charge[k], c + k * N); }
        return held;
    }
};

// ---- MOSFET, levels 1 and 3, and the vertical one. Sees: gate-source, drain-source and bulk-source inside
struct Oxide { double cox = 0, cgso = 0, cgdo = 0, cgbo = 0; };
class Field : public Device {
public:
    int level = 1;
    double vto, beta, gamma, phi, lambda, vbi, theta = 0, vmax = 0, eta = 0, kappa = 0.2, delta = 0, nfs = 0, xd = 0, leff = 1, weff = 1, xj = 0, cox_area = 0, uo = 0, vt;
    Oxide ox;
    Junction bd, bs;
    double cbd = 0, cbs = 0, cbd_side = 0, cbs_side = 0, m_side = 0.33;
    template <class S> S threshold(const S& bs_) const {  // what the bulk does to it
        const S s = bs_.v <= 0 ? sqrt(phi - bs_) : sqrt(S(phi)) / (1 + bs_ / (2 * phi));
        return vbi + gamma * s;
    }
    template <class S> S channel(const S& gs, const S& ds, const S& bs_, S& von) const {  // ds >= 0
        if (level == 1) {
            von = threshold(bs_);
            const S over = gs - von;
            if (over.v <= 0) return S(0);
            return ds.v >= over.v ? beta * (1 + lambda * ds) * over * over / 2 : beta * (1 + lambda * ds) * ds * (over - ds / 2);
        }
        // Level 3 (Liu and Nagel 1982, as in SPICE3)
        const S root = bs_.v <= 0 ? sqrt(phi - bs_) : sqrt(S(phi)) / (1 + bs_ / (2 * phi));
        S shape = S(1);
        if (xj > 0 && xd > 0) {
            const S wps = xd * root, wpsx = wps / xj, wcxj = 0.0631353 + 0.8013292 * wpsx - 0.01110777 * wpsx * wpsx, a = wpsx / (1 + wpsx);
            shape = 1 - xj / leff * ((ld / xj + wcxj) * sqrt(1 - a * a) - ld / xj);
        }
        const double narrow = delta * 0.5 * 3.14159265358979 * 11.7 * 8.854214871e-12 / std::max(cox_area, 1e-30) / weff;
        const S body = gamma * shape / (4 * root) + narrow;
        const S ratio = S(eta) * 8.15e-22 / (std::max(cox_area, 1e-30) * leff * leff * leff);
        const S vth = vbi - ratio * ds + gamma * shape * root + narrow * root * root;
        von = vth;
        double xn = 0;
        if (nfs > 0) { xn = 1 + kCharge * nfs * 1e4 / std::max(cox_area, 1e-30) + (gamma * shape.v / (2 * root.v)) ; von = vth + xn * vt; }
        const bool below = nfs > 0 ? gs.v < von.v : gs.v <= vth.v;
        if (nfs <= 0 && below) return S(0);
        const S g = below ? von : gs;
        const S mobile = 1 / (1 + theta * (g - vth));
        S sat = (g - vth) / (1 + body);
        const S fast = vmax > 0 ? uo * mobile / (vmax * leff) : S(0);  // 1/V: where the electrons get as fast as they can
        if (vmax > 0) { const S vc = 1 / fast; sat = sat + vc - sqrt(sat * sat + vc * vc); }
        const S d = ds.v < sat.v ? ds : sat;
        S i = beta * mobile * (g - vth - (1 + body) / 2 * d) * d;
        if (vmax > 0) i = i / (1 + d * fast);
        if (ds.v > sat.v && alpha > 0) {  // beyond, the channel gets shorter
            S l = sqrt(kappa * alpha * (ds - sat) + 1e-40);
            if (vmax > 0) { const S push = kappa * alpha / 2 / (leff * fast * (1 - 1 / (1 + sat * fast))); l = sqrt(push * push + kappa * alpha * (ds - sat)) - push; }
            if (l.v > leff / 2) l = leff - leff * leff / (4 * l);
            i = i / (1 - l / leff);
        }
        if (below) i = i * exp((gs - von) / (xn * vt));
        return i;
    }
    double ld = 0, alpha = 0, kf = 0, af = 1;
    double rises(const double* u, double, std::vector<double>& m) const override { m = {20 * (u[0] - vto), 20 * (u[0] - u[1] - vto), bs.is > 0 ? u[2] / (bs.n * bs.vt) : 0, bd.is > 0 ? (u[2] - u[1]) / (bd.n * bd.vt) : 0}; return 0.5; }
    void hiss(const double* amps, const double* g, double hertz, double kelvin, double* out) const override {
        const double gate = std::max(std::abs(g[0]), std::abs(g[0] + g[1]) * (last[1] < 0));  // turned round, the drain is the source
        for (int f = 0; f < 6; f++) out[f] = 0;
        out[0] = 8. / 3 * kBoltzmann * kelvin * gate + (cox_area > 0 ? flicker(kf, af, amps[0], hertz) / (cox_area * leff * leff) : 0);
        out[1] = 2 * kCharge * std::abs(amps[1]); out[2] = 2 * kCharge * std::abs(amps[2]);
    }
    bool at(const double* u, double* amps, double* charge, double* g, double* c, double) override {
        constexpr int N = 3;
        double v[N] = {u[0], u[1], u[2]};
        // Not too far at once: a gate by half a volt beyond its threshold or as much as it was over it, a drain by no more than it has or 4 V
        const double was = last[0], over = std::abs(was - vto) * 2 + 0.5, far = std::abs(last[1]) * 2 + 4;
        v[0] = std::clamp(u[0], was - over, was + over);
        v[1] = std::clamp(u[1], last[1] - far, last[1] + far);
        v[2] = bs.is > 0 ? held_back(u[2], last[2], bs.n * bs.vt, bs.crit) : u[2];
        if (bd.is > 0) { const double d = v[2] - v[1], h = held_back(d, last[2] - last[1], bd.n * bd.vt, bd.crit); if (h < d) v[2] = h + v[1]; }
        bool held = false;
        for (int i = 0; i < N; i++) { held |= std::abs(v[i] - u[i]) > 1e-9 + 1e-6 * std::abs(v[i]); last[size_t(i)] = v[i]; }
        using S = Slopes<N>;
        const S gs = seen<N>(v[0], 0), ds = seen<N>(v[1], 1), bs_ = seen<N>(v[2], 2), gd = gs - ds, bd_ = bs_ - ds;
        S von;
        const S id = ds.v >= 0 ? channel(gs, ds, bs_, von) : -channel(gd, -ds, bd_, von);
        const S ibs = bs.is > 0 ? amps_of(bs, bs_) : kGmin * bs_, ibd = bd.is > 0 ? amps_of(bd, bd_) : kGmin * bd_;
        S qs = ox.cgso * gs, qd = ox.cgdo * gd, qb = ox.cgbo * (gs - bs_);
        if (ox.cox > 0) {  // the charge in the channel, shared out as Ward and Dutton do, and what the gate has against the bulk. All of it hangs on the volts alone, so none gets lost
            const S a = (ds.v >= 0 ? gs : gd) - von, b = a - (ds.v >= 0 ? ds : -ds);
            if (a.v > 0) {
                const S x = a, y = b.v > 0 ? b : S(0), all = ox.cox * 2. / 3 * (x * x + x * y + y * y) / (x + y), drain = ox.cox * (4 * x * x * x + 8 * x * x * y + 12 * x * y * y + 6 * y * y * y) / (15 * (x + y) * (x + y));
                (ds.v >= 0 ? qd : qs) = (ds.v >= 0 ? qd : qs) + drain;
                (ds.v >= 0 ? qs : qd) = (ds.v >= 0 ? qs : qd) + all - drain;
            }
            // Under the gate the bulk is pushed empty, deeper with more volts between the two, until a channel shields it. Below the flat band it gathers charge instead, as a plain capacitor does
            const S past = (a.v > 0 ? von : ds.v >= 0 ? gs : gd) - (ds.v >= 0 ? bs_ : bd_) - (vbi - phi);
            qb = qb + ox.cox * (past.v <= 0 ? past : gamma > 0 ? gamma * past / (gamma / 2 + sqrt(gamma * gamma / 4 + past)) : S(0));
        }
        const S sbs = depleted(bs_, cbs, bs.vj, bs.m, bs.fc) + depleted(bs_, cbs_side, bs.vj, m_side, bs.fc) + bs.tt * (bs.is > 0 ? ibs : S(0)), sbd = depleted(bd_, cbd, bd.vj, bd.m, bd.fc) + depleted(bd_, cbd_side, bd.vj, m_side, bd.fc) + bd.tt * (bd.is > 0 ? ibd : S(0));
        const S i[5] = {id, ibs, ibd, S(0), S(0)}, q[5] = {S(0), sbs, sbd, qs, qd};
        for (int k = 0; k < 5; k++) { tell(i[k], u, v, amps[k], g + k * N); tell(q[k], u, v, charge[k], c + k * N); }
        tell(S(0), u, v, amps[5], g + 5 * N); tell(qb, u, v, charge[5], c + 5 * N);
        return held;
    }
    bool stores() const override { return ox.cox > 0 || ox.cgso > 0 || ox.cgdo > 0 || ox.cgbo > 0 || cbd > 0 || cbs > 0 || cbd_side > 0 || cbs_side > 0 || bd.tt > 0; }
};
// The one of LTspice and ngspice for power: no bulk, a gate-drain capacitance that falls off as the drain rises, a diode from source to drain
class Vertical : public Device {
public:
    double vto, kp, lambda, theta, mtriode, sub, cgs, cgdmax, cgdmin, a;
    double rises(const double* u, double, std::vector<double>& m) const override { m = {20 * (u[0] - vto), 20 * (u[0] - u[1] - vto)}; return 0.5; }
    void hiss(const double*, const double* g, double, double kelvin, double* out) const override { out[0] = 8. / 3 * kBoltzmann * kelvin * std::abs(g[0]); out[1] = out[2] = 0; }
    bool at(const double* u, double* amps, double* charge, double* g, double* c, double) override {
        constexpr int N = 2;
        double v[N] = {std::clamp(u[0], last[0] - std::abs(last[0] - vto) * 2 - 0.5, last[0] + std::abs(last[0] - vto) * 2 + 0.5), std::clamp(u[1], last[1] - std::abs(last[1]) * 2 - 4, last[1] + std::abs(last[1]) * 2 + 4)};
        bool held = false;
        for (int i = 0; i < N; i++) { held |= std::abs(v[i] - u[i]) > 1e-9 + 1e-6 * std::abs(v[i]); last[size_t(i)] = v[i]; }
        using S = Slopes<N>;
        const S gs = seen<N>(v[0], 0), ds = seen<N>(v[1], 1), gd = gs - ds;
        const auto channel = [&](const S& gs_, const S& ds_) {
            S over = gs_ - vto;
            if (sub > 0) over = over.v > 0 ? over + sub * log(1 + exp(-over / sub)) : sub * log(1 + exp(over / sub));  // goes out softly. Twice the same, for where exp would get too large
            if (over.v <= 0) return S(0);
            const S k = kp / (1 + theta * over), d = ds_ * mtriode;
            return d.v >= over.v ? k * (1 + lambda * ds_) * over * over / 2 : k * (1 + lambda * ds_) * d * (over - d / 2);
        };
        const S id = ds.v >= 0 ? channel(gs, ds) : -channel(gd, -ds);
        // dQ/dV of gate and drain: cgdmin + half of what is above it times 1 + tanh(a v), or the tail below zero. Its integral is the charge
        const double span = cgdmax - cgdmin;
        const S x = a * gd;
        const S soft = gd.v >= 0 ? span / (1 + 1.57079632679489662) * (gd * 1.57079632679489662 + (x.v < 300 ? log((exp(x) + exp(-x)) / 2) : x - 0.69314718055994531) / a) : span / (1 + 1.57079632679489662) * (gd * 1.57079632679489662 + (x * atan(x) - log(1 + x * x) / 2) / a);
        tell(id, u, v, amps[0], g); tell(S(0), u, v, charge[0], c);
        tell(S(0), u, v, amps[1], g + N); tell(cgs * gs, u, v, charge[1], c + N);
        tell(S(0), u, v, amps[2], g + 2 * N); tell(cgdmin * gd + soft, u, v, charge[2], c + 2 * N);
        return held;
    }
};

// ---- JFET. Sees: gate-source and gate-drain inside
class JunctionFet : public Device {
public:
    double vto, beta, lambda, b = 1, alpha = 0, vk = 0;
    Junction gs, gd;
    double rises(const double* u, double, std::vector<double>& m) const override { m = {u[0] / (gs.n * gs.vt), u[1] / (gd.n * gd.vt), 20 * (u[0] - vto), 20 * (u[1] - vto)}; return 0.5; }
    void hiss(const double* amps, const double* g, double hertz, double kelvin, double* out) const override { out[0] = 8. / 3 * kBoltzmann * kelvin * std::abs(g[0]) + flicker(gs.kf, gs.af, amps[0], hertz); out[1] = 2 * kCharge * std::abs(amps[1]); out[2] = 2 * kCharge * std::abs(amps[2]); }
    bool at(const double* u, double* amps, double* charge, double* g, double* c, double) override {
        constexpr int N = 2;
        double v[N] = {held_back(u[0], last[0], gs.n * gs.vt, gs.crit), held_back(u[1], last[1], gd.n * gd.vt, gd.crit)};
        bool held = false;
        for (int i = 0; i < N; i++) { held |= std::abs(v[i] - u[i]) > 1e-9 + 1e-6 * std::abs(v[i]); last[size_t(i)] = v[i]; }
        using S = Slopes<N>;
        const S a = seen<N>(v[0], 0), d = seen<N>(v[1], 1), ds = a - d;
        const auto channel = [&](const S& g_, const S& ds_) { const S o = g_ - vto; if (o.v <= 0) return S(0); return ds_.v >= o.v ? beta * (1 + lambda * ds_) * o * o : beta * (1 + lambda * ds_) * ds_ * (2 * o - ds_); };
        const S id = ds.v >= 0 ? channel(a, ds) : -channel(d, -ds);
        tell(id, u, v, amps[0], g); tell(S(0), u, v, charge[0], c);
        tell(amps_of(gs, a), u, v, amps[1], g + N); tell(depleted(a, gs.cj, gs.vj, gs.m, gs.fc), u, v, charge[1], c + N);
        // Beyond the knee some carriers hit others loose, and those leave through the gate (PSpice's ALPHA and VK)
        S loose = S(0);
        if (alpha > 0 && ds.v > 0) if (const S over = a - vto, past = ds - over; over.v > 0 && past.v > 1e-6) loose = id * alpha * past * exp(-vk / past);
        tell(amps_of(gd, d) - loose, u, v, amps[2], g + 2 * N); tell(depleted(d, gd.cj, gd.vj, gd.m, gd.fc), u, v, charge[2], c + 2 * N);
        return held;
    }
};

// ---- a source by a sum, or a resistor that hangs on volts. Sees what is in its sum
class BySum : public Device {
public:
    Formula f;
    bool ohms = false;  // then the amps are volts through so many ohms, and what it sees last are its own volts
    std::vector<double> x, slope;
    double rises(const double* u, double t, std::vector<double>& m) const override { f.corners(u, t, m); return 0; }
    bool at(const double* u, double* amps, double* charge, double* g, double* c, double time) override {
        // (its leaves are numbered as what it sees)
        if (held) Formula::told = is.data();
        const double v = f.at(u, time, slope);
        Formula::told = nullptr;
        const size_t n = sees.size();
        *charge = 0;
        for (size_t i = 0; i < n; i++) { g[i] = 0; c[i] = 0; }
        for (size_t i = 0; i < f.leaves.size(); i++) g[size_t(f.leaves[i].plus)] += slope[i];
        if (!ohms) { *amps = v; return false; }
        const double r = std::abs(v) < 1e-9 ? 1e-9 : v, w = u[n - 1];
        *amps = w / r;
        for (size_t i = 0; i < n; i++) g[i] *= -w / (r * r);
        g[n - 1] += 1 / r;
        return false;
    }
    bool stores() const override { return false; }
    bool tips() const override { return !f.tips.empty(); }
    bool steps() const override { return f.has_steps(); }
    std::vector<double> is, then;  // its conditions, while they are held
    bool held = false;
    void edges(const double* u, double t, std::vector<double>& room) override { room.clear(); if (!held) return; room.resize(is.size()); then.resize(is.size()); f.edges(u, t, is.data(), room.data(), then.data()); }
    void flip(size_t k) override { is[k] = then[k]; }
    void freeze(const double* u, double t, bool on) override { held = on && !f.tips.empty(); if (held) { is.resize(f.tips.size()); f.edges(u, t, nullptr, nullptr, is.data()); } }
    std::vector<double> state() const override { return is; }
    void state(const std::vector<double>& s) override { is = s; }
};

// ---- switches. Sees: what it watches, and its own volts
class SoftSwitch : public Device {  // between on and off by the logarithm of its ohms, as PSpice's: no step anywhere
public:
    double ron, roff, von, voff;
    double rises(const double* u, double, std::vector<double>& m) const override { m = {u[0], -u[0]}; return 0; }
    bool at(const double* u, double* amps, double* charge, double* g, double* c, double) override {
        const double lm = std::log(std::sqrt(ron * roff)), lr = std::log(ron / roff), vm = (von + voff) / 2, vd = von - voff, w = u[0];
        double r, slope = 0;
        if (vd == 0) r = w >= von ? ron : roff;
        else if ((vd > 0 && w >= von) || (vd < 0 && w <= von)) r = ron;
        else if ((vd > 0 && w <= voff) || (vd < 0 && w >= voff)) r = roff;
        else { const double y = (w - vm) / vd; r = std::exp(lm + 1.5 * lr * y - 2 * lr * y * y * y); slope = -(1.5 * lr - 6 * lr * y * y) / vd / r; }
        *amps = u[1] / r; g[0] = u[1] * slope; g[1] = 1 / r; *charge = c[0] = c[1] = 0;
        return false;
    }
    bool stores() const override { return false; }
};
class HardSwitch : public Device {  // flips at once at vt + vh, and back at vt - vh
public:
    double ron, roff, vt, vh;
    bool on = false;
    bool flips_at_once() const override { return true; }
    bool at(const double* u, double* amps, double* charge, double* g, double* c, double) override { const double s = 1 / (on ? ron : roff); *amps = u[1] * s; g[0] = 0; g[1] = s; *charge = c[0] = c[1] = 0; return false; }
    bool stores() const override { return false; }
    void edges(const double* u, double, std::vector<double>& room) override { const double d = on ? u[0] - (vt - vh) : (vt + vh) - u[0]; room.assign(1, d == 0 && !on ? -1e-300 : d); }
    void flip(size_t) override { on = !on; }
    std::vector<double> state() const override { return {double(on)}; }
    void state(const std::vector<double>& s) override { on = s[0] != 0; }
};
}
