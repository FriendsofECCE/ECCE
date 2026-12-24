//  Driver for include/dsm/LaunchInfoRows.H (#648): two columns in the agreed
//  order, empty values make no row, Job ID only for a queued job.
#include <cstdio>
#include <string>
#include "../../include/dsm/LaunchInfoRows.H"

using namespace LaunchInfoRows;

static int failures = 0;

static void check(bool ok, const char *what)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failures++;
}

static std::string labels(const std::vector<Row>& v)
{
    std::string s;
    for (size_t i = 0; i < v.size(); i++)
        s += v[i].label + (i + 1 < v.size() ? " " : "");
    return s;
}

int main()
{
    {
        Input w;
        w.queue = "normal";
        w.queueWait = "waiting: other jobs have priority";
        Columns cw = build(w);
        check(labels(cw.left) == "Queue:" && labels(cw.full) == "Queue state:",
              "queue wait is a full-width row under both columns (#657)");
        w.queueWait = "";
        check(labels(build(w).left) == "Queue:" && build(w).full.empty(),
              "no queue wait: no row");
        w.notReady = notReadyText("C6H4Nub2");
        check(labels(build(w).full) == "Not ready:" &&
                  w.notReady.find("Add H") != std::string::npos,
              "open bonds: a row that says how to close them (#1513)");
        check(notReadyText("C6H6").find("open bonds") == std::string::npos &&
                  notReadyText("").find("no structure") == 0,
              "other reasons are not called open bonds");
    }
    Input in;
    in.machine = "kebnekaise";
    in.processors = 28;
    in.queue = "batch";
    in.jobId = "12345";
    in.startDate = "2026-10-28";
    in.completionDate = "2026-10-29";
    in.allocation = "hpc2n2026-001";
    Columns c = build(in);
    check(labels(c.left) == "Machine: Processors: Queue: Job ID:", "left column order");
    check(labels(c.right) == "Start Date: Comp. Date: Allocation:", "right column order, no Left row");
    check(c.left[3].value == "12345", "job id value");

    in.allocation = "";
    c = build(in);
    check(labels(c.right) == "Start Date: Comp. Date:", "no allocation: no Allocation row");
    in.allocation = "hpc2n2026-001";

    in.completionDate = "";
    in.allocation = "";
    c = build(in);
    check(labels(c.right) == "Start Date:", "empty Comp. Date and Allocation make no rows");

    in.queue = "";
    c = build(in);
    check(labels(c.left) == "Machine: Processors:", "no queue: no Queue, no Job ID (pid)");
    check(!showJobId("", "batch"), "queued job without an id shows none");

    in.processors = 0;
    in.machine = "";
    c = build(in);
    check(c.left.empty(), "unknown processors and machine make no rows");

    // Cost: cores x hours, thousands grouped, "so far" while running.
    check(coreHoursText(128, 0 + 1000, 1000 + 9 * 3600, false) == "1 152 core-h",
          "128 cores for 9 h is 1 152 core-h");
    check(coreHoursText(4, 1000, 1000 + 1800, true) == "2.0 core-h so far",
          "a running job's cost says so far");
    check(coreHoursText(0, 1000, 2000, false).empty() &&
          coreHoursText(4, 0, 2000, false).empty() &&
          coreHoursText(4, 3000, 2000, false).empty(),
          "no cores, no start, or an end before the start: no cost");
    // Booked: cores x requested wall time (#627); unknown wall time or cores: none.
    check(bookedText(28, maxWallSeconds("1 0:00")) == "672 core-h",
          "28 cores booked for 24 h is 672 core-h");
    check(bookedText(4, maxWallSeconds("0 0:30")) == "2.0 core-h",
          "4 cores booked for 30 min is 2.0 core-h");
    check(bookedText(4, 0).empty() && bookedText(0, 3600).empty(),
          "no wall time or no cores: nothing booked is shown");
    check(bookedCoreHours(4, 0) < 0 && bookedCoreHours(2, 7200) == 4.0,
          "booked core-hours as a number");
    in.booked = "672 core-h";
    c = build(in);
    check(labels(c.right).find("Booked:") != std::string::npos,
          "Booked is in the right column");
    in.coreHours = "5.0 core-h";
    in.machine = "m";
    c = build(in);
    check(labels(c.right).find("Comp. Date: Used:") != std::string::npos ||
          labels(c.right).find("Used:") != std::string::npos,
          "Used is in the right column");

    {
        check(maxWallSeconds("0 4:00") == 4 * 3600 &&
              maxWallSeconds("1 2:30") == 26 * 3600 + 1800 &&
              maxWallSeconds("") == 0, "wall time parsed from D H:M");
        const long L = 4 * 3600;
        check(wallTimeText(L, WAITING, 0, 0) == "4 h requested", "queued: requested");
        check(wallTimeText(L, RUNNING, 1000, 1000 + 2 * 3600 + 40 * 60) ==
              "1 h 20 min left of 4 h", "running: left of the limit");
        check(wallTimeText(L, RUNNING, 1000, 1000 + L - 600) ==
              "10 min left of 4 h (nearly out)", "under 10 % left: nearly out");
        check(wallTimeText(L, RUNNING, 1000, 1000 + L + 5) ==
              "limit of 4 h reached", "past the limit");
        check(wallTimeText(L, ENDED, 1000, 1000 + 3 * 3600 + 12 * 60) ==
              "used 3 h 12 min of 4 h", "ended: used of the limit");
        check(wallTimeText(0, RUNNING, 1000, 2000).empty(), "no limit: no row");
        Input w;
        w.queue = "batch";
        w.queueWait = "waiting: no node free";
        w.coreHours = "317 core-h so far";
        w.wallTime = "1 h 20 min left of 4 h";
        w.allocation = "hpc2n2026-351";
        Columns cw = build(w);
        check(labels(cw.right) == "Used: Wall time: Allocation:" &&
              labels(cw.full) == "Queue state:",
              "wall time after Used; queue state stays a row of its own");
    }
    printf(failures ? "FAILED\n" : "all passed\n");
    return failures ? 1 : 0;
}
