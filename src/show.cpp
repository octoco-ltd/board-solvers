// show.cpp: a still of a picture that dc or ac wrote, as a PNG file, without a browser. What --help says is right below.
#include "parts/facts.hpp"
#include "parts/font.hpp"
#include "parts/tool.hpp"
#include "show/caption.hpp"

static const char* const kOptions = R"help(
show page.html still.png [--look 2 | --at J3.1 | --at 108,68.4,B.Cu] [--state on] [--hertz 1e8] [--volts | --amps] [--layer B.Cu] [--net /GND] [--top] [--size 2400x1350] [--bare]
show page.html --check

Renders a PNG image from a page that dc or ac wrote with --picture, without a browser. Use it in a chat, a report or a pull request. The image has the same view and the same results as the page. Nothing is solved again.
Without options: the whole board in an exploded view with the current density, the worst places and the best changes. The numbers on the board belong to that list.

--check: lists what the page contains: states, frequencies, layers, nets, and the numbered places for --look. Renders nothing.
--look: one numbered place, close up.
--at: a pin, a component or a point, close up. A point is x,y in mm as in KiCad, with a layer if it isn't the top one.
--state, --hertz: one of the solved states and frequencies. The default is the one that the page opens with.
--volts: voltage drop, for direct current only. --amps: current density. The default is the one that fits --look, and else the current density.
--layer: only this layer. --net: only this net.
--top: straight from above with a scale in mm, to compare with the layout. Use it with --layer, because the upper layers cover the lower ones.
--size: width and height in pixels, each from 300 to 8000. A tall image gets a layout for phones.
--bare: no text.
--threads: the default is the number of fast cores.

The output describes the image in text, so that an agent knows what it shows:
still  out.png  2400 x 1350  state on  shows current density  scale to 84.1 A/mm2
says   J3.1 gets 23.4 V: 83.0 mV voltage drop in the copper, supply and return path; off by at most 130 µV
mark   2  Make this track twice as wide  −9.26%: 75.3 mV drop remains, on /BUS  at 108 68.4  F.Cu
place  left 80.114  top 52.087  mm a point 0.024513  on F.Cu      only with --top: the board position of the top left corner, and the size of a pixel in mm

Exit codes: 0, 1 if it can't render the image (with the reason), 2 if it was called incorrectly.
)help";

namespace {
struct Spot { Vec at; int layer, to = -1; };
// "there is no layer X. There are: ..."
[[noreturn]] void none(const std::string& what, const std::string& name, const std::vector<std::string>& all) { throw std::runtime_error("there is no " + what + " " + name + " in this page. There " + (all.size() == 1 ? "is: " : "are: ") + some_of(like(name, all), 8)); }
int one_of(const std::string& what, const std::string& name, const std::vector<std::string>& all) {
    const auto f = std::find(all.begin(), all.end(), name);
    if (f == all.end()) none(what, name, all);
    return int(f - all.begin());
}
std::vector<std::string> layers_of(const Scene& s) { std::vector<std::string> v; for (const Scene::Layer& l : s.layers) v.push_back(l.name); return v; }

// Which state of the page: of alternating current each has one at each frequency
int state_of(const Json& answer, const std::string& name, const std::string& hertz) {
    const auto list = [](const Json* j) { return j ? j->all : std::vector<Json>{}; };
    const Json& maps = *answer.get("maps");
    std::vector<std::string> states;
    for (const Json& j : list(answer.get("states"))) states.push_back(j.word);
    const std::vector<Json> solved = list(maps.get("hertz"));
    const int many = std::max(1, int(solved.size())), first = int(maps.num("first", 0));
    const int s = name.empty() ? first / many : one_of("state", name, states);
    int f = first % many;
    if (!hertz.empty()) {
        if (solved.empty()) throw std::runtime_error("this page is from dc and has no frequencies");
        char* end;
        const double want = strtod(hertz.c_str(), &end);
        std::vector<std::string> all;
        for (const Json& j : solved) all.push_back(printed("%g", j.value));
        if (*end || !(want > 0)) throw std::runtime_error("--hertz takes a number, not " + hertz);
        for (int i = 0; i < many; i++) if (std::abs(std::log(solved[size_t(i)].value / want)) < std::abs(std::log(solved[size_t(f)].value / want))) f = i;
        if (std::abs(solved[size_t(f)].value / want - 1) > 0.01) throw std::runtime_error("this page has no results at " + hertz + " Hz. It has: " + some_of(all, 40));
    }
    return s * many + f;
}

std::string place_of(const Scene& s, const Spot& q) { return printed("%.1f", q.at.x) + ", " + printed("%.1f", q.at.y) + " mm on " + s.layers[size_t(q.layer)].name + (q.to > q.layer ? " to " + s.layers[size_t(q.to)].name : ""); }

// A pin, a part, or "x,y,layer"
struct Aim { Spot spot; std::string title, value, note; };
Aim aimed(const Scene& s, const std::string& what, const std::string& layer, bool volts) {
    const auto reads = [&](const Scene::Seen& q) { return volts ? told::with(std::abs(q.value), "V") + " drop" : s.alternating() ? told::with(q.flows, "A/mm") : told::plain(q.flows) + " A/mm²"; };
    double x, y;
    char of[64] = "", rest = 0;
    if (const int n = sscanf(what.c_str(), "%lf,%lf,%63[^\n]%c", &x, &y, of, &rest); n >= 2) {
        const Spot q{{x, y}, *of ? one_of("layer", of, layers_of(s)) : layer.empty() ? 0 : one_of("layer", layer, layers_of(s))};
        const std::optional<Scene::Seen> here = s.read(q.layer, q.at);
        if (!here) {  // what is nearest to it, so that the next try is right
            const Scene::Layer& l = s.layers[size_t(q.layer)];
            double least = 1e30;
            Vec best;
            for (uint32_t c : l.cells) { const Vec v{s.grid.left + (c % uint32_t(s.grid.wide) + 0.5) * s.grid.step, s.grid.top + (c / uint32_t(s.grid.wide) + 0.5) * s.grid.step}; if (const double d = length(v - q.at); d < least) { least = d; best = v; } }
            throw std::runtime_error("at " + what + " there is no solved copper" + (least < 1e30 ? ". The nearest on " + l.name + " is " + told::plain(least) + " mm away, at " + printed("%.2f", best.x) + "," + printed("%.2f", best.y) : ""));
        }
        return {q, s.nets[size_t(here->net)], reads(*here), ""};
    }
    std::vector<std::string> known;
    for (const Json& f : s.answer.get("facts")->all) if (const Json* p = f.get("at"); f.str("fact") == "pin" && p && p->all.size() == 2) {
        known.push_back(f.str("pin"));
        if (f.str("pin") != what || (!s.alternating() && f.str("state") != s.state_name())) continue;
        const Spot q{{p->all[0].value, p->all[1].value}, one_of("layer", f.str("layer"), layers_of(s))};
        return {q, what, volts ? told::with(std::abs(f.num("volts")), "V") + " drop" : told::with(std::abs(f.num("amps")), "A"), (volts ? "relative to " + f.str("against") + " on " : f.num("amps") < 0 ? "out of " : "into ") + f.str("net")};
    }
    for (const Scene::Hop& h : s.hops) for (const bool second : {false, true}) {
        const std::string& pin = second ? h.to : h.from;
        known.push_back(pin);
        if (pin == what) return {{second ? h.b : h.a, second ? h.below : h.on}, what, told::with(std::abs(h.amps), "A"), "current through the component, from " + h.from + " to " + h.to};
    }
    for (const Scene::Part& p : s.parts) {
        known.push_back(p.name);
        if (p.name != what) continue;
        for (const Scene::Hop& h : s.hops) if (h.from.substr(0, h.from.rfind('.')) == what) return {{(p.box[0] + p.box[2]) * 0.5, p.back ? int(s.layers.size()) - 1 : 0}, what, told::with(std::abs(h.amps), "A"), "current from " + h.from + " to " + h.to};
        return {{(p.box[0] + p.box[2]) * 0.5, p.back ? int(s.layers.size()) - 1 : 0}, what, "", "not in the question"};
    }
    none("pin or component", what, known);
}
std::string told_in_line(const Words& w) { return w.title + (w.value.empty() ? "" : "  " + w.value) + (w.note.empty() ? "" : ": " + w.note) + (w.sure.empty() ? "" : "; " + w.sure); }
void mark(Facts& facts, const Scene& s, size_t number, const Scene::Look& l) {
    auto f = facts.add("mark");
    f.n("   ", "number", double(number)).s("  ", "title", l.title).s("  ", "value", l.value).s(": ", "note", l.note);
    if (l.at) f.n("  at ", "x", l.at->x).n(" ", "y", l.at->y).s("  ", "layer", s.layers[size_t(l.layer)].name);
    f.say();
}
}  // namespace

int main(int argc, char** argv) try {
    if (helped(argc, argv, {{"", kOptions}})) return 0;
    Called to("show", argc, argv);
    const bool check = to.flag("--check"), volts = to.flag("--volts"), amps = to.flag("--amps"), from_top = to.flag("--top"), bare = to.flag("--bare");
    const int look = int(to.number("--look", 0, 1, 1000, true));
    const std::string at = to.text("--at", "a pin, a component or x,y,layer"), state = to.text("--state", "a state"), hertz = to.text("--hertz", "a frequency"), layer = to.text("--layer", "a layer"), net = to.text("--net", "a net"), sized = to.text("--size", "a size such as 2400x1350");
    const int threads = int(to.number("--threads", cores(), 1, 256, true));
    int wide = 2400, tall = 1350;
    if (!sized.empty()) { char rest; if (sscanf(sized.c_str(), "%dx%d%c", &wide, &tall, &rest) != 2 || std::min(wide, tall) < 300 || std::max(wide, tall) > 8000) to.say("--size takes two numbers from 300 to 8000 with an x between them, such as 2400x1350, not " + sized); }
    if (volts && amps) to.say("use --volts or --amps, not both");
    if (look && !at.empty()) to.say("use --look or --at, not both");
    const std::vector<std::string> files = to.rest(check ? 1 : 2, check ? "show page.html --check" : "show page.html still.png");
    if (to.wrong()) return 2;
    if (!check) may_write(files[1], {files[0]});

    const Team team(threads);
    Json answer = Scene::in_page(files[0]);
    const int which = state_of(answer, state, hertz);
    const Scene s(std::move(answer), which, team);
    Facts facts;
    Words words;
    words.title = s.title; words.note = s.note; words.sure = s.sure; words.looks = s.looks; words.none = bare;
    if (check) {
        facts.add("page").s("  ", "board", s.board).s("  question ", "question", s.question).s("  by ", "by", s.by).say();
        facts.add("states").s("  ", "names", some_of(s.states, 40)).say();
        if (s.alternating()) { std::vector<std::string> all; for (double h : s.hertz) all.push_back(printed("%g", h)); facts.add("hertz").s("  ", "solved at", some_of(all, 60)).say(); }
        facts.add("layers").s("  ", "names", some_of(layers_of(s), 40)).say();
        facts.add("nets").s("  ", "names", some_of(s.nets, 40)).say();
        facts.add("says").s("  ", "text", told_in_line(words)).s("  state ", "state", s.state_name()).say();
        for (size_t i = 0; i < s.looks.size(); i++) mark(facts, s, i + 1, s.looks[i]);
        return 0;
    }

    Wish wish;
    wish.volts = volts;
    wish.apart = !from_top;
    if (volts && s.alternating()) throw std::runtime_error("--volts works only for pages from dc. With alternating current, the voltage between two points depends on the path between them");
    if (!net.empty()) wish.net = one_of("net", net, s.nets);
    if (!layer.empty()) { wish.layer = one_of("layer", layer, layers_of(s)); wish.alone = true; }
    std::optional<Spot> spot;
    if (look) {
        if (size_t(look) > s.looks.size()) throw std::runtime_error(s.looks.empty() ? "this state has no numbered places" : "this state has places 1 to " + std::to_string(s.looks.size()) + ", not " + std::to_string(look) + ". --check lists them");
        const Scene::Look l = s.looks[size_t(look) - 1];
        if (!volts && !amps) wish.volts = l.show == "volts" && !s.alternating();
        words.title = l.title; words.value = l.value; words.note = l.note; words.tone = l.tone; words.sure.clear(); words.looks = {l}; words.list = false;
        if (l.at) { spot = Spot{*l.at, l.layer, l.to}; words.sure = "at " + place_of(s, *spot); }
    } else if (!at.empty()) {
        const Aim a = aimed(s, at, layer, volts);
        words.title = a.title; words.value = a.value; words.note = a.note; words.sure = "at " + place_of(s, a.spot); words.list = false;
        words.looks = {{"plain", a.title, a.value.empty() ? a.title : a.value, a.note, volts ? "volts" : "amps", a.spot.at, a.spot.layer}};
        spot = a.spot;
    }
    if (spot && !wish.alone) { wish.layer = spot->layer; wish.to = spot->to; }
    if (spot && wish.alone && wish.layer != spot->layer) throw std::runtime_error("that is on " + s.layers[size_t(spot->layer)].name + ", but --layer shows only " + layer);

    const Letter letters{Letters(kThin), Letters(kStrong)};
    const Plan plan = planned(s, words, letters, wide, tall);
    wish.rows = std::clamp(std::min(wide - plan.room.left - plan.room.right, (tall - plan.room.top - plan.room.bottom) * 1.5) / plan.k / 9, 38., 105.);
    if (bare) wish.rows = 90;
    const Space space(s, wish, team);
    const double k = bare ? std::min(wide, tall) / 675. : plan.k;
    Eye eye;
    if (spot) {
        const double r = std::clamp(space.size * 0.2, 9., 26.), z = space.height[size_t(spot->layer)];
        if (!from_top) { eye.yaw = -0.38; eye.tilt = 0.74; }
        eye = fitting(eye, spot->at - Vec{r, 0.8 * r}, spot->at + Vec{r, 0.8 * r}, z, z, wide, tall, plan.room);
        eye.x = spot->at.x; eye.y = spot->at.y; eye.z = z;
    } else {  // turned further where the board then fills more of the picture
        bool first = true;
        for (double yaw : from_top ? std::vector<double>{0} : std::vector<double>{-0.5, -0.8, -1.1}) {
            Eye q;
            q.yaw = yaw; q.tilt = from_top ? 0 : 0.98;
            q = space.whole(q, wide, tall, plan.room);
            if (first || q.size < eye.size * 0.93) eye = q;
            first = false;
        }
    }
    const View view(eye, wide, tall, plan.room);
    Image all = space.drawn(view, k);
    const std::vector<Said> said = caption(all, s, space, view, plan, words, letters);
    write(files[1], png(all, kStillMark, team), {files[0]});

    auto f = facts.add("still");
    f.s("  ", "file", files[1]).n("  ", "wide", wide).n(" x ", "tall", tall).s("  state ", "state", s.state_name());
    if (s.alternating()) f.n("  hertz ", "hertz", s.now_hertz());
    f.s("  shows ", "shows", wish.volts ? "voltage drop" : "current density").n("  scale to ", "scale to", space.top, "%.4g").text(wish.volts ? " V" : s.alternating() ? " A/mm" : " A/mm2");
    if (wish.net >= 0) f.s("  net ", "net", net);
    if (wish.alone) f.s("  layer ", "layer", layer);
    f.say();
    if (from_top) {  // which place a point of it is, for who wants to draw on it or measure in it
        const size_t on = size_t(std::max(0, wish.layer));
        const Vec a = view.on(0, 0, space.height[on]).value_or(Vec{}), b = view.on(wide, 0, space.height[on]).value_or(Vec{});
        facts.add("place").n("  left ", "left", a.x, "%.3f").n("  top ", "top", a.y, "%.3f").n("  mm a point ", "mm a point", (b.x - a.x) / wide, "%.6f").s("  on ", "layer", s.layers[on].name).say();
    }
    facts.add("says").s("  ", "text", told_in_line(words)).say();
    if (words.list && !bare) for (const Said& q : said) mark(facts, s, q.number, q.look);
    return 0;
} catch (const std::exception& e) { return cant(e); }
