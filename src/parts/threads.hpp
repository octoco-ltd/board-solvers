// threads.hpp: one crew of threads for the whole program. Knows nothing of boards or equations.
//
//   Team team(4);
//   team.run(jobs, [&](int i) { ... });            // each job once, on whoever is free
//   team.split(size, least, [&](from, to) { ... }) // the same for a range
//   team.each(jobs, [&](int i) { ... });           // long jobs that share out steps of their own, the longest first
#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

// How many threads to use where nobody says so. In large machines half of the cores are often slow ones, or not there at all but one core that counts as two.
inline int cores() { const int all = int(std::thread::hardware_concurrency()); return all <= 4 ? std::max(1, all) : std::clamp(all / 2, 4, 8); }

// All threads of the program are one crew. A Team is the right to ask for so many of them, for one step at a time. Who is free helps where the most waits for it: first the step of the
// longest job, then the next one. So jobs that each have steps of their own can run side by side, and while one is busy with something that can't be shared, the others go on.
class Team {
public:
    explicit Team(int size) : most(std::max(1, size)) { crew().grow(most - 1); }
    int size() const { return most; }

    // Calls f(0) to f(jobs - 1), each once, on whoever is free. If one throws, the ones not yet started are left out, and the first exception comes out here once everybody has stopped.
    void run(int jobs, const std::function<void(int)>& f) const {
        if (most == 1 || jobs < 2) { for (int i = 0; i < jobs; i++) f(i); return; }
        Batch b{&f, jobs, most, false, turn};
        crew().run(b);
    }
    // The same for long jobs that share out steps of their own, the longest first: while one of those has something to share, that goes before the next job.
    void each(int jobs, const std::function<void(int)>& f) const {
        if (most == 1 || jobs < 2) { for (int i = 0; i < jobs; i++) f(i); return; }
        Batch b{&f, jobs, most, true, 0};
        crew().run(b);
    }
    // The same for a range: f(from, to), in pieces of at least `least`.
    void split(int64_t size, int64_t least, const std::function<void(int64_t, int64_t)>& f) const {
        const int parts = int(std::clamp<int64_t>(size / std::max<int64_t>(1, least), 1, this->size() * 4));
        run(this->size() == 1 ? 1 : parts, [&, all = this->size() == 1 ? 1 : parts](int i) { f(size * i / all, size * (i + 1) / all); });
    }

private:
    struct Batch {
        const std::function<void(int)>* f;
        int jobs, most;
        bool lasting;     // long jobs
        int turn;         // of the long job that this is a step of: the longest is 0
        std::atomic<int> next{0};
        std::atomic<int> inside{0};  // threads at work in it. Changes only under the lock, and so does what follows
        std::exception_ptr trouble = nullptr;
        bool open() const { return next < jobs && inside < most; }
    };
    class Crew {
    public:
        ~Crew() {
            { std::lock_guard hold(lock); stop = true; news++; }
            wake.notify_all();
            for (auto& h : helpers) h.join();
        }
        void grow(int size) {
            if (count >= size) return;
            std::lock_guard hold(lock);
            while (int(helpers.size()) < size) helpers.emplace_back([this] { help(nullptr); });
            count = int(helpers.size());
        }
        void run(Batch& b) {
            {
                std::lock_guard hold(lock);
                all.push_back(&b);
                b.inside = b.lasting ? 0 : 1;
                tell();
            }
            if (b.lasting) help(&b);
            else {
                share(b);
                for (int i = 0; i < kAwake && b.inside > 1; i++) std::this_thread::yield();
                std::unique_lock hold(lock);
                b.inside--;
                done.wait(hold, [&] { return b.inside == 0; });
            }
            {
                std::lock_guard hold(lock);
                all.erase(std::find(all.begin(), all.end(), &b));
            }
            if (b.trouble) std::rethrow_exception(b.trouble);
        }

    private:
        static constexpr int kAwake = 100;  // the next work often comes right after: only then to sleep
        void tell() { news++; if (asleep) wake.notify_all(); }
        void share(Batch& b) {
            const int before = std::exchange(turn, b.turn);
            try {
                for (int i; (i = b.next++) < b.jobs;) {
                    if (b.lasting) turn = i;
                    (*b.f)(i);
                    if (b.lasting) break;  // first see who needs help
                }
            } catch (...) {
                std::lock_guard hold(lock);
                if (!b.trouble) b.trouble = std::current_exception();
                b.next = b.jobs;
            }
            turn = before;
        }
        // Where there is something to do, under the lock: a step before a long job, and of the steps that of the longest job. Who waits for `own` begins no long job of others.
        Batch* find(const Batch* own) const {
            Batch* best = nullptr;
            for (Batch* b : all) if (b->open() && !(own && b->lasting && b != own) && (!best || std::pair(b->lasting, b->turn) < std::pair(best->lasting, best->turn))) best = b;
            return best;
        }
        // Works on whatever there is: for ever, or until all of `own` is done.
        void help(Batch* own) {
            std::unique_lock hold(lock);
            while (!stop) {
                if (Batch* b = find(own)) {
                    b->inside++;
                    hold.unlock();
                    share(*b);
                    hold.lock();
                    if (--b->inside == 0) { if (b->lasting) tell(); else done.notify_all(); }
                    continue;
                }
                if (own && own->next >= own->jobs && own->inside == 0) return;
                const int64_t seen = news;
                hold.unlock();
                for (int i = 0; i < kAwake && news == seen; i++) std::this_thread::yield();
                hold.lock();
                asleep++;
                wake.wait(hold, [&] { return news != seen; });
                asleep--;
            }
        }
        std::vector<std::thread> helpers;
        std::vector<Batch*> all;
        std::mutex lock;
        std::condition_variable wake, done;
        std::atomic<int64_t> news{0};
        std::atomic<int> count{0};
        int asleep = 0;
        bool stop = false;
    };
    static Crew& crew() { static Crew one; return one; }
    static inline thread_local int turn = 0;
    int most;
};
