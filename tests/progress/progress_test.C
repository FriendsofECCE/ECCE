// JobProgress (#284): the snapshot text the Organizer's Progress box reads,
// and the lines it makes of it.  No wx, no services.
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "util/JobProgress.H"

using namespace std;

static int failures = 0;

static void check(bool ok, const string& what)
{
  cout << (ok ? "ok    " : "FAIL  ") << what << endl;
  if (!ok) failures++;
}

static bool has(const vector<string>& v, const string& s)
{
  for (const string& x : v)
    if (x.find(s) != string::npos) return true;
  return false;
}

int main()
{
  const string running =
      "# seq=7 sent=1760000000.500 at=1760000001\n"
      "scf cycle=12 energy=-76.4089 dE=-3.10e-06/1e-10 grad=2.00e-04/1e-07\n"
      "scf~ dE=-1.2e-01,-3.4e-02,-3.10e-06\n"
      "opt step=4 energy=-76.4089 maxgrad=1.20e-03/3e-04 rmsgrad=5.00e-05/1e-04"
      " dE=-2.00e-06/5e-06\n"
      "opt~ energy=-76.40,-76.405,-76.408,-76.4089\n"
      "freq point=14/54 eta=120\n";

  JobProgress p;
  check(p.parse(running), "a snapshot parses");
  check(p.seq() == 7 && p.at() == 1760000001, "header: seq and the job store's stamp");
  check(p.stages().size() == 3, "three stages");
  const JobProgress::Stage *scf = p.stage("scf");
  check(scf && scf->history.size() == 3 && scf->historyKey == "dE",
        "the SCF history is read");
  check(scf && scf->field("cycle") == "12", "fields keep their text");

  double v, t;
  bool hasT;
  check(JobProgress::split("1.20e-03/3e-04", v, t, hasT) && hasT &&
        fabs(v - 1.2e-3) < 1e-12 && fabs(t - 3e-4) < 1e-12, "value/target split");
  check(JobProgress::split("12", v, t, hasT) && !hasT && v == 12, "a bare value");
  check(!JobProgress::split("yes", v, t, hasT), "not a number");

  vector<JobProgress::Block> blocks = p.running(40);
  check(blocks.size() == 3 && blocks[0].title == "SCF" &&
        blocks[1].title == "Optimisation" && blocks[2].title == "Frequencies",
        "SCF, optimisation, then frequencies");
  const JobProgress::Block& opt = blocks[1];
  int met = 0, unmet = 0;
  for (const auto& c : opt.criteria) (c.met ? met : unmet)++;
  check(opt.criteria.size() == 3 && met == 2 && unmet == 1,
        "criteria against targets: max force not met, RMS force and dE met");
  check(opt.plot.size() == 4 && !opt.plotLog, "an energy plot per step");
  const JobProgress::Block& freq = blocks[2];

  //  Vina (#1001): the bar of stars is the search's progress.
  {
    JobProgress vina;
    vina.parse("vina bar=*************************\n");
    const vector<JobProgress::Block> vb = vina.running(0);
    check(vb.size() == 1 && vb[0].title == "Vina" && vb[0].bar &&
          fabs(vb[0].fraction - 25.0 / 51) < 1e-9 && !vb[0].lines.empty() &&
          vb[0].lines[0].find("49 %") != string::npos,
          "vina: the bar's length is the fraction");
    JobProgress done;
    done.parse("vina stage=done best=-9.50\n");
    const vector<JobProgress::Block> db = done.running(0);
    check(db.size() == 1 && db[0].bar && db[0].fraction == 1.0 &&
          db[0].lines[0].find("best -9.50 kcal/mol") != string::npos,
          "vina: done shows the best score");
  }

  //  Forces with limits plot as two log curves with their limits.
  JobProgress forces;
  forces.parse("opt step=3 maxgrad=2.0e-03/3e-04 rmsgrad=5.0e-04/1e-04\n"
               "opt~ maxgrad=9e-03,5e-03,2e-03\nopt~ rmsgrad=4e-03,1.6e-03,5e-04\n");
  const JobProgress::Block fb = forces.running(0)[0];
  check(fb.plotLog && fb.curves.size() == 2 && fb.plotUnit == "Eh/bohr" &&
        fb.curves[0].label == "max" && fb.curves[1].label == "RMS" &&
        fb.curves[0].hasThreshold && fabs(fb.curves[0].threshold - log10(3e-4)) < 1e-9 &&
        fabs(fb.curves[1].values[2] - log10(5e-4)) < 1e-9,
        "optimisation: max and RMS force curves with their limits");
  check(fb.plot == fb.curves[0].values, "the first curve is the plot");
  check(freq.bar && fabs(freq.fraction - 14.0 / 54) < 1e-9, "the frequency bar");
  check(has(freq.lines, "point 14 of 54") && has(freq.lines, "about 80 s left"),
        "frequency point and the time left after 40 s: " +
        (freq.lines.empty() ? string() : freq.lines[0]));
  const JobProgress::Block& s = blocks[0];
  check(s.plotLog && s.plot.size() == 3 && fabs(s.plot[2] - log10(3.1e-6)) < 1e-9,
        "log |dE| per SCF cycle");
  check(s.curves.size() == 1 && s.curves[0].hasThreshold &&
        fabs(s.curves[0].threshold + 10) < 1e-9 && s.plotUnit == "Eh",
        "the SCF plot carries its limit and unit");

  const string done =
      "# seq=20 sent=1760000100.000\n"
      "opt step=6 converged=yes\n"
      "opt~ energy=-76.40,-76.4089,-76.40895\n"
      "freq point=54/54 done=yes real=3 imaginary=0 zpe=0.0213456 eta=0\n"
      "scf cycle=9 energy=-76.4 converged=yes\n";
  JobProgress f;
  f.parse(done);
  vector<string> sum = f.summary(true);
  check(sum.size() == 2 && has(sum, "Optimisation converged in 6 steps") &&
        has(sum, "\xe2\x88\x92" "76.408950 Eh"), "summary: optimisation and final energy in Eh");
  check(has(sum, "Frequencies: 3 modes, 0 imaginary") && has(sum, "ZPE 0.021346"),
        "summary: frequencies and ZPE");

  {
    const vector<double> frequencies = {-0.0, -0.01, -0.9, -50.0, 1200.0};
    JobProgress stored;
    stored.parse("freq done=yes real=1 imaginary=4 zpe=0.012\n");
    stored.setFrequencies(frequencies);
    check(has(stored.summary(true), "Frequencies: 2 modes, 1 imaginary"),
          "stored frequencies correct numerical-zero counts in old progress");
    check(has(stored.running(0, true)[0].lines, "2 modes, 1 imaginary"),
          "finished frequencies without kind or point show mode counts");
    check(has(stored.summary(true), "ZPE 0.012000"),
          "stored mode counts preserve other progress fields");
    JobProgress missing;
    missing.setFrequencies(frequencies);
    check(has(missing.summary(true), "Frequencies: 2 modes, 1 imaginary"),
          "stored frequencies supply missing frequency progress");
    JobProgress analytic;
    analytic.parse("freq kind=analytic done=yes\n");
    analytic.setFrequencies(frequencies);
    check(has(analytic.running(0, true)[0].lines, "2 modes, 1 imaginary"),
          "analytic frequency progress gains stored counts");
  }

  //  #722: the code's own converged line missed the snapshot, but the run is
  //  Complete and its last step meets every limit.
  JobProgress cm;
  cm.parse("# seq=822 sent=1793383130.561\n"
           "opt step=99 energy=-3910.3263062233 maxstep=0.0024287371/0.0030000000 "
           "rmsstep=0.0005668482/0.0015000000 maxgrad=0.0003239626/0.0004500000 "
           "rmsgrad=0.0000903064/0.0003000000\n");
  check(has(cm.summary(true), "Optimisation converged in 99 steps"),
        "summary: Complete, every limit met -> converged");
  check(has(cm.summary(false), "Optimisation stopped at step 99"),
        "summary: not Complete -> stopped, however close");
  JobProgress cn;
  cn.parse("# seq=1 sent=1793383130.561\n"
           "opt step=40 maxstep=0.0040/0.0030 maxgrad=0.0003/0.00045\n");
  check(has(cn.summary(true), "Optimisation stopped at step 40"),
        "summary: a limit not met -> stopped");

  //  Imaginary modes after a converged optimisation: wrong for a minimum
  //  unless 0, for a transition state unless 1.
  {
    JobProgress m = f, ts;
    m.setSearch(JobProgress::SEARCH_MINIMUM);
    JobProgress::Block mb;
    for (const auto& blk : m.running(0, true))
      if (blk.title == "Optimisation") mb = blk;
    check(mb.alert == "0 imaginary" && !mb.alertBad, "minimum with 0 imaginary is fine");
    JobProgress bad;
    bad.parse("opt step=6 converged=yes\nfreq done=yes real=20 imaginary=1\n");
    bad.setSearch(JobProgress::SEARCH_MINIMUM);
    check(bad.running(0, true)[0].alertBad, "minimum with 1 imaginary is marked");
    bad.setSearch(JobProgress::SEARCH_TS);
    check(!bad.running(0, true)[0].alertBad, "transition state with 1 imaginary is fine");
    m.setSearch(JobProgress::SEARCH_TS);
    check(m.running(0, true)[1].alertBad, "transition state with 0 imaginary is marked");
    bad.setSearch(JobProgress::SEARCH_UNKNOWN);
    check(!bad.running(0, true)[0].alertBad && !bad.running(0, true)[0].alert.empty(),
          "unknown search: count shown, not marked");
    check(JobProgress::searchOf("Transition State (Opt-TS)") == JobProgress::SEARCH_TS &&
          JobProgress::searchOf("GeoVib") == JobProgress::SEARCH_MINIMUM &&
          JobProgress::searchOf("Energy") == JobProgress::SEARCH_UNKNOWN,
          "run type to search");
  }

  // A code that gives no mode counts, and a value without a target.
  JobProgress g;
  g.parse("# seq=4\nfreq step=15 done=yes\nopt step=3 grad=0.141\n");
  check(has(g.summary(true), "Frequencies: done"), "summary: done without counts");
  vector<JobProgress::Block> gb = g.running(0);
  check(gb.size() == 2 && gb[0].criteria.empty() &&
        has(gb[0].lines, "gradient 1.4e-01"), "a value without a target is a line");

  {
    // A frequency run says whether it is analytic or numerical.
    JobProgress an, nu, ac;
    an.parse("# seq=1\nfreq kind=analytic point=3/9\n");
    nu.parse("# seq=1\nfreq kind=numerical point=4/12 eta=60\n");
    ac.parse("# seq=1\nfreq kind=analytic pass=4\n");
    vector<JobProgress::Block> ab = an.running(0), nb = nu.running(0),
                               cb = ac.running(0);
    check(ab.size() == 1 && has(ab[0].lines, "analytic Hessian, 3 of 9 perturbations"),
          "analytic Hessian with its perturbations");
    check(nb.size() == 1 && has(nb[0].lines, "numerical, point 4 of 12"),
          "numerical frequencies with their point");
    check(cb.size() == 1 && has(cb[0].lines, "analytic Hessian, CPHF iteration 4"),
          "analytic Hessian without a count");
    // ORCA's assembly names the last part it finished.
    JobProgress as;
    as.parse("# seq=1\nfreq kind=analytic point=117/117 phase=assemble "
             "last=COSX\n");
    vector<JobProgress::Block> sb = as.running(0);
    check(sb.size() == 1 && has(sb[0].lines, "assembling the Hessian, COSX done") &&
          !has(sb[0].lines, " s)"),
          "Hessian assembly names its last finished part");
  }

  JobProgress r;
  r.parse("# seq=5\nmd point=100/500 eta=30\n");
  vector<JobProgress::Block> rb = r.running(0);
  check(rb.size() == 1 && rb[0].title == "Molecular dynamics" && rb[0].bar &&
        has(rb[0].lines, "step 100 of 500"), "a step-counted run (GROMACS)");
  {
    JobProgress md;
    md.parse("# seq=1\nmd point=5/5\nopt converged=no\n");
    vector<string> ms = md.summary(true);
    check(ms.size() == 1 && ms[0].find("Optimisation") == string::npos,
          "an md run is not reported as an unconverged optimisation");
  }
  {
    // A relaxed scan: its point first, then the optimisation; the total is
    // shown only when known and not smaller than the point.
    JobProgress sc;
    sc.parse("# seq=7\nopt step=2 energy=-1.5\nopt~ energy=-1.1,-1.2,-1.3,-1.4,-1.5\n"
             "scan point=4/11\n");
    vector<JobProgress::Block> sb = sc.running(0);
    check(sb.size() == 2 && sb[1].title == "Scan" && has(sb[1].lines, "point 4 of 11") &&
          sb[0].plot.size() == 5, "a scan: the step plot, then point 4 of 11");
    sc.parse("# seq=8\nscan point=4/\nopt step=1\n");
    check(has(sc.running(0)[1].lines, "point 4") && !sc.running(0)[1].bar,
          "a scan without a known total");
    sc.parse("# seq=9\nscan point=12/11\nopt step=1\n");
    check(has(sc.running(0)[1].lines, "point 12") && !sc.running(0)[1].bar,
          "a total smaller than the point (several scanned parameters) is dropped");
  }
  {
    // NEB (#466): the last snapshot over a real ORCA NEB-TS run (HCN -> HNC).
    JobProgress nb;
    nb.parse("# seq=9\nneb iter=15 erel=0.097436 maxforce=0.004704/2.00e-02 "
             "rmsforce=0.001211/1.00e-02 maxcforce=0.000999/2.00e-03 "
             "rmscforce=0.000530/1.00e-03\n"
             "neb~ erel=0.107317,0.103988,0.101228,0.097268,0.097091\n"
             "opt step=3 energy=-92.246 converged=yes\n");
    vector<JobProgress::Block> bb = nb.running(0);
    check(bb.size() == 2 && bb[0].title == "Optimisation" && bb[1].title == "NEB" &&
          has(bb[1].lines, "iteration 15") &&
          has(bb[1].lines, "E(highest image) - E(reactant) (Eh) 0.097436") &&
          bb[1].criteria.size() == 4 && bb[1].plot.size() == 5 && !bb[1].plotLog,
          "a NEB: iteration, energy line, four force criteria, linear plot");
    int met = 0;
    for (const auto& c : bb[1].criteria) met += c.met;
    check(met == 4 && bb[1].criteria[2].label == "max force, climbing image" &&
          bb[1].criteria[2].value == "1.0e-03 (limit 2e-03)",
          "NEB criteria against their limits: " + bb[1].criteria[2].value);
  }
  r.parse("# seq=6\nsteep point=4/200 converged=yes\n");
  check(has(r.summary(true), "Minimisation converged in 4 steps"),
        "minimisation summary");
  vector<JobProgress::Block> cb = r.running(0);
  check(cb.size() == 1 && cb[0].bar && cb[0].fraction == 1.0,
        "a converged run's bar is full before the step limit");

  // A GROMACS Prepare: the step under way, then the outcome.
  {
    JobProgress pp;
    pp.parse("# seq=1\nprepare point=3/4 tool=solvate eta=5\n");
    vector<JobProgress::Block> pb = pp.running(0);
    check(pb.size() == 1 && pb[0].title == "Prepare" && pb[0].bar &&
          fabs(pb[0].fraction - 0.5) < 1e-9 &&
          has(pb[0].lines, "step 3 of 4 \xc2\xb7 solvate") &&
          !has(pb[0].lines, "left"), "Prepare: step 3 of 4 under way, no time left");
    check(pp.shortLine() == "Prepare 3/4", "cell: Prepare: " + pp.shortLine());
    check(has(pp.summary(true), "Prepare stopped at step 3 of 4 (solvate)"),
          "a Prepare that stops says where");
    JobProgress pd;
    pd.parse("# seq=2\nprepare point=4/4 tool=ions done=yes atoms=5913 residues=20 "
             "waters=1866 pos=5 neg=6 posname=NA negname=CL charge0=1.000000 "
             "charge1=0 box=dodecahedron a=4.392 b=4.392 c=4.392 alpha=60.00 "
             "beta=60.00 gamma=90.00\n");
    vector<string> ds = pd.summary(true);
    check(ds.size() == 2 &&
          has(ds, "Prepare complete \xc2\xb7 5913 atoms \xc2\xb7 20 protein residues "
                  "\xc2\xb7 1866 waters \xc2\xb7 5 NA, 6 CL"),
          "Prepare summary: the system");
    check(has(ds, "Net charge 1 to 0 \xc2\xb7 rhombic dodecahedron box 4.392 "
                  "\xc3\x97 4.392 \xc3\x97 4.392 nm, angles 60.00/60.00/90.00"),
          "Prepare summary: charge and box");
    vector<JobProgress::Block> db = pd.running(0, true);
    check(db.size() == 1 && db[0].fraction == 1.0, "a finished Prepare's bar is full");
  }

  // The samples of a conformer search and the best of them, optimised again.
  {
    JobProgress cs;
    cs.parse("# seq=1\nsamples point=104/104\n# seq=2\nrefine point=20/20\n");
    string all;
    for (const string& l : cs.summary(true)) all += l + "\n";
    check(all.find("Conformers: 104 of 104 samples") != string::npos &&
          all.find("Best conformers optimised again: 20 of 20\n") != string::npos,
          "conformers: samples and second optimisation apart: " + all);
  }

  // Rounds that start again (ORCA's GOAT): the round and the count, no time.
  {
    JobProgress gr;
    gr.parse("# seq=1\nsamples round=1 point=3/8 eta=40\n");
    vector<JobProgress::Block> gb = gr.running(0);
    check(gb.size() == 1 && !gb[0].lines.empty() &&
          gb[0].lines[0] == "iteration 2, step 3 of 8",
          "rounds: iteration and count, no time left");
    check(gr.shortLine().find("left") == string::npos,
          "cell of a job in rounds: " + gr.shortLine());
  }

  // CREST (#810): the rows, and the cell while it samples.
  {
    JobProgress cr;
    cr.parse("# seq=1\ncrest stage=tight mtd=14/14 iter=2 nopt=261 emin=-20.88735 "
             "remain=255 window=6.00 est=31 estunit=sec\n");
    vector<JobProgress::Block> kb = cr.running(0);
    check(kb.size() == 1 && kb[0].title == "CREST" &&
          has(kb[0].lines, "Metadynamics: 14 of 14 done") &&
          has(kb[0].lines, "Structures: 261 optimised \xe2\x86\x92 255 within 6.00 kcal/mol") &&
          has(kb[0].lines, "Lowest energy (Eh): -20.88735") &&
          has(kb[0].lines, "Estimated: 31 sec for one batch of metadynamics runs"),
          "CREST rows");
    JobProgress cs;
    cs.parse("# seq=1\ncrest stage=sampling mtd=9/14\n");
    check(cs.shortLine() == "MTD 9 of 14", "cell: CREST sampling: " + cs.shortLine());
    // Quantum cluster growth (#862): its stage, the solvents added and the cluster energy.
    JobProgress cq;
    cq.parse("# seq=1\ncrest stage=qcg qcgstep=GROW solv=2/3 ecluster=-33.866447\n");
    vector<JobProgress::Block> qb = cq.running(0);
    check(qb.size() == 1 && qb[0].title == "CREST" &&
          has(qb[0].lines, "Stage: Quantum cluster growth \xc2\xb7 grow") &&
          has(qb[0].lines, "Solvent molecules: 2 of 3 added") &&
          has(qb[0].lines, "Cluster energy (Eh): -33.866447") && qb[0].bar,
          "CREST QCG rows");
    check(cq.shortLine() == "QCG 2 of 3 solvents", "cell: CREST QCG: " + cq.shortLine());
  }

  // The table cell.
  check(p.shortLine() == "Freq 14/54", "cell: frequencies, the last of opt/freq: " + p.shortLine());
  JobProgress c1;
  c1.parse("# seq=1\nscf cycle=7 dE=-4.1e-05/1e-8\nopt step=4 energy=-1\n");
  check(c1.shortLine() == "Opt step 4 \xc2\xb7 SCF 7", "cell: optimisation and its SCF: " + c1.shortLine());
  JobProgress c2;
  c2.parse("# seq=1\nscf cycle=7 energy=-1 dE=-4.1e-05/1e-8\n");
  check(c2.shortLine() == "SCF 7 \xc2\xb7 \xce\x94" "E 4e\xe2\x88\x92" "5", "cell: SCF alone: " + c2.shortLine());
  JobProgress c3;
  c3.parse("# seq=1\nopt step=6 converged=yes\nfreq step=9\n");
  check(c3.shortLine() == "Freq step 9", "cell: freq without a total: " + c3.shortLine());
  JobProgress c4;
  c4.parse("# seq=1\nmd point=100/500\n");
  check(c4.shortLine() == "MD 100/500", "cell: MD run: " + c4.shortLine());
  check(JobProgress().shortLine().empty(), "cell: nothing without progress");

  JobProgress e;
  e.parse("# seq=3\nscf cycle=15 energy=-1.1 converged=yes\n");
  vector<string> es = e.summary(true);
  check(es.size() == 1 && has(es, "SCF converged in 15 cycles") &&
        has(es, "E = \xe2\x88\x92" "1.100000 Eh"), "single point summary");

  // #826: a finished SCF is a summary line under a frequency run too, from
  // the real monitor's snapshots (ORCA D3BJ, G16 and ECCE-QM analytic runs).
  JobProgress fo;
  fo.parse("# seq=2\nscf cycle=12 energy=-114.2840101001427371 dE=-2.07e-09/1.000e-08 converged=yes\n"
           "result disp=D3\n"
           "freq kind=analytic point=15/15 phase=assemble last=Loop real=6 imaginary=0 done=yes zpe=0.02681377\n");
  vector<string> fos = fo.summary(true);
  check(fos.size() == 2 &&
        fos[0] == "SCF converged in 12 cycles \xc2\xb7 E = \xe2\x88\x92" "114.284010 Eh" &&
        fos[1] == "Frequencies: 6 modes, 0 imaginary \xc2\xb7 ZPE 0.026814 Eh" &&
        fo.fieldOf("result", "disp") == "D3",
        "ORCA freq-only summary: SCF line, then frequencies");
  check(fo.running(0, true).size() == 2, "the result stage is no block");
  JobProgress g16;
  g16.parse("# seq=2\nscf cycle=7 energy=-76.4089539099 converged=yes\n"
            "freq kind=analytic pass=5 real=3 imaginary=0 done=yes zpe=0.021164\n");
  check(has(g16.summary(true), "SCF converged in 7 cycles \xc2\xb7 E = \xe2\x88\x92" "76.408954 Eh") &&
        has(g16.summary(true), "Frequencies: 3 modes, 0 imaginary"),
        "G16 freq-only summary: SCF line, then frequencies");
  JobProgress qm;
  qm.parse("# seq=2\nscf cycle=8 energy=-74.9630231385 dE=-8.67e-13/1e-10 grad=4.89e-11/1e-07 converged=yes\n"
           "freq kind=analytic point=9/9 pass=0 phase=assemble done=yes real=3 imaginary=0 zpe=0.0257944722\n");
  check(has(qm.summary(true), "SCF converged in 8 cycles \xc2\xb7 E = \xe2\x88\x92" "74.963023 Eh") &&
        has(qm.summary(true), "ZPE 0.025794 Eh"),
        "ECCE-QM freq-only summary");
  JobProgress nf;
  nf.parse("# seq=2\nscf cycle=5 energy=-1.5 converged=yes\n"
           "freq kind=numerical point=12/12 done=yes real=3 imaginary=0\n");
  check(!has(nf.summary(true), "SCF converged"),
        "numerical frequencies: the last displaced SCF is no summary");

  // MOPAC: no SCF cycles, a gradient history that is no energy.
  JobProgress m;
  m.parse("# seq=2\nopt step=5 grad=0.484/1.0 converged=yes\n"
          "opt~ grad=31.9,6.2,0.484\nscf converged=yes\n");
  vector<string> ms = m.summary(true);
  check(has(ms, "Optimisation converged in 5 steps") && !has(ms, "Eh"),
        "MOPAC summary: no gradient shown as an energy");
  JobProgress m1;
  m1.parse("# seq=1\nscf converged=yes\n");
  check(has(m1.summary(true), "SCF converged") &&
        !has(m1.summary(true), "cycles"), "SCF converged without a count");

  JobProgress k;
  k.parse("# seq=3\nopt step=3 energy=-76.4\n");
  check(has(k.summary(false), "Optimisation stopped at step 3"), "a stopped run");

  JobProgress none;
  check(!none.parse("") && none.empty(), "empty text is no progress");
  check(JobProgress::updatedText(3) == "updated 3 s ago" &&
        JobProgress::updatedText(300) == "updated 5 min ago", "updated n s ago");
  // Out of contact (#284): minutes are whole, the time is local.
  check(JobProgress::noContactText(45) == "\xe2\x9a\xa0 no contact for 45 s" &&
        JobProgress::noContactText(17 * 60 + 50) ==
            "\xe2\x9a\xa0 no contact for 17 min",
        "no contact for n min: " + JobProgress::noContactText(17 * 60 + 50));
  const string heard = JobProgress::lastHeardText(1760000000, 1760000000 + 600);
  check(heard.size() == 18 && heard[2] == ':' &&
        heard.substr(5) == " (10 min ago)", "last heard hh:mm (n min ago): " + heard);

  // A queued job (#606): submit time and id where known, nothing else.
  {
    const JobProgress::Block q =
        JobProgress::queued(1760000000, "4711", 1760000000 + 120);
    check(q.lines.size() == 2 && q.lines[0].compare(0, 13, "Queued since ") == 0 &&
          q.lines[0].find("(2 min ago)") != string::npos &&
          q.lines[1] == "Job id 4711", "queued: since + job id");
    const JobProgress::Block u = JobProgress::queued(0, "", 5);
    check(u.lines.size() == 1 && u.lines[0] == "Queued",
          "queued: nothing invented without time or id");
  }

  // GROMACS (#477): one stage per plot, each titled; the force against the
  // em tolerance, the others as plain series.
  {
    JobProgress g;
    g.parse("# seq=2 sent=1.0\nsteep point=40/60\n"
            "gmx-epot step=40 epot=-7.2e+03\ngmx-epot~ epot=-2.7e+03,-3.6e+03,-7.2e+03\n"
            "gmx-fmax step=40 maxgrad=7.0e+02/100\ngmx-fmax~ maxgrad=4.4e+04,1.7e+04,7.0e+02\n"
            "gmx-temp step=400 time=0.8 temp=2.9e+02\ngmx-temp~ temp=287,300,291\n");
    std::vector<JobProgress::Block> bl = g.running(0);
    const JobProgress::Block *ep = 0, *fm = 0, *tp = 0;
    for (const auto& b : bl) {
      if (b.title == "Potential energy") ep = &b;
      if (b.title == "Maximum force") fm = &b;
      if (b.title == "Temperature") tp = &b;
    }
    check(ep && ep->plot.size() == 3 && !ep->plotLog && ep->plotLabel.find("potential energy") == 0,
          "gmx: potential energy plotted as it is");
    check(fm && fm->plotLog && fm->criteria.size() == 1 && fm->criteria[0].met == 0,
          "gmx: force on a log plot, tolerance not met");
    check(tp && tp->plot.size() == 3 && tp->lines.size() >= 2, "gmx: temperature plot with its time");
    // x axis in ps; the total comes from the md stage when the stage has none
    check(tp && tp->plotXUnit == "ps" && fabs(tp->plotXLast - 0.8) < 1e-9 &&
          fabs(tp->plotXEnd - 0.8) < 1e-9, "gmx: temperature x axis in ps");
    check(ep && ep->plotXUnit == "step" && ep->plotXLast == 40 && ep->plotXEnd == 60,
          "gmx: potential energy x axis in steps out to the run's total");
  }

  // The density has a time but no step; it shares the other plots' ps axis.
  {
    JobProgress g;
    g.parse("md point=200/400\ngmx-temp step=200 time=0.4 temp=2.9e+02\n"
            "gmx-temp~ temp=287,300,291\ngmx-dens time=0.4 dens=1.0e+03\n"
            "gmx-dens~ dens=990,1000,1010\n");
    const JobProgress::Block *dn = 0;
    for (const auto& b : g.running(0))
      if (b.title == "Density") dn = &b;
    check(dn && dn->plot.size() == 3 && dn->plotXUnit == "ps" &&
          fabs(dn->plotXLast - 0.4) < 1e-9 && fabs(dn->plotXEnd - 0.8) < 1e-9,
          "gmx: density x axis in ps out to the run's total, like temperature");
  }

  // The blocks keep the order of the code's progress rules whichever record
  // arrives first (#753); the integrator stage takes its {integrator} slot.
  {
    const std::string desc = "[PROGRESS]\nProgress={integrator} point=$1/{n}\n[END]\n"
        "[PROGRESS]\nProgress=gmx-temp step=$1\n[END]\n"
        "[PROGRESS]\nProgress=gmx-pres step=$1\n[END]\n"
        "[PROGRESS]\nProgress=gmx-dens time=$1 dens=$2\n[END]\n";
    const std::vector<std::string> order = JobProgress::stageOrderOf(desc);
    check(order.size() == 4 && order[0] == "{integrator}" && order[3] == "gmx-dens",
          "stage order read from the rules");
    const char *densFirst = "gmx-dens time=0.4 dens=990\ngmx-pres step=400 time=0.8 pres=1\n"
        "md point=400/400\ngmx-temp step=400 time=0.8 temp=300\n";
    const char *densLast = "md point=400/400\ngmx-temp step=400 time=0.8 temp=300\n"
        "gmx-pres step=400 time=0.8 pres=1\ngmx-dens time=0.4 dens=990\n";
    std::string seen[2];
    int i = 0;
    for (const char *text : {densFirst, densLast}) {
      JobProgress g;
      g.setStageOrder(order);
      g.parse(text);
      for (const auto& b : g.running(0)) seen[i] += b.title + "|";
      i++;
    }
    check(seen[0] == seen[1] && seen[0].find("Density|") + 8 == seen[0].size() &&
          seen[0].compare(0, 4, "Mole") == 0,
          "gmx: blocks in the rules' order, not arrival order (" + seen[0] + " / " + seen[1] + ")");
    JobProgress none;
    none.setStageOrder(order);
    none.parse("gmx-temp step=1 time=0.1 temp=300\n");
    check(none.running(0).size() == 1, "a block the run lacks is left out");
  }

  // Dynamics shows the run's average and deviation (#517); the total energy
  // stage is for the summary only.
  {
    JobProgress g;
    g.parse("md point=400/400\ngmx-temp step=400 time=0.8 temp=2.9e+02 avg=300.21 sd=3.1 n=9\n"
            "gmx-temp~ temp=287,300,291\ngmx-etot step=400 etot=-65612 avg=-65600 sd=41 n=9\n");
    bool found = false, etot = false;
    for (const auto& b : g.running(0)) {
      if (b.title == "gmx-etot") etot = true;
      for (const auto& l : b.lines)
        if (l == "temperature (K) 300.21 \xc2\xb1 3.1 (average)") found = true;
    }
    check(found, "gmx: temperature line is the average with its deviation");
    check(!etot, "gmx: total energy stage is not drawn");
    double a, sd;
    check(g.average("gmx-etot", a, sd) && a == -65600 && sd == 41, "gmx: average() reads the total energy");
  }

  // Stages that say only that they are under way (#970).
  {
    JobProgress g;
    g.parse("load running=yes\n");
    vector<JobProgress::Block> b = g.running(0);
    check(b.size() == 1 && b[0].title == "Loading the model" &&
          b[0].lines.size() == 1 && b[0].lines[0] == "running", "load: running");
    check(g.shortLine() == "Loading the model", "load: table cell");
    check(g.running(0, true).empty(), "load: gone at the end");
    g.parse("load running=yes done=yes\nenergy running=yes\n");
    b = g.running(0);
    check(b.size() == 1 && b[0].title == "Energy" && b[0].lines[0] == "running",
          "energy: running, the loading is gone");
    g.parse("energy running=yes energy=-0.50645811 done=yes\n");
    b = g.running(0, true);
    check(b.size() == 1 && b[0].lines[0] == "E = \xe2\x88\x92" "0.506458 Eh", "energy: done");
    g.parse("freq kind=numerical est=12.50\n");
    b = g.running(0);
    check(b[0].lines.size() == 2 && b[0].lines[0] == "numerical Hessian" &&
          b[0].lines[1] == "estimated total time (min) 12.5", "numerical Hessian: estimate");
    check(g.running(0, true)[0].lines.empty(), "numerical Hessian: no estimate at the end");
    g.parse("scf cycle=9 energy=-92.2\nirc point=3/12 direction=forward eta=600 "
            "maxgrad=0.03/0.002\n");
    check(g.shortLine() == "IRC 3/12", "irc: table cell");
    b = g.running(0);
    check(b.back().title == "Reaction path (IRC)" && b.back().bar &&
          b.back().lines[0] == "point 3 of 12, forward \xc2\xb7 about 10 min left" &&
          b.back().criteria.size() == 1, "irc: point, direction, time left");
    g.parse("irc point=24 done=yes\n");
    check(g.running(0, true)[0].lines[0] == "point 24" &&
          g.summary(true).back() == "Reaction path (IRC): 24 points", "irc: at the end");
  }

  // TS search from two ends (#1480): the path, then what was found about it.
  {
    JobProgress g;
    g.parse("path point=3/9\n");
    vector<JobProgress::Block> b = g.running(0);
    check(b.size() == 1 && b[0].title == "Reaction path" && b[0].bar &&
          !b[0].lines.empty() && b[0].lines[0].find("point 3 of 9") == 0,
          "path: point 3 of 9");
    g.parse("path point=9/9\nopt step=4 converged=yes\n"
            "ts connects=no overlap=0.12 swap=H3,H4 warning=yes\n");
    b = g.running(0, true);
    check(b.size() == 2, "the TS checks are no stage of their own");
    string all;
    for (const auto& l : g.summary(true)) all += l + "\n";
    check(all.find("Reaction path: 9 of 9 points") != string::npos, "path: summary");
    check(all.find("Warning: the imaginary mode does not lead from reactant to "
                   "product (overlap 0.12)") != string::npos, "TS: another reaction");
    check(all.find("atoms H3 and H4 may be exchanged") != string::npos, "TS: numbering");
    check(all.find("ts_warning") != string::npos, "TS: any other warning");
  }

  // All umbrella windows in one job (#1506).
  {
    JobProgress g;
    g.parse("windows point=2/4\n");
    vector<JobProgress::Block> b = g.running(0);
    check(b.size() == 1 && b[0].title == "Umbrella windows" && b[0].bar &&
          !b[0].lines.empty() && b[0].lines[0].find("2 of 4 done") == 0,
          "windows: 2 of 4 done");
    check(g.shortLine() == "2 of 4 windows done", "windows: short line");
    check(has(g.summary(false), "2 of 4 umbrella windows done"), "windows: summary");
  }

  // A cell relaxation that met its limits in a senseless cell.
  {
    JobProgress g;
    g.parse("opt step=20 converged=yes cellchange=-73.9 cellpressure=-44346.015\n");
    vector<JobProgress::Block> b = g.running(0);
    check(b.size() == 1 && b[0].alert == "doubtful cell" && b[0].alertBad &&
          b[0].lines.size() == 1, "doubtful cell: said once, in the warning colour");
    check(has(g.summary(true), "the volume of the cell changed by -73.9 %") &&
          has(g.summary(true), "still under -44346.015 kbar"), "doubtful cell: summary");
  }

  // A run of named parts (Psi4's SAPT0): the title is the stage's own name.
  {
    JobProgress g;
    g.parse("SAPT0 point=6/7 part=induction eta=9\n");
    vector<JobProgress::Block> b = g.running(0);
    check(b.size() == 1 && b[0].title == "SAPT0" && b[0].bar &&
          std::fabs(b[0].fraction - 5.0 / 7) < 1e-9 && !b[0].lines.empty() &&
          b[0].lines[0] == "step 6 of 7 \xc2\xb7 induction",
          "parts: the one under way, and no time left");
    g.parse("SAPT0 point=7/7 part=dispersion done=yes\n");
    b = g.running(0);
    check(b.size() == 1 && b[0].fraction == 1.0 && !b[0].lines.empty() &&
          b[0].lines[0] == "step 7 of 7 \xc2\xb7 done", "parts: done");
    check(has(g.summary(true), "SAPT0: 7 of 7 steps"), "parts: summary");
  }

  cout << (failures ? "FAILED" : "PASSED") << endl;
  return failures ? 1 : 0;
}
