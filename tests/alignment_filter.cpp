// ============================================================
//  Phase 199.2: the hand control's "aligned" answer (core/AlignmentFilter.h)
//
//    1. Only the protocol's two bytes are an answer: 0 or 1, then '#'.
//       A stray '#', a byte out of step or a longer reply is no answer.
//    2. A gain is believed at once.
//    3. A loss needs three valid "not aligned" answers in a row: one or
//       two misreads, or misreads broken by an "aligned", change nothing.
//    4. No answer never counts toward a loss.
//    5. The night of 2026-12-17, replayed: a misread every few polls while
//       jogging no longer unaligns the mount.
//    6. Phase 199.3: the read at connect. No answer is unknown, not "not
//       aligned"; "not aligned" needs two answers and none saying aligned;
//       unknown leaves the poll to take its first answer as it is.
//    7. The connect of 2026-12-05 20:23, replayed: an aligned hand control
//       whose first reply is lost is read as aligned on the next try.
// ============================================================

#include "core/AlignmentFilter.h"

#include <cstdio>
#include <string>

using raduk::core::AlignmentFilter;
using raduk::core::ParseAlignedReply;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
    printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) g_fail++;
}

int main() {
    printf("-- the reply --\n");
    {
        bool a = false;
        const char yes[2] = {1, '#'}, no[2] = {0, '#'};
        Check(ParseAlignedReply(yes, 2, a) && a, "1 # : aligned");
        Check(ParseAlignedReply(no, 2, a) && !a, "0 # : not aligned");
        const char hash[1] = {'#'};
        Check(!ParseAlignedReply(hash, 1, a), "a lone # (a late ack): no answer");
        const char mode[2] = {2, '#'};
        Check(!ParseAlignedReply(mode, 2, a), "2 # (a tracking-mode reply out of step): no answer");
        const char tail[2] = {'A', '#'};
        Check(!ParseAlignedReply(tail, 2, a), "the end of a position reply: no answer");
        const char noterm[2] = {1, 0};
        Check(!ParseAlignedReply(noterm, 2, a), "no #: no answer");
        Check(!ParseAlignedReply(nullptr, 2, a), "nothing: no answer");
    }

    printf("-- gain and loss --\n");
    {
        AlignmentFilter f;
        f.Reset(false);
        Check(f.Update(true, true) == AlignmentFilter::Change::Gained && f.Aligned(), "a gain is believed at once");
        Check(f.Update(true, false) == AlignmentFilter::Change::None && f.Aligned(), "one 'not aligned': still aligned");
        Check(f.Update(true, false) == AlignmentFilter::Change::None && f.Aligned(), "two: still aligned");
        Check(f.Update(true, true) == AlignmentFilter::Change::None && f.PendingLossVotes() == 0,
              "an 'aligned' between clears the count");
        f.Update(true, false); f.Update(false, false); f.Update(true, false);
        Check(f.Aligned(), "no answer in between does not count: two votes, still aligned");
        Check(f.Update(true, false) == AlignmentFilter::Change::Lost && !f.Aligned(), "the third in a row: lost");
        Check(f.Update(true, false) == AlignmentFilter::Change::None, "and lost is said once");
        Check(f.Update(true, true) == AlignmentFilter::Change::Gained, "re-aligned on the hand control: gained");
    }

    printf("-- first answer --\n");
    {
        AlignmentFilter f;
        Check(f.Update(true, true) == AlignmentFilter::Change::Gained && f.Aligned(),
              "aligned before the app started: aligned from the first answer");
        AlignmentFilter g;
        Check(g.Update(false, false) == AlignmentFilter::Change::None && !g.Aligned(), "no answer yet: not aligned");
    }

    printf("-- 2026-12-17 replayed --\n");
    {
        AlignmentFilter f;
        f.Reset(true);
        int lost = 0, gained = 0;
        // 600 polls; every 7th a misread "not aligned", every 11th no answer.
        for (int i = 1; i <= 600; ++i) {
            const bool answered = i % 11 != 0;
            const bool aligned = i % 7 != 0;
            auto c = f.Update(answered, aligned);
            if (c == AlignmentFilter::Change::Lost) lost++;
            if (c == AlignmentFilter::Change::Gained) gained++;
        }
        Check(lost == 0 && gained == 0 && f.Aligned(), "a misread every few polls: never unaligned, never re-aligned");
    }

    printf("-- the read at connect (phase 199.3) --\n");
    {
        using raduk::core::ConnectAlignment;
        using raduk::core::DecideConnectAlignment;
        using raduk::core::ConnectAlignmentSettled;
        using raduk::core::kConnectReads;
        Check(DecideConnectAlignment(0, 0) == ConnectAlignment::Unknown, "no answer is unknown, not 'not aligned'");
        Check(DecideConnectAlignment(0, 1) == ConnectAlignment::Unknown, "one 'not aligned' is not enough to push the site");
        Check(DecideConnectAlignment(0, 2) == ConnectAlignment::NotAligned, "two 'not aligned' and none aligned: not aligned");
        Check(DecideConnectAlignment(1, 0) == ConnectAlignment::Aligned, "one 'aligned' is believed at once");
        Check(DecideConnectAlignment(1, 2) == ConnectAlignment::Aligned, "any 'aligned' wins: the site is never pushed then");
        Check(!ConnectAlignmentSettled(0, 0) && !ConnectAlignmentSettled(0, 1), "unsettled: ask again");
        Check(ConnectAlignmentSettled(1, 0) && ConnectAlignmentSettled(0, 2), "settled: stop asking");

        // The read loop as the driver runs it, over scripted replies:
        // 'a' aligned, 'n' not aligned, '-' no answer.
        auto run = [&](const char* replies) {
            int yes = 0, no = 0, tries = 0;
            for (; tries < kConnectReads && !ConnectAlignmentSettled(yes, no); ++tries) {
                const char r = replies[tries];
                if (r == 'a') yes++;
                else if (r == 'n') no++;
            }
            return DecideConnectAlignment(yes, no);
        };
        Check(run("-a--") == ConnectAlignment::Aligned, "2026-12-05 20:23 replayed: first reply lost, aligned on the second");
        Check(run("---a") == ConnectAlignment::Aligned, "three lost, aligned on the fourth and last try");
        Check(run("----") == ConnectAlignment::Unknown, "four lost: unknown, the site left alone");
        Check(run("n---") == ConnectAlignment::Unknown, "one 'not aligned' among lost replies: unknown");
        Check(run("n-n-") == ConnectAlignment::NotAligned, "two 'not aligned': the site and clock are pushed");
        Check(run("na--") == ConnectAlignment::Aligned, "'not aligned' then 'aligned': aligned (Quick Align just ended)");

        AlignmentFilter f;
        f.ResetUnknown();
        Check(!f.Known() && !f.Aligned(), "unknown at connect: not known, not aligned");
        Check(f.Update(false, false) == AlignmentFilter::Change::None && !f.Known(), "a poll with no answer leaves it unknown");
        Check(f.Update(true, true) == AlignmentFilter::Change::Gained && f.Known() && f.Aligned(),
              "the poll's first answer is taken as it is");
        AlignmentFilter g;
        g.ResetUnknown();
        Check(g.Update(true, false) == AlignmentFilter::Change::None && g.Known() && !g.Aligned(),
              "or as not aligned, quietly (nothing to lose)");
    }

    printf("\n%s: %d failure(s)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail ? 1 : 0;
}
