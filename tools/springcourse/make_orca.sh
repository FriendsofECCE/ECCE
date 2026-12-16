#!/bin/bash
# Creates the ORCA calculations of the three spring-course exercises in an
# ECCE project, Ready and not launched (#564).  Needs a running ECCE (ecce-mkdir
# asks the Organizer) and a display: the settings go through the Calculation
# Editor's and Builder's own script hooks (ECCE_CALCED_SCRIPT, ECCE_BUILDER_SCRIPT).
#
#   make_orca.sh [PROJECT]                        first pass (default: springcourse)
#   make_orca.sh second-pass STEP [PROJECT]       after a predecessor has finished:
#     scan-max   Freq at the scan maximum (Relaxed Scan panel, New calculation from this point)
#     s-cis      s-cis butadiene from the scan (same action, point nearest 0 degrees), Opt+Freq, NBO
#     irc        IRC (both directions, 20 points) from the finished TS calculation
#
# Level of theory everywhere: B3LYP, D3BJ, 6-31G*.  SPRING_SHOTS=DIR adds `shot`
# steps for isolated_run.py, which photographs each window state.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
MODE=first
if [ "${1:-}" = second-pass ]; then MODE=second; STEP=${2:?step}; shift 2; fi
P=${1:-springcourse}
# The commands take absolute paths: a relative PROJECT is looked up in the local data
# folder's user home (ECCE_LOCAL_DATA, default ~/.ECCE-local).  With a data server give a
# path that exists in the Organizer's tree as a URL-free absolute path instead.
case $P in /*) ;; *) P=${ECCE_LOCAL_DATA:-$HOME/.ECCE-local}/users/local/$P ;; esac
E1=$P/exercise1-diels-alder/orca
E2=$P/exercise2-hydrogen-bond/orca
E3=$P/exercise3-raman/orca
WORK=${SPRING_WORK:-$(mktemp -d "${TMPDIR:-/tmp}/springcourse.XXXXXX")}
mkdir -p "$WORK"
BAD=0
die() { echo "make_orca: $*" >&2; exit 1; }
shot() { [ -n "${SPRING_SHOTS:-}" ] && echo "shot $1"; return 0; }

# url_of < output of ecce-batch-smiles / ecce-series : the file:// URL of "made"
url_of() { sed -n 's/^.*: made \(file:[^ ]*\).*$/\1/p' | tail -1; }

# run_app APP SCRIPTVAR SCRIPTFILE URL [ENV=VAL...]: one standalone editor driven by a script
run_app() {
  local app=$1 var=$2 file=$3 url=$4; shift 4
  # The editors ask "change the code?" in a modal dialog; ECCE_TEST_DIALOG_* answers it.
  # timeout: a stuck dialog must not hang the whole run.
  env "$var=$file" ECCE_FEEDBACK_STDERR=1 ECCE_TEST_DIALOG_CLOSE=1 ECCE_TEST_DIALOG_ANSWER=yes "$@" \
    timeout 600 "ecce-$app" -context "$url" >"$file.log" 2>&1
  if grep -q 'FAIL' "$file.log"; then BAD=1; echo "  FAILED steps in $file.log:"; grep -n 'FAIL' "$file.log" | head -5; fi
}

# calced URL NAME LINES...: the Calculation Editor steps, then save (-> Ready)
calced() {
  local url=$1 name=$2; shift 2
  local f=$WORK/$name.calced
  # NOREADY=1: a calculation without a structure never starts its details dialogs.
  { echo "wait 7000"; [ -n "${NOREADY:-}" ] || echo ready; printf '%s\n' "$@"; echo "wait 1500"; echo "button save"; echo "wait 6000"
    echo enabled; echo quit; } >"$f"
  run_app calced ECCE_CALCED_SCRIPT "$f" "$url"
  echo "  $name: $(sed -n 's/.*state=\([A-Za-z ]*\).*/\1/p' "$f.log" | tail -1)"
}

builder() {   # builder URL NAME LINES... (white background first)
  local url=$1 name=$2; shift 2
  local f=$WORK/$name.builder
  { echo "wait 6000"; echo "background 1 1 1"; printf '%s\n' "$@"; echo save; echo "wait 3000"; echo quit; } >"$f"
  run_app builder ECCE_BUILDER_SCRIPT "$f" "$url"
}

SETUP=("theory RDFT" "wait 1500" "basis 6-31G*" "wait 1500"
       "guiw ES.Theory.DFT.XCFunctionals B3LYP" "guiw ES.Theory.SCF.Dispersion D3BJ")

smiles() {   # smiles FOLDER TEMPLATE NAME SMILES: one calculation from a SMILES
  printf 'name,smiles\n%s,%s\n' "$3" "$4" | ecce-batch-smiles ${2:+--template "$2"} --no-responses --header yes "$1" - | tee -a "$WORK/made.log" | url_of
}

if [ $MODE = first ]; then
  ecce-mkdir -p "$E1" "$E2" "$E3" || die "ecce-mkdir failed: is ECCE running?"
  python3 "$HERE/structures.py" "$WORK" || die "structures.py failed"

  # ---- Exercise 1 -------------------------------------------------------
  # s-trans butadiene, Opt+Freq: made from its SMILES with the default (xTB)
  # setup, then turned into the ORCA B3LYP-D3BJ/6-31G* template of the rest.
  U=$(smiles "$E1" "" butadiene-s-trans 'C=CC=C'); [ -n "$U" ] || die "no butadiene"
  calced "$U" butadiene-s-trans "code ORCA" "wait 3000" ready "${SETUP[@]}" "runtype GeoVib" "wait 2000" "$(shot orca-theory)" "details theory" "wait 6000" "$(shot orca-theory-details)" "close-details"
  TPL=$U
  # ethene = the NBO-charge template (also used by Exercise 2)
  U=$(smiles "$E1" "$TPL" ethene 'C=C'); [ -n "$U" ] || die "no ethene"
  calced "$U" ethene "details runtype" "wait 6000" "guiw ES.Runtype.ORCA.UseNBO 1" "wait 1500" "$(shot orca-runtype-details-nbo)" "close-details"
  NBO=$U
  # reactant complex, product (same atom numbering) from the ends of the shipped IRC
  ecce-series "$TPL" "$E1" "$WORK/reactant-complex.xyz" "$WORK/cyclohexene-product.xyz" | tee -a "$WORK/made.log"
  RC=$(grep '^reactant-complex: made' "$WORK/made.log" | url_of)
  PR=$(grep '^cyclohexene-product: made' "$WORK/made.log" | url_of)
  [ -n "$RC" ] && [ -n "$PR" ] || die "ecce-series did not make the complex and the product"
  # NEB-TS + Frequencies: reactant complex -> product, no guess.  The editor offers TS Search
  # (and the NEB-TS run types) only for a calculation with no structure, so it starts empty:
  # tests' resourceTest helper makes one (there is no shipped command for it), moved into place.
  HELPER=${ECCE_TEST_HOME:+$ECCE_TEST_HOME/libexec/tests/resourceTest}
  [ -x "${HELPER:-}" ] || die "no resourceTest helper (set ECCE_TEST_HOME to an install that has libexec/tests)"
  ECCE_HOME=$ECCE_TEST_HOME ECCE_QST_CODE=ORCA ECCE_NO_MESSAGING=1 ECCE_REALUSER=${ECCE_REALUSER:-$USER} \
    "$HELPER" qst "$E1" ts-neb= >"$WORK/ts-neb.make" 2>&1 || die "empty ORCA calculation not made: $(tail -3 "$WORK/ts-neb.make")"
  ecce-move "$E1/proj-qst/ts-neb" "$E1" || die "could not move the empty calculation"
  rm -rf "$E1/proj-qst"
  TS=file://$E1/ts-neb
  NOREADY=1 calced "$TS" ts-neb "ts-source other" "wait 1500" "$(shot neb-ts-picker)" \
    "ts-pick reactant reactant-complex" "wait 7000" \
    "runtype Transition State (NEB-TS) + Frequencies" "wait 3000" ready "${SETUP[@]}" \
    "ts-pick product cyclohexene-product" "wait 2000" "$(shot neb-ts-structures)" "ts-state"
  # relaxed dihedral scan: its own copy of s-trans butadiene, C1=C2-C3=C4, 36 x 10 degrees
  U=$(smiles "$E1" "$TPL" butadiene-scan 'C=CC=C'); [ -n "$U" ] || die "no scan calc"
  builder "$U" butadiene-scan "constraints select 1 2 3 4" "$(shot builder-scan-select)" "constraints scan 36 10" "constraints list" "$(shot builder-scan-dialog)"
  calced "$U" butadiene-scan "runtype Geometry"

  # ---- Exercise 2 -------------------------------------------------------
  U=$(smiles "$E2" "$NBO" phenol 'Oc1ccccc1'); [ -n "$U" ] && echo "  phenol made"
  U=$(smiles "$E2" "$NBO" water 'O');          [ -n "$U" ] && echo "  water made"
  ecce-series "$NBO" "$E2" "$WORK/phenol-water-complex.xyz" | tee -a "$WORK/made.log"

  # ---- Exercise 3 -------------------------------------------------------
  # B3LYP has no analytic third derivative of B88 exchange in ORCA 6 (exit 55): Raman needs NumFreq.
  U=$(smiles "$E3" "$TPL" cocaine 'CN1[C@H]2CC[C@@H]1[C@H]([C@H](C2)OC(=O)c3ccccc3)C(=O)OC'); [ -n "$U" ] || die "no cocaine"
  calced "$U" cocaine "details runtype" "wait 6000" "guiw ES.Runtype.Vibration.UseRaman 1" "guiw ES.Runtype.Vibration.Method Numerical" "wait 1500" "$(shot orca-runtype-details-raman)" "close-details"
  smiles "$E3" "$U" benzocaine 'CCOC(=O)c1ccc(N)cc1' >/dev/null
  # What each calculation is, as its Annotation (shown in the Organizer).
  note() { ecce-annotate "$1" "$2" >>"$WORK/made.log" 2>&1 || { BAD=1; echo "  annotation failed: $1"; }; }
  L="B3LYP-D3BJ/6-31G*"
  note "$E1/butadiene-s-trans" "Exercise 1: s-trans butadiene, geometry optimisation + frequencies, $L"
  note "$E1/ethene" "Exercise 1: ethene, optimisation + frequencies, $L, NBO charges"
  note "$E1/reactant-complex" "Exercise 1: Diels-Alder reactant complex (butadiene + ethene), optimisation + frequencies, $L"
  note "$E1/cyclohexene-product" "Exercise 1: Diels-Alder product cyclohexene (same atom numbering as the complex), optimisation + frequencies, $L"
  note "$E1/ts-neb" "Exercise 1: Diels-Alder transition state, NEB-TS + frequencies from the reactant complex to cyclohexene, $L"
  note "$E1/butadiene-scan" "Exercise 1: relaxed scan of the C=C-C=C dihedral, 36 steps of 10 degrees (37 points), $L"
  note "$E2/phenol" "Exercise 2: phenol, optimisation + frequencies, $L, NBO"
  note "$E2/water" "Exercise 2: water, optimisation + frequencies, $L, NBO"
  note "$E2/phenol-water-complex" "Exercise 2: phenol-water hydrogen-bonded complex, optimisation + frequencies, $L, NBO"
  note "$E3/cocaine" "Exercise 3: cocaine, optimisation + frequencies with Raman intensities, $L"
  note "$E3/benzocaine" "Exercise 3: benzocaine, optimisation + frequencies with Raman intensities, $L"
  echo "first pass done; $BAD = 1 means a step failed (logs in $WORK)"
  echo "next, once finished: $0 second-pass scan-max|s-cis|irc $P"
  exit $BAD
fi

# ---- second pass ---------------------------------------------------------
# The scan calculation's URL and the rows to use come from its finished output.
# A local-data calculation's URL is its path (ecce-mkdir -p refuses an existing calculation).
calc_url() { [ -f "$1/.ecce-meta" ] && echo "file://$1"; }
scan_url() { calc_url "$E1/butadiene-scan"; }
case $STEP in
  scan-max|s-cis)
    SU=$(scan_url); [ -n "$SU" ] || die "no $E1/butadiene-scan"
    ROW=$(python3 "$HERE/structures.py" --scan-row "${SU#file://}" "$STEP") || die "scan output not readable: $ROW"
    f=$WORK/$STEP.builder
    { echo "wait 9000"; echo "background 1 1 1"; echo "scanclick $ROW"; echo "$(shot scan-panel)"; echo "scancalc $ROW"; echo "wait 4000"; echo quit; } >"$f"
    run_app builder ECCE_BUILDER_SCRIPT "$f" "$SU" ECCE_OPEN_PANEL="Relaxed Scan"
    NEW=$(sed -n 's/.*scancalc [0-9]* url=\(file:[^ ]*\).*/\1/p' "$f.log" | tail -1)
    [ -n "$NEW" ] || die "New calculation from this point made nothing ($f.log)"
    if [ $STEP = scan-max ]; then
      calced "$NEW" butadiene-scan-max "runtype Vibration"; ecce-rename "$NEW" butadiene-scan-max-freq
    else
      calced "$NEW" butadiene-s-cis "runtype GeoVib" "details runtype" "wait 6000" "guiw ES.Runtype.ORCA.UseNBO 1" "wait 1500" "close-details"; ecce-rename "$NEW" butadiene-s-cis
    fi ;;
  irc)
    TSU=$(calc_url "$E1/ts-neb")
    TPL=$(calc_url "$E1/butadiene-s-trans")
    # From an .xyz named as the new calculation: a calculation URL would name it ts-neb, which exists.
    python3 "$HERE/structures.py" --last-geometry "${TSU#file://}" "$WORK/ts-irc.xyz" || die "no TS geometry"
    NEW=$(ecce-series "$TPL" "$E1" "$WORK/ts-irc.xyz" | tee -a "$WORK/made.log" | url_of); [ -n "$NEW" ] || die "no IRC calculation"
    calced "$NEW" ts-irc "runtype IRC" "wait 3000" ready "details runtype" "wait 6000" "guiw ES.Runtype.IRC.MaximumStepsValue 20" "guiw ES.Runtype.IRC.Direction Both" "wait 1500" "$(shot irc-runtype-details)" "close-details"
    ecce-rename "$NEW" ts-irc ;;
  *) die "unknown step $STEP" ;;
esac
exit $BAD
