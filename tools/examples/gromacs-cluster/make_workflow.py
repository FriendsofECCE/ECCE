#!/usr/bin/env python3
"""Commands (Organizer test hook) for the example workflow of #1193: water,
equilibration -> production -> cluster -> xTB single point.

    tools/examples/gromacs-cluster/make_workflow.py PROJECT_URL > commands
    ECCE_TEST_ORGANIZER=commands ecce-organizer

The system is tests/e2e/fixtures/gromacs (216 waters, 648 atoms).  The three
GROMACS and xTB runs are then launched from the workflow view (Launch Ready
Steps) on a host with gmx and xtb; each takes seconds.  The cluster is the
whole molecules with an atom within 4 A of the first oxygen, from the last
frame of the production.  After the runs: tools/examples/preparse.py workflows.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FIX = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(HERE))),
                   "tests", "e2e", "fixtures", "gromacs")


def main():
    proj = sys.argv[1]
    wf = proj + "/Workflow"
    for line in (
        "new %s workflow" % proj,
        "gmxrun %s %s/eq.mdp %s/conf.gro %s/topol.top" % (proj, HERE, FIX, FIX),
        "workflowcopy %s %s/gromacs gmx-eq" % (wf, proj),
        "workflowstep %s gromacs_md_run gmx-prod %s/gmx-eq" % (wf, wf),
        "workflowstep %s xtb_es xtb-cluster %s/gmx-prod cluster=1,4" % (wf, wf),
    ):
        print(line)
    print("# gmx-prod: attach %s/prod.mdp in its Inputs tab before launching" % HERE)


main()
