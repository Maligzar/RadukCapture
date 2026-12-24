#pragma once
// ============================================================
// StorageView.h - 2026-12-23: the storage picture on the OUTPUT tab
//
// The owner, pointing at the empty space under NOTES: "we need a
// graphical view in this open space here of the storage that is
// available." What gui/ControlPanel draws there, worked out here so it
// is tested on the bench:
//
//   the capture drive (where the output folder is), its used space and
//   what is free, as a bar, with the CAPTURE card's plan (frames or
//   seconds, times RUNS) laid on the free part: green when it fits,
//   amber when it leaves under 100 GB, red when it does not fit;
//   how long the camera's stream as it is now can record into what is
//   free; then every other fixed drive, smaller.
//
// Sizes are decimal (1 GB = 1e9 bytes), as Windows Explorer's "free of"
// is not; the deck's disk tank uses the same units.
// ============================================================

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core::storage {

struct Drive {
    char letter = 0;
    unsigned long long totalBytes = 0, freeBytes = 0;
};

struct Inputs {
    std::vector<Drive> drives;       // fixed drives, as the status window scans them
    char captureDrive = 0;           // the output folder's drive letter, 0 if none
    double fps = 0.0;                // the camera's frame rate now
    double frameBytes = 0.0;         // one frame as recorded
    bool byFrames = true;            // CAPTURE's limit: frames, or seconds
    unsigned long long limitFrames = 0;
    double limitSec = 0.0;
    int runs = 1;
    bool recording = false;
};

// 0 fine, 1 caution, 2 bad.
enum class Tone { Good = 0, Caution = 1, Bad = 2, Dim = 3 };

struct Row {
    char letter = 0;
    double usedFrac = 0.0;
    std::string freeText;            // "413 GB free"
    std::string totalText;           // "of 1.00 TB"
    double totalBytes = 0.0;         // for the bar's 100 GB and 20 GB ticks
    Tone tone = Tone::Good;
};

struct Picture {
    bool haveCapture = false;
    std::string noCapture;           // why there is no capture drive to show
    Row cap;                         // the capture drive
    double planFrac = 0.0;           // the plan's share of the whole drive
    bool planFits = true;
    bool havePlan = false;
    std::string rateText;            // "at 18 MB/s: 6 h 12 min of recording"
    std::string planText;            // "10 runs of 60 s: about 11 GB, fits; 402 GB left"
    Tone planTone = Tone::Good;
    std::vector<Row> others;
    bool operator==(const Picture& o) const {
        auto rowEq = [](const Row& a, const Row& b) {
            return a.letter == b.letter && std::lround(a.usedFrac * 1000) == std::lround(b.usedFrac * 1000) &&
                   a.freeText == b.freeText && a.totalText == b.totalText && a.tone == b.tone;
        };
        if (haveCapture != o.haveCapture || noCapture != o.noCapture || !rowEq(cap, o.cap) ||
            std::lround(planFrac * 1000) != std::lround(o.planFrac * 1000) || planFits != o.planFits ||
            havePlan != o.havePlan || rateText != o.rateText || planText != o.planText ||
            planTone != o.planTone || others.size() != o.others.size())
            return false;
        for (size_t i = 0; i < others.size(); ++i) if (!rowEq(others[i], o.others[i])) return false;
        return true;
    }
};

// The deck's thresholds: under 20 GB free is bad, under 100 GB caution.
inline constexpr double kBadFreeBytes = 20e9;
inline constexpr double kCautionFreeBytes = 100e9;

inline std::string Size(double bytes) {
    char b[32];
    if (bytes >= 1e12)       snprintf(b, sizeof(b), "%.2f TB", bytes / 1e12);
    else if (bytes >= 100e9) snprintf(b, sizeof(b), "%.0f GB", bytes / 1e9);
    else if (bytes >= 10e9)  snprintf(b, sizeof(b), "%.1f GB", bytes / 1e9);
    else if (bytes >= 1e9)   snprintf(b, sizeof(b), "%.2f GB", bytes / 1e9);
    else                     snprintf(b, sizeof(b), "%.0f MB", bytes / 1e6);
    return b;
}

inline std::string Duration(double sec) {
    char b[32];
    if (!(sec > 0)) return "no time";
    if (sec >= 99.5 * 3600) snprintf(b, sizeof(b), "%.0f h", sec / 3600.0);
    else if (sec >= 3600) {
        const long long m = (long long)(sec / 60.0);
        snprintf(b, sizeof(b), "%lld h %02lld min", m / 60, m % 60);
    } else if (sec >= 60) snprintf(b, sizeof(b), "%.0f min", std::floor(sec / 60.0));
    else snprintf(b, sizeof(b), "%.0f s", sec);
    return b;
}

inline Tone FreeTone(double freeBytes) {
    return freeBytes < kBadFreeBytes ? Tone::Bad : freeBytes < kCautionFreeBytes ? Tone::Caution : Tone::Good;
}

inline Row MakeRow(const Drive& d) {
    Row r;
    r.letter = d.letter;
    r.usedFrac = d.totalBytes ? 1.0 - (double)d.freeBytes / (double)d.totalBytes : 0.0;
    r.freeText = Size((double)d.freeBytes) + " free";
    r.totalText = "of " + Size((double)d.totalBytes);
    r.totalBytes = (double)d.totalBytes;
    r.tone = FreeTone((double)d.freeBytes);
    return r;
}

inline Picture Build(const Inputs& in) {
    Picture p;
    const Drive* cap = nullptr;
    for (const auto& d : in.drives) if (in.captureDrive && d.letter == in.captureDrive) cap = &d;
    for (const auto& d : in.drives) if (&d != cap) p.others.push_back(MakeRow(d));
    if (!cap) {
        p.noCapture = in.captureDrive
            ? std::string("The output folder's drive ") + in.captureDrive + ": is not a fixed drive the app can read"
            : "The output folder has no drive letter";
        return p;
    }
    p.haveCapture = true;
    p.cap = MakeRow(*cap);
    const double freeB = (double)cap->freeBytes, total = (double)cap->totalBytes;

    const double rate = in.fps > 0 && in.frameBytes > 0 ? in.fps * in.frameBytes : 0.0;   // bytes/s
    char b[200];
    if (rate > 0) {
        snprintf(b, sizeof(b), "at %s/s now (%.0f fps): %s of recording", Size(rate).c_str(), in.fps,
                 Duration(freeB / rate).c_str());
        p.rateText = b;
    } else {
        p.rateText = "no stream from the camera: recording time not known";
    }

    // The CAPTURE card's plan.
    const int runs = in.runs > 0 ? in.runs : 1;
    double perRun = 0.0;
    std::string what;
    if (in.byFrames && in.limitFrames > 0 && in.frameBytes > 0) {
        perRun = (double)in.limitFrames * in.frameBytes;
        snprintf(b, sizeof(b), "%llu frames", in.limitFrames);
        what = b;
    } else if (!in.byFrames && in.limitSec > 0 && rate > 0) {
        perRun = in.limitSec * rate;
        snprintf(b, sizeof(b), "%.0f s", in.limitSec);
        what = b;
    }
    if (perRun > 0) {
        p.havePlan = true;
        const double planB = perRun * runs;
        p.planFrac = total > 0 ? planB / total : 0.0;
        p.planFits = planB <= freeB;
        const std::string head = runs > 1 ? std::to_string(runs) + " runs of " + what : "a run of " + what;
        if (p.planFits) {
            const double left = freeB - planB;
            snprintf(b, sizeof(b), "%s: about %s, fits; %s left after", head.c_str(), Size(planB).c_str(), Size(left).c_str());
            p.planTone = FreeTone(left);
        } else {
            const int fit = (int)std::floor(freeB / perRun);
            snprintf(b, sizeof(b), "%s: about %s, does not fit: room for %d of %d", head.c_str(), Size(planB).c_str(),
                     fit, runs);
            p.planTone = Tone::Bad;
        }
        p.planText = b;
    } else {
        p.planText = in.byFrames ? "no frame limit set: a run records until you stop it"
                                 : "no time limit set: a run records until you stop it";
        p.planTone = Tone::Dim;
    }
    return p;
}

} // namespace raduk::core::storage
