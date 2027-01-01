//  Memory limits are entered/labeled in GB in the GUI (Andy, 2026-09-07),
//  but every wire/stored value (Queue::memLimit(), MachinePreferences'
//  memoryLimit, TaskJob::maxmemory) is MB -- convert at the widget, never
//  change what gets stored or sent. 1 GB = 1000 MB, the same decimal
//  factor ai.orca uses for %maxcore (see GUIValues.C). Kept as its own
//  copy in src/apps/machregister too rather than shared, to stay within
//  each app's own directory.
#ifndef MEMORYUNITS_H
#define MEMORYUNITS_H

namespace MemoryUnits
{
    const unsigned int MB_PER_GB = 1000;

    //  A spin control is integer GB. Round to the nearest GB, but never
    //  round a real nonzero limit down to 0 ("no limit").
    inline unsigned int mbToGB(unsigned int mb)
    {
        if (mb == 0)
            return 0;

        unsigned int gb = (mb + MB_PER_GB / 2) / MB_PER_GB;
        return (gb == 0) ? 1 : gb;
    }

    inline unsigned int gbToMB(unsigned int gb)
    {
        return gb * MB_PER_GB;
    }

    //  The largest whole GB within a queue's MB limit: rounded down, so the
    //  request (GB x 1000 MB) never exceeds the node and the scheduler
    //  refuses it. A limit under 1 GB leaves only 0 (no amount asked).
    inline unsigned int maxGB(unsigned int limitMB)
    {
        return limitMB / MB_PER_GB;
    }
}

#endif
