---
type: pitfall
title: "Excluded nodes (#1401): excludeNodes in CONFIG.<machine>; sbatch takes only the last --exclude, and the check exists twice"
area: codereg
paths: [include/tdat/ExcludeNodes.H, scripts/gensub, src/apps/launch/ecce-exclude-nodes.C, src/apps/machregister/WxMachineRegister.C, src/apps/launcher/LaunchPanel.C, src/comm/commxt/Launch.C, tests/queues/exclude_nodes_test.py]
issues: [1401]
---
- One CONFIG key, `excludeNodes`, for the whole machine, layered like the
  others (site, then user; `key: -` clears). It is not in the `.Q` file, so
  processmachine keeps it untouched.
- `sbatch` keeps only the last `--exclude`. gensub's `excludeLine` therefore
  joins the machine's list to the one in the header block or the queue's
  request lines; a second line of its own would silently cancel theirs. A
  header that excludes by node file (`--exclude=/path`) cannot be joined: it is
  kept, and a comment in the script says the machine's list was not used.
- The list goes into a job script, so it is checked in gensub (`hostList`), the
  last place before the script, and in C++ (`ExcludeNodes::parse`) for the form,
  the command and the launch warning. Change both; the test runs both on the
  same lists. A refused value is never quoted in the script.
- One name Slurm does not know refuses the whole job ("Invalid node name
  specified", 24.11), and the message names neither the node nor the option;
  `ExcludeNodes::refusal` adds the list to the failed launch.
- In the configuration file since revision 4 (`SharedConfiguration.H`).
