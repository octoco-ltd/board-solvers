// answered.hpp: what answered, and what: a fingerprint of the program's source, of the board's file and of the question's. Two answers with the same three are the same answer. And a solver that somebody changed
// says so, until it has passed the whole exam: tools/ftlc gives it SOURCE and PASSED when it builds it.
#pragma once
#include "facts.hpp"
#include "remember.hpp"

inline std::string print_of(const std::string& bytes) {
    Fingerprint f;
    f.add(std::string_view(bytes));
    char t[20];
    snprintf(t, sizeof t, "%016llx", (unsigned long long)f.key().first);
    return t;
}
inline void answered_by(Facts& facts, const char* program, const std::string& board, const std::string& question) {
#ifdef SOURCE
    const std::string source = SOURCE, exam = PASSED ? "passed the exam" : "changed since it passed the exam";
#else
    const std::string source = "unknown", exam = "not built with tools/ftlc, so nobody knows whether this source passed the exam";
#endif
    auto fact = facts.add("by");
    fact.s("    ", "program", program).s("  source ", "source", source).s("  board ", "board", print_of(board));
    if (!question.empty()) fact.s("  question ", "question", print_of(question));
    fact.s("  ", "exam", exam);
    if (!exam.starts_with("passed")) fact.must();
    fact.say();
}
