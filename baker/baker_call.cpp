// OpenRAC's enhanced baker, called inside another program (baker_call.h). SPDX-License-Identifier: GPL-3.0-or-later
#include "baker_call.h"

#include <cfenv>
#include <iostream>
#include <mutex>
#include <streambuf>
#include <string>

int openrac_baker_main(int argc, char** argv) __asm__("openrac_baker_main");  // its main(), renamed by collect.sh

namespace {
std::mutex g_line;

// Takes std::cout's or std::cerr's text and hands on whole lines. The bake has no way to be told to stop, but a line it cannot
// write is an error it unwinds from cleanly.
class Lines final : public std::streambuf {
public:
    Lines(openrac_baker_line line, void* user, const volatile int* cancel) : m_line(line), m_user(user), m_cancel(cancel) {}
    void finish() { const std::lock_guard lock(g_line); if (!m_text.empty()) send(); }

private:
    std::streamsize xsputn(const char* s, std::streamsize n) override {
        const std::lock_guard lock(g_line);
        if (stopped()) return 0;
        for (std::streamsize i = 0; i < n; ++i) put(s[i]);
        return n;
    }
    int_type overflow(int_type c) override {
        const std::lock_guard lock(g_line);
        if (stopped()) return traits_type::eof();
        if (!traits_type::eq_int_type(c, traits_type::eof())) put(traits_type::to_char_type(c));
        return traits_type::not_eof(c);
    }
    int sync() override { return stopped() ? -1 : 0; }
    [[nodiscard]] bool stopped() const { return m_cancel != nullptr && *m_cancel != 0; }
    void put(char c) { if (c == '\n') send(); else m_text += c; }
    void send() { m_line(m_user, m_text.c_str()); m_text.clear(); }

    openrac_baker_line m_line;
    void* m_user;
    const volatile int* m_cancel;
    std::string m_text;
};

// Points a stream at a buffer and back.
class Taken {
public:
    Taken(std::ostream& stream, std::streambuf& to) : m_stream(stream), m_was(stream.rdbuf(&to)) {}
    ~Taken() { m_stream.rdbuf(m_was); }  // clears the stream's error too
    Taken(const Taken&) = delete;
    Taken& operator=(const Taken&) = delete;

private:
    std::ostream& m_stream;
    std::streambuf* m_was;
};
}  // namespace

extern "C" int openrac_baker_call(int argc, char** argv, openrac_baker_line line, void* user, const volatile int* cancel) {
    std::fenv_t was;
    std::fegetenv(&was);
    std::fesetround(FE_TONEAREST);
    Lines out(line, user, cancel), err(line, user, nullptr);
    int status = 1;
    {
        const Taken cout(std::cout, out), cerr(std::cerr, err);
        try {
            status = openrac_baker_main(argc, argv);
        } catch (...) {
            line(user, "probe bake: unknown failure");
        }
        out.finish();
        err.finish();
    }
    std::fesetenv(&was);
    return cancel != nullptr && *cancel != 0 && status != 0 ? 130 : status;
}
