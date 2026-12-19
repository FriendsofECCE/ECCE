#!/bin/bash
# Creates the Gaussian 16 calculations of the three spring-course exercises in an
# ECCE project, Ready and not launched (#564); the ORCA set is make_orca.sh.  Needs
# a running ECCE and a display, as make_orca.sh.
#
#   make_g16.sh [PROJECT]                     first pass (default: springcourse)
#   make_g16.sh second-pass STEP [PROJECT]    after a predecessor has finished:
#     scan-max   Freq at the scan maximum
#     s-cis      s-cis butadiene from the scan, Opt+Freq, NBO
#     ts-freq    Freq at the QST3 transition state
#     irc        IRC (both directions, 40 points of step 5) from the QST3 transition state
#     irc-reverse  IRC, reverse direction only, same points and step, as ts-irc-reverse
#     reopt      Opt+Freq of the reactant complex from its last geometry moved along its two
#                imaginary modes, and of the product from a half-chair (the first run ended
#                in a boat); each as the first free _rN
#   A repeated ts-freq or irc step makes ts-freq_r2, ts-irc_r2, ...; the earlier one is kept.
#
# Level of theory everywhere: B3LYP, D3(BJ), 6-31G*.  NBO is Gaussian's built-in
# NBO 3.1, so the run needs no separate NBO program on the cluster.
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
MODE=first
if [ "${1:-}" = second-pass ]; then MODE=second; STEP=${2:?step}; shift 2; fi
P=${1:-springcourse}
case $P in /*) ;; *) P=${ECCE_LOCAL_DATA:-$HOME/.ECCE-local}/users/local/$P ;; esac
E1=$P/exercise1-diels-alder/g16
E2=$P/exercise2-hydrogen-bond/g16
E3=$P/exercise3-raman/g16
WORK=${SPRING_WORK:-$(mktemp -d "${TMPDIR:-/tmp}/springcourse.XXXXXX")}
mkdir -p "$WORK"
BAD=0
die() { echo "make_g16: $*" >&2; exit 1; }

url_of() { sed -n 's/^.*: made \(file:[^ ]*\).*$/\1/p' | tail -1; }
# A local-data calculation's URL is its path (ecce-mkdir -p refuses an existing calculation).
calc_url() { [ -f "$1/.ecce-meta" ] && echo "file://$1"; }

run_app() {
  local app=$1 var=$2 file=$3 url=$4; shift 4
  env "$var=$file" ECCE_FEEDBACK_STDERR=1 ECCE_TEST_DIALOG_CLOSE=1 ECCE_TEST_DIALOG_ANSWER=yes "$@" \
    timeout 600 "ecce-$app" -context "$url" >"$file.log" 2>&1
  if grep -q 'FAIL' "$file.log"; then BAD=1; echo "  FAILED steps in $file.log:"; grep -n 'FAIL' "$file.log" | head -5; fi
}

calced() {   # calced URL NAME LINES...: Calculation Editor steps, then save (-> Ready)
  local url=$1 name=$2; shift 2
  local f=$WORK/$name.calced
  { echo "wait 7000"; [ -n "${NOREADY:-}" ] || echo ready; printf '%s\n' "$@"; echo "wait 1500"; echo "button save"; echo "wait 6000"
    echo enabled; echo quit; } >"$f"
  run_app calced ECCE_CALCED_SCRIPT "$f" "$url"
  echo "  $name: $(sed -n 's/.*state=\([A-Za-z ]*\).*/\1/p' "$f.log" | tail -1)"
  # A copied input kept as "edited" would run the source's job (#1457): say so.
  grep -q 'your edited input file was kept' "$f.log" && { BAD=1; echo "  $name: an old input file was kept (#1457)"; }
  return 0
}

builder() {
  local url=$1 name=$2; shift 2
  local f=$WORK/$name.builder
  { echo "wait 6000"; echo "background 1 1 1"; printf '%s\n' "$@"; echo save; echo "wait 3000"; echo quit; } >"$f"
  run_app builder ECCE_BUILDER_SCRIPT "$f" "$url"
}

SETUP=("theory RDFT" "wait 1500" "basis 6-31G*" "wait 1500"
       "guiw ES.Theory.DFT.XCFunctionals B3LYP (hybrid)" "guiw ES.Theory.DFT.Dispersion Grimme D3(BJ)")
NBOSET=("details theory" "wait 6000" "guiw ES.Theory.UseNBO 1" "guiw ES.Theory.NBOVersion Built-in (NBO 3.1)" "wait 1500" "close-details")

smiles() {
  printf 'name,smiles\n%s,%s\n' "$3" "$4" | ecce-batch-smiles ${2:+--template "$2"} --no-responses --header yes "$1" - | tee -a "$WORK/made.log" | url_of
}

if [ $MODE = first ]; then
  ecce-mkdir -p "$E1" "$E2" "$E3" || die "ecce-mkdir failed: is ECCE running?"
  python3 "$HERE/structures.py" "$WORK" || die "structures.py failed"

  # ---- Exercise 1 -------------------------------------------------------
  U=$(smiles "$E1" "" butadiene-s-trans 'C=CC=C'); [ -n "$U" ] || die "no butadiene"
  calced "$U" butadiene-s-trans "code Gaussian-16" "wait 3000" ready "${SETUP[@]}" "runtype GeoVib" "wait 2000"
  TPL=$U
  U=$(smiles "$E1" "$TPL" ethene 'C=C'); [ -n "$U" ] || die "no ethene"
  calced "$U" ethene "${NBOSET[@]}"
  NBO=$U
  ecce-series "$TPL" "$E1" "$WORK/reactant-complex.xyz" "$WORK/cyclohexene-product.xyz" "$WORK/ts-guess.xyz" | tee -a "$WORK/made.log"
  for n in reactant-complex cyclohexene-product ts-guess; do
    grep -q "^$n: made" "$WORK/made.log" || die "ecce-series did not make $n"
  done
  # QST3: reactant complex, product and guess, picked in the editor of an empty calculation
  # (the editor offers TS Search only for a calculation with no structure).
  HELPER=${ECCE_TEST_HOME:+$ECCE_TEST_HOME/libexec/tests/resourceTest}
  [ -x "${HELPER:-}" ] || die "no resourceTest helper (set ECCE_TEST_HOME to an install that has libexec/tests)"
  ECCE_HOME=$ECCE_TEST_HOME ECCE_QST_CODE=Gaussian-16 ECCE_NO_MESSAGING=1 ECCE_REALUSER=${ECCE_REALUSER:-$USER} \
    "$HELPER" qst "$E1" ts-qst3= >"$WORK/ts-qst3.make" 2>&1 || die "empty G16 calculation not made: $(tail -3 "$WORK/ts-qst3.make")"
  ecce-move "$E1/proj-qst/ts-qst3" "$E1" || die "could not move the empty calculation"
  rm -rf "$E1/proj-qst"
  NOREADY=1 calced "file://$E1/ts-qst3" ts-qst3 "ts-source other" "wait 1500" \
    "ts-pick reactant reactant-complex" "wait 7000" \
    "runtype Transition State (QST)" "wait 3000" ready "${SETUP[@]}" \
    "ts-pick product cyclohexene-product" "wait 2000" "ts-pick guess ts-guess" "wait 2000" "ts-state"
  U=$(smiles "$E1" "$TPL" butadiene-scan 'C=CC=C'); [ -n "$U" ] || die "no scan calc"
  builder "$U" butadiene-scan "constraints select 1 2 3 4" "constraints scan 36 10" "constraints list"
  calced "$U" butadiene-scan "runtype Geometry"

  # ---- Exercise 2 -------------------------------------------------------
  U=$(smiles "$E2" "$NBO" phenol 'Oc1ccccc1'); [ -n "$U" ] && echo "  phenol made"
  U=$(smiles "$E2" "$NBO" water 'O');          [ -n "$U" ] && echo "  water made"
  ecce-series "$NBO" "$E2" "$WORK/phenol-water-complex.xyz" | tee -a "$WORK/made.log"

  # ---- Exercise 3 -------------------------------------------------------
  U=$(smiles "$E3" "$TPL" cocaine 'CN1[C@H]2CC[C@@H]1[C@H]([C@H](C2)OC(=O)c3ccccc3)C(=O)OC'); [ -n "$U" ] || die "no cocaine"
  calced "$U" cocaine "details runtype" "wait 6000" "guiw ES.Runtype.Vibration.ComputeRaman 1" "wait 1500" "close-details"
  smiles "$E3" "$U" benzocaine 'CCOC(=O)c1ccc(N)cc1' >/dev/null

  note() { ecce-annotate "$1" "$2" >>"$WORK/made.log" 2>&1 || { BAD=1; echo "  annotation failed: $1"; }; }
  L="B3LYP-D3(BJ)/6-31G*, Gaussian 16"
  note "$E1/butadiene-s-trans" "Exercise 1: s-trans butadiene, geometry optimisation + frequencies, $L"
  note "$E1/ethene" "Exercise 1: ethene, optimisation + frequencies, $L, NBO charges"
  note "$E1/reactant-complex" "Exercise 1: Diels-Alder reactant complex (butadiene + ethene), optimisation + frequencies, $L"
  note "$E1/cyclohexene-product" "Exercise 1: Diels-Alder product cyclohexene (same atom numbering as the complex), optimisation + frequencies, $L"
  note "$E1/ts-guess" "Exercise 1: guess structure for QST3 (highest point of the shipped IRC), optimisation + frequencies, $L"
  note "$E1/ts-qst3" "Exercise 1: Diels-Alder transition state by QST3 (reactant complex, product, guess), $L"
  note "$E1/butadiene-scan" "Exercise 1: relaxed scan of the C=C-C=C dihedral, 36 steps of 10 degrees (37 points), $L"
  note "$E2/phenol" "Exercise 2: phenol, optimisation + frequencies, $L, NBO"
  note "$E2/water" "Exercise 2: water, optimisation + frequencies, $L, NBO"
  note "$E2/phenol-water-complex" "Exercise 2: phenol-water hydrogen-bonded complex, optimisation + frequencies, $L, NBO"
  note "$E3/cocaine" "Exercise 3: cocaine, optimisation + frequencies with Raman intensities, $L"
  note "$E3/benzocaine" "Exercise 3: benzocaine, optimisation + frequencies with Raman intensities, $L"
  echo "first pass done; $BAD = 1 means a step failed (logs in $WORK)"
  echo "next, once finished: $0 second-pass scan-max|s-cis|ts-freq|irc|irc-reverse|reopt $P"
  exit $BAD
fi

# ---- second pass ---------------------------------------------------------
case $STEP in
  scan-max|s-cis)
    SU=$(calc_url "$E1/butadiene-scan"); [ -n "$SU" ] || die "no $E1/butadiene-scan"
    ROW=$(python3 "$HERE/structures.py" --scan-row "${SU#file://}" "$STEP") || die "scan output not readable: $ROW"
    f=$WORK/$STEP.builder
    { echo "wait 9000"; echo "background 1 1 1"; echo "scanclick $ROW"; echo "scancalc $ROW"; echo "wait 4000"; echo quit; } >"$f"
    run_app builder ECCE_BUILDER_SCRIPT "$f" "$SU" ECCE_OPEN_PANEL="Relaxed Scan"
    NEW=$(sed -n 's/.*scancalc [0-9]* url=\(file:[^ ]*\).*/\1/p' "$f.log" | tail -1)
    [ -n "$NEW" ] || die "New calculation from this point made nothing ($f.log)"
    # Until #1457 is fixed the copy carries the scan's own input: remove it so Save writes a new one.
    rm -f "${NEW#file://}"/Inputs/*.g16in "${NEW#file://}"/Inputs/*.com
    if [ $STEP = scan-max ]; then
      calced "$NEW" butadiene-scan-max "runtype Vibration" "guiw ES.Theory.DFT.Dispersion Grimme D3(BJ)"; ecce-rename "$NEW" butadiene-scan-max-freq
    else
      calced "$NEW" butadiene-s-cis "runtype GeoVib" "guiw ES.Theory.DFT.Dispersion Grimme D3(BJ)" "${NBOSET[@]}"; ecce-rename "$NEW" butadiene-s-cis
    fi ;;
  ts-freq|irc|irc-reverse)
    # The latest rerun of a calculation, if any (ecce-rerun names copies _r2, _r3, ...).
    TSU=$(calc_url "$(ls -d "$E1"/ts-qst3 "$E1"/ts-qst3_r* 2>/dev/null | sort -V | tail -1)")
    TPL=$(calc_url "$(ls -d "$E1"/butadiene-s-trans "$E1"/butadiene-s-trans_r* 2>/dev/null | sort -V | tail -1)")
    [ -n "$TSU" ] && [ -n "$TPL" ] || die "no ts-qst3 or butadiene-s-trans"
    # A repeat keeps the earlier calculation and takes the first free _rN, as ecce-rerun does.
    NAME=ts-${STEP#ts-}; N=1
    while [ -e "$E1/$NAME" ]; do N=$((N + 1)); NAME=ts-${STEP#ts-}_r$N; done
    # From an .xyz named as the new calculation: a calculation URL would name it after the TS calculation.
    python3 "$HERE/structures.py" --last-geometry "${TSU#file://}" "$WORK/$NAME.xyz" || die "no TS geometry"
    NEW=$(ecce-series "$TPL" "$E1" "$WORK/$NAME.xyz" | tee -a "$WORK/made.log" | url_of); [ -n "$NEW" ] || die "no $STEP calculation"
    if [ $STEP = ts-freq ]; then
      calced "$NEW" $NAME "runtype Vibration"
    else
      # 20 points of step 10 as 40 of step 5, the same path: at StepSize 10 the
      # corrector fails near the end of the forward branch (l123).
      # A "Both" IRC that fails on the forward branch ends the job before the
      # reverse branch starts, so the reverse branch can be run on its own.
      DIR=Both; [ $STEP = irc-reverse ] && DIR=Reverse
      calced "$NEW" $NAME "runtype IRC" "wait 3000" ready "details runtype" "wait 6000" "guiw ES.Runtype.IRC.MaximumStepsValue 40" "guiw ES.Runtype.IRC.StepSizeValue 5" "guiw ES.Runtype.IRC.Direction $DIR" "wait 1500" "close-details"
    fi
    [ "${NEW%/}" = "file://$E1/$NAME" ] || ecce-rename "$NEW" $NAME ;;
  reopt)
    for SRC in reactant-complex cyclohexene-product; do
      OLD=$(ls -d "$E1/$SRC" "$E1/$SRC"_r* 2>/dev/null | sort -V | tail -1)
      TPL=$(calc_url "$OLD"); [ -n "$TPL" ] || die "no $SRC"
      NAME=$SRC; N=1
      while [ -e "$E1/$NAME" ]; do N=$((N + 1)); NAME=${SRC}_r$N; done
      # Off the saddle by 0.2 along each imaginary mode: either sign lowers the energy
      # to second order, and the optimiser takes it from there.
      if [ $SRC = reactant-complex ]; then
        python3 "$HERE/structures.py" --displace "$OLD" "$WORK/$NAME.xyz" 0.2 0.2 || die "no displaced geometry"
      else
        python3 "$HERE/structures.py" --half-chair "$WORK/$NAME.xyz" || die "no half-chair"
      fi
      NEW=$(ecce-series "$TPL" "$E1" "$WORK/$NAME.xyz" | tee -a "$WORK/made.log" | url_of); [ -n "$NEW" ] || die "no $NAME calculation"
      calced "$NEW" $NAME "runtype GeoVib" "wait 2000"
      [ "${NEW%/}" = "file://$E1/$NAME" ] || ecce-rename "$NEW" $NAME
    done ;;
  *) die "unknown step $STEP" ;;
esac
exit $BAD
