// ============================================================
//  Phase 203.6: the SER delete screen (app/SerDeleteView.h)
//
//  The owner's request (2026-12-13): delete SERs only when their data is
//  kept, and only on his confirmation.
//    1. Before a read: only REFRESH. A database that cannot be read says
//       so and deletes nothing.
//    2. The list: cleared SERs by drive, with where a delete goes; held
//       SERs counted by reason in the tool's words.
//    3. DELETE... shows a confirmation naming exactly the SERs it deletes;
//       CANCEL deletes nothing; CONFIRM deletes only those, to the
//       Recycle Bin, and records each.
//    4. A drive with no Recycle Bin is never in that delete; it has its own
//       button and a confirmation that says "for good".
//    5. A SER held between the list and the delete is not deleted, and
//       the result says why.
// ============================================================

#include "app/SerDeleteView.h"

#include <cstdio>
#include <map>
#include <string>

using namespace raduk::app;
namespace tel = raduk::core::telemetry;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

struct World {
    std::map<std::string, tel::FileFacts> disk;
    std::vector<tel::SerHold> db;                 // what the database says
    std::vector<std::pair<std::string, bool>> removed;
    std::vector<tel::Record> posted;
    bool dbUp = true;

    tel::FileFacts On(long long size) { tel::FileFacts f; f.exists = f.statOk = true; f.sizeBytes = size; f.mtimeUtcMs = 1; return f; }
    void Add(const std::string& run, const std::string& path, long long size, bool cleared = true) {
        tel::SerHold h;
        h.runFile = run; h.path = path; h.sizeBytes = size; h.mtimeUtcMs = 1; h.sha256 = cleared ? "ab" : "";
        h.complete = true; h.frames = 6; h.scored = 6; h.clipPath = path + ".clip"; h.stackLinked = true;
        h.tags["scanned"] = "";
        db.push_back(h);
        disk[path] = On(size);
        disk[h.clipPath] = On(1);
    }
    SerDeleteController::Io Io() {
        SerDeleteController::Io io;
        io.open = [this](tel::Query& q, std::string& why) {
            if (!dbUp) { why = "telemetry.db is locked"; return false; }
            q = [this](const std::string& sql, tel::Rows& out) {
                out.clear();
                auto has = [&](const char* s) { return sql.find(s) != std::string::npos; };
                for (const auto& x : db) {
                    if (has("SELECT run_file, path, size_bytes")) out.push_back({x.runFile, x.path, std::to_string(x.sizeBytes),
                        std::to_string(x.mtimeUtcMs), x.sha256, x.complete ? "1" : "0", std::to_string(x.frames)});
                    else if (has("FROM frame ")) out.push_back({x.runFile, std::to_string(x.scored)});
                    else if (has("FROM sample")) out.push_back({x.runFile, x.clipPath});
                    else if (has("FROM stack")) { if (x.stackLinked) out.push_back({x.runFile}); }
                    else if (has("FROM run_tag")) for (auto& t : x.tags) out.push_back({x.runFile, t.first, t.second});
                }
                return true;
            };
            return true;
        };
        io.machine = "STARMACHINE";
        io.probe = [this](const std::string& p) { auto it = disk.find(p); return it == disk.end() ? tel::FileFacts{} : it->second; };
        io.bin = [](const std::string& p) { return p.rfind("F:", 0) == 0 ? tel::Bin::Off : tel::Bin::On; };
        io.remove = [this](const std::string& p, bool toBin, std::string&) { removed.emplace_back(p, toBin); disk.erase(p); return true; };
        io.emit = [this](const tel::Record& r) { posted.push_back(r); };
        io.now = [] { return 1765600000000LL; };
        return io;
    }
};

static bool On(const LinesView& v, const char* id) { const auto* b = v.Button(id); return b && b->enabled; }

int main() {
    printf("ser_delete_view (phase 203.6)\n");

    // 1 ─ before a read, and a database that cannot be read
    {
        World w;
        w.dbUp = false;
        SerDeleteController c(w.Io());
        LinesView v = c.View();
        Check(On(v, "REFRESH") && !v.Button("DELETE") && !v.Button("CONFIRM"), "before a read: only REFRESH");
        c.Press("REFRESH"); c.Join();
        v = c.View();
        Check(v.headline.find("could not read") != std::string::npos && v.Has("locked") && v.Has("Nothing was deleted") &&
              !v.Button("DELETE"), "a database that cannot be read: said, nothing to delete");
    }

    // 2-4 ─ the list, the confirmation, cancel, the delete
    {
        World w;
        w.Add("a.ser", "E:\\caps\\a.ser", 4000000000LL);
        w.Add("b.ser", "E:\\caps\\b.ser", 2000000000LL);
        w.Add("c.ser", "E:\\caps\\c.ser", 1000000000LL, false);     // no hash: held
        w.Add("d.ser", "F:\\stick\\d.ser", 500000000LL);            // no Recycle Bin
        SerDeleteController c(w.Io());
        c.Press("REFRESH"); c.Join();
        LinesView v = c.View();
        Check(v.headline == "Safe to delete: 3 SERs, 6.5 GB", "the list: 3 cleared, 6.5 GB", v.headline);
        Check(v.Has("E:\\  2 SERs, 6.0 GB, to the Recycle Bin") && v.Has("F:\\  1 SER, 0.5 GB, no Recycle Bin"),
              "cleared SERs by drive, with where a delete goes");
        Check(v.Has("Held back: 1 SER, 1.0 GB") && v.Has("1  no sha256 yet: run the import without --no-hash"),
              "held SERs counted by reason, in the tool's words");
        Check(On(v, "DELETE") && v.Button("DELETE")->label == "DELETE 2 (6.0 GB)..." && On(v, "PERMANENT") &&
              !v.Button("CONFIRM"), "DELETE names the Recycle Bin SERs; the no-bin drive has its own button; no CONFIRM yet");
        Check(!c.Press("CONFIRM") && w.removed.empty(), "CONFIRM does nothing from the list");

        c.Press("DELETE");
        v = c.View();
        Check(v.headline == "Delete 2 SERs, 6.0 GB?" && v.Has("Recycle Bin") && v.Has("E:\\caps\\a.ser") &&
              v.Has("E:\\caps\\b.ser") && !v.Has("d.ser") && !v.Has("c.ser") && On(v, "CONFIRM") && On(v, "CANCEL"),
              "the confirmation names exactly the 2 SERs it deletes");
        c.Press("CANCEL");
        Check(w.removed.empty() && c.View().headline.rfind("Safe to delete", 0) == 0, "CANCEL deletes nothing and goes back");

        c.Press("DELETE");
        c.Press("CONFIRM"); c.Join();
        v = c.View();
        Check(w.removed.size() == 2 && w.removed[0].second && w.removed[1].second && w.posted.size() == 2,
              "CONFIRM deletes those 2, to the Recycle Bin, and records each");
        Check(v.headline == "Deleted 2 SERs, 6.0 GB, to the Recycle Bin" && On(v, "PERMANENT") && !On(v, "DELETE"),
              "the result stays on screen over the fresh list", v.headline);

        c.Press("PERMANENT");
        v = c.View();
        Check(v.headline == "Delete for good 1 SER, 0.5 GB?" && v.Has("no undo") && v.Has("F:\\stick\\d.ser") &&
              v.Button("CONFIRM")->label == "YES, DELETE FOR GOOD", "the no-bin drive's confirmation says for good");
        c.Press("CONFIRM"); c.Join();
        Check(w.removed.size() == 3 && !w.removed[2].second && c.View().headline.find("for good") != std::string::npos,
              "confirmed: deleted for good, and said so");
        Check(w.disk.count("E:\\caps\\c.ser") == 1, "the held SER is still there");
    }

    // 5 ─ held between the list and the delete
    {
        World w;
        w.Add("a.ser", "E:\\a.ser", 1000000000LL);
        w.Add("b.ser", "E:\\b.ser", 1000000000LL);
        SerDeleteController c(w.Io());
        c.Press("REFRESH"); c.Join();
        c.Press("DELETE");
        w.db[1].tags["golden_candidate"] = "flash at 00:12";    // found after the list was drawn
        c.Press("CONFIRM"); c.Join();
        const LinesView v = c.View();
        Check(w.removed.size() == 1 && w.removed[0].first == "E:\\a.ser", "only the SER still cleared is deleted");
        Check(v.headline == "Deleted 1 SER, 1.0 GB, to the Recycle Bin" && v.Has("1 held at the last moment") &&
              v.Has("b.ser: golden candidate, waiting for your word: flash at 00:12"), "the result says which was held and why");
    }

    printf("%s (%d failure%s)\n", g_fail ? "FAILED" : "ALL PASSED", g_fail, g_fail == 1 ? "" : "s");
    return g_fail ? 1 : 0;
}
