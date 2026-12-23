// ============================================================
//  2026-12-23: a REPORT that could not be sent is kept and sent again
//  (core/ReportOutbox.h)
// ============================================================

#include "core/ReportOutbox.h"

#include <cstdio>
#include <string>

using namespace raduk::core::report;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

int main() {
    printf("report_outbox\n");

    printf("\n1. the wait between tries\n");
    Check(RetryDelaySec(0) == 0, "a fresh report is sent at once");
    Check(RetryDelaySec(1) == 60 && RetryDelaySec(2) == 120 && RetryDelaySec(3) == 300 &&
          RetryDelaySec(4) == 600, "1, 2, 5, 10 minutes");
    Check(RetryDelaySec(5) == 900 && RetryDelaySec(500) == 900, "then every 15 minutes, never giving up");

    printf("\n2. the marker\n");
    {
        Pending p;
        Check(Due(p, 0), "a marker just written is due");
        p = AfterFailure(p, 1000, "git push: could not resolve host\r\nsecond line");
        Check(p.attempts == 1 && p.nextUtc == 1060, "one failure: tried again a minute later");
        Check(p.last.find('\n') == std::string::npos && p.last.find("could not resolve host") != std::string::npos,
              "the reason is kept on one line");
        Check(!Due(p, 1059) && Due(p, 1060), "not before its time, then due");
        const Pending q = ParsePending(FormatPending(p));
        Check(q.attempts == p.attempts && q.nextUtc == p.nextUtc && q.last == p.last, "written and read back the same");
        const Pending r = ParsePending("attempts=3\r\nnext_utc=1766300000\r\nlast=x=y\r\n");
        Check(r.attempts == 3 && r.nextUtc == 1766300000LL && r.last == "x=y", "CRLF lines, and '=' in the reason");
        const Pending e = ParsePending("");
        Check(e.attempts == 0 && Due(e, 0), "an empty marker (SEND pressed, nothing else yet) is due");
        Check(ParsePending("attempts=-4\nnext_utc=-9\n").attempts == 0, "nonsense is not negative");
        std::string longWhy(1000, 'a');
        Check(AfterFailure(Pending{}, 0, longWhy).last.size() == 300, "a long reason is cut to 300 characters");
    }

    printf("\n3. the button\n");
    Check(std::wstring(WaitingLabel(0)) == L"REPORT" && std::wstring(WaitingLabel(2)) == L"UNSENT",
          "REPORT, or UNSENT while any wait");
    Check(std::wstring(WaitingLabel(2)).size() <= 6, "fits the 64 px rail like HW OFF");

    printf("\n%s (%d failure(s))\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
