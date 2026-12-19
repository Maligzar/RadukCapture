#pragma once
// ============================================================
// AlignmentFilter.h -- phase 199.2: the hand control's "aligned" answer,
// read so that one bad reply cannot unalign the app
//
// The owner, after the sky night of 2026-12-17: "Quick Align and
// Alignment is not being properly detected. The application would not
// retain the home point." That night's log has HOME announcing, again and
// again, that the mount "became aligned" while it was being jogged, and
// once dropping home because "the mount lost its alignment", on a mount
// that stayed aligned all night. Each of those is the cached answer to
// NexStar 'J' going false for a poll and back: the reply was taken as
// "not aligned" whenever its first byte was anything but 1, so a reply
// out of step on a busy link (57 garbled position replies that night)
// read as a lost alignment, and every feature that asks (HOME, the GoTo
// panel, readiness, park) saw the mount unalign and realign.
//
// So: a 'J' reply counts only when it is exactly the two bytes the
// protocol gives (0 or 1, then '#'); anything else is no answer. A gain
// is believed at once (Quick Align just finished). A loss is believed
// after kLossVotes valid "not aligned" answers in a row, a few seconds of
// polls: a real loss (a power cycle, a new alignment begun on the hand
// control) persists; a misread does not. Every change is logged by the
// caller, which the night of 2026-12-17 never had.
//
// Pure: tests/alignment_filter.cpp.
// ============================================================

namespace raduk::core {

// The reply to 'J': true and aligned set when it is well formed.
inline bool ParseAlignedReply(const char* r, int len, bool& aligned) {
    if (!r || len != 2 || r[1] != '#') return false;
    if (r[0] != 0 && r[0] != 1) return false;
    aligned = r[0] == 1;
    return true;
}

class AlignmentFilter {
public:
    // UNVERIFIED(item 134): three answers in a row tell a real loss from a misread on this rig
    static constexpr int kLossVotes = 3;
    enum class Change { None, Gained, Lost };

    // The first answer after connecting: taken as it is.
    void Reset(bool aligned) { m_aligned = aligned; m_falseRun = 0; m_known = true; }
    // Each poll's answer. answered false (no reply, or not well formed)
    // changes nothing and does not count toward a loss.
    Change Update(bool answered, bool aligned) {
        if (!answered) return Change::None;
        if (!m_known) { Reset(aligned); return aligned ? Change::Gained : Change::None; }
        if (aligned) {
            m_falseRun = 0;
            if (!m_aligned) { m_aligned = true; return Change::Gained; }
            return Change::None;
        }
        if (!m_aligned) return Change::None;
        if (++m_falseRun < kLossVotes) return Change::None;
        m_aligned = false;
        m_falseRun = 0;
        return Change::Lost;
    }
    bool Aligned() const { return m_aligned; }
    int  PendingLossVotes() const { return m_falseRun; }

private:
    bool m_known = false;
    bool m_aligned = false;
    int  m_falseRun = 0;
};

} // namespace raduk::core
