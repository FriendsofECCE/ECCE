################################################################################
#
# This perl module will write a gaussian basis set in ORCA's %basis /
# NewGTO / NewECP block format. Adapted from wrGaussian16GBS.pm -- see
# that file for the full description of the $bs data structure passed
# in (it is identical here; only the output syntax differs).
#
# ORCA does not support Pople-style combined "SP" shells the way
# Gaussian does -- an SP orbital from the source basis is split into
# a separate S shell and P shell here, each using the same exponents
# but their own contraction coefficients.
#
# STATUS: both the GBS (orbital basis) and ECP (NewECP) blocks below have
# been checked against real ORCA 6.1.1 input/output round-trips. The
# NewECP block was verified 2026-09-27 against CH3I with def2-SVP/
# def2-ECP: with the leading per-primitive index column ORCA's grammar
# requires, the reproduced energy (-336.231481671562 Eh) is identical to
# ORCA's own built-in def2-ECP. See issue #122 (missing index column --
# "exponent expected in NewECP", every ORCA job with an ECP element
# failed) and #38.
#
# Like wrGaussian16GBS.pm, if every atom uses the same named library
# basis (no explicit coefficients, no ECP) and that name is one ORCA
# ships internally (see %NameToBasis below), this instead prints a
# single "useRouteCard <name>" line so the caller (ai.orca) can put the
# basis name directly on the "! ..." keyword line -- e.g.
# "! RKS B3LYP def2-SVP" -- rather than writing out explicit primitives.
# Confirmed working: "! RKS B3LYP def2-SVP Opt Freq" round-tripped
# against real ORCA 6.1.1.
#
################################################################################

sub writeORCA{
  my $bsPtr = $_[0];
  my %bs = %{$bsPtr};
  my %gbs = %{$bs{"gbs"}};
  my %name_gbs = exists($bs{"name_gbs"}) ? %{$bs{"name_gbs"}} : ();
  my $coordinants = delete $gbs{"coordinants"};
  my %ecp;
  my $gbsPolarization = delete $gbs{"polarization"};
  my $useRouteCard = 0;

  &setupBasisTranslation;

  if (exists $bs{"name_gbs"} && !(exists $bs{"ecp"})) {
    delete $name_gbs{"coordinants"};
    my $oldbasis = "";
    $useRouteCard = 1;
    #  sort: Perl randomises hash iteration order per process, so without
    #  this the elements come out in a different order every run and the
    #  same calculation generates a byte-different input file each time.
    #  Harmless to the codes, but it makes two generated decks impossible
    #  to diff and any golden-file test of this writer nondeterministic.
    foreach my $atom (sort keys %name_gbs) {
      my $lib_gbs = lc $name_gbs{$atom};
      $lib_gbs =~ s/^\"//;
      $lib_gbs =~ s/\"$//;
      if ($lib_gbs ne $oldbasis && $oldbasis ne "") { $useRouteCard = 0; }
      if (!defined($NameToBasis{$lib_gbs})) { $useRouteCard = 0; }
      $oldbasis = $lib_gbs;
    }
    if ($useRouteCard == 1) {
      print "useRouteCard $NameToBasis{$oldbasis}\n";
      return;
    }
  }

  if (exists $bs{"ecp"}) {
    %ecp = %{$bs{"ecp"}};
    delete $ecp{"polarization"};
  }

  print "%basis\n";

  my $atom;
  foreach $atom (sort keys %gbs) {
    my @orbitalList = @{$gbs{$atom}};
    my $en = $atom;
    $en = ucfirst(lc($en));

    #  A %basis block does NOT require explicit primitives: NewGTO may
    #  name a basis ORCA ships internally instead.  So an element whose
    #  basis is in %NameToBasis is written by name even when the molecule
    #  as a whole could not use the "!" line -- previously ONE unmappable
    #  element forced every element to be listed in full.  Verified
    #  against ORCA 6.1.1, including a %basis block mixing a named NewGTO
    #  and an explicit one.
    #
    #  Per ELEMENT, not per molecule -- see the matching comment in
    #  wrGaussian16GBS.pm.  An element carrying an ECP keeps its explicit
    #  basis so that it cannot disagree with the separately written
    #  NewECP; the light atoms beside it are still named.
    if (!(exists $ecp{$atom}) && exists $bs{"name_gbs"}) {
      my $lib = lc $name_gbs{$atom};
      $lib =~ s/^\"//;
      $lib =~ s/\"$//;
      if (defined($NameToBasis{$lib})) {
        print "NewGTO $en \"$NameToBasis{$lib}\" end\n";
        next;
      }
    }

    print "NewGTO $en\n";

    my $orbPtr;
    foreach $orbPtr (@orbitalList) {
      my @orb = @{$orbPtr};
      my $orbitalType = $orb[0];
      my @contractionSet = @{$orb[1]};

      if ($orbitalType eq "SP") {
        &writeORCAShell("S", \@contractionSet, 0);
        &writeORCAShell("P", \@contractionSet, 1);
      } else {
        #  A generally contracted shell carries several coefficient
        #  columns over one primitive list (cc-pVDZ oxygen s: 8 primitives,
        #  2 contractions).  Each column is its own ORCA shell; writing
        #  only the first silently dropped the others -- 23 functions for
        #  water instead of 24, and an energy 0.3 Eh off.
        my $ncols = 1;
        foreach my $row (@contractionSet) {
          my $n = scalar(@{$row}) - 1;
          $ncols = $n if ($n > $ncols);
        }
        for (my $col = 0; $col < $ncols; $col++) {
          &writeORCAShell($orbitalType, \@contractionSet, $col);
        }
      }
    }
    print "end\n";
  }

  ########################################
  # Write out ECP information
  #
  # ORCA 6.1.1's NewECP grammar, established by running it (2026-09-27):
  #   NewECP <El>
  #     N_core <n>
  #     lmax <l>
  #     <l> <count>
  #       <idx> <exponent> <coefficient> <power>
  #     ...
  #   end
  # The leading index column is REQUIRED: without it ORCA stops with
  # "exponent expected in NewECP".  Shell order is free (lmax first and
  # s-first gave identical energies), and each non-lmax shell carries
  # U_l - U_lmax exactly as ECCE stores it (the Gaussian "s-f potential"
  # convention), with the same r^(n-2) power as Gaussian.  CH3I with
  # def2-SVP + def2-ECP reproduces ORCA's built-in def2-ECP to 1e-12 Eh.
  ########################################
  @shells = ("s", "p", "d", "f", "g", "h", "i");
  foreach $atom (sort keys %ecp) {
    my @ecpData = @{$ecp{$atom}};
    my $numElectrons = $ecpData[0];
    my @ecpComponents = @{$ecpData[1]};
    my $numComponents = $#ecpComponents;
    my $lmax = $shells[$numComponents];
    my $en = ucfirst(lc($atom));

    print "NewECP $en\n";
    print "  N_core $numElectrons\n";
    print "  lmax $lmax\n";

    my $cntr = 0;
    my $componentPtr;
    foreach $componentPtr (@ecpComponents) {
      my @component = @{$componentPtr};
      my $shellLabel = ($cntr eq 0) ? $lmax : $shells[$cntr - 1];
      #  Every primitive is written, zero coefficients included, so the
      #  declared count always equals the rows listed.  A whole-zero ul
      #  term (Stuttgart RLC/RSC ship "2 1.0 0.0") is accepted by ORCA.
      my @primitiveList = @{$component[1]};
      printf "  %s %d\n", $shellLabel, ($#primitiveList + 1);

      my $idx = 1;
      my $primPtr;
      foreach $primPtr (@primitiveList) {
        my %prim = %{$primPtr};
        printf "   %3d%17.8f%18.8f%4d\n", $idx++,
               $prim{GaussExponent}, $prim{Coefficient}, $prim{Rexponent};
      }
      $cntr++;
    }
    print "end\n";
  }

  print "end\n";
}

# Write one ORCA shell block ("S 3" header, then "idx exponent coeff" rows).
# $coeffIndex selects which coefficient column to use out of the source
# row (0 = S/first coefficient, 1 = P coefficient of an SP row).
sub writeORCAShell {
  my ($shellType, $contractionSetRef, $coeffIndex) = @_;
  my @contractionSet = @{$contractionSetRef};

  my @rows;
  my $rowPtr;
  foreach $rowPtr (@contractionSet) {
    my ($exponent, @coefficients) = @{$rowPtr};
    my $coefficient = $coefficients[$coeffIndex];
    next if (!defined($coefficient) || $coefficient == 0);
    push(@rows, [$exponent, $coefficient]);
  }
  return if ($#rows < 0);

  printf " %s %d\n", uc($shellType), ($#rows + 1);
  my $idx = 1;
  foreach my $row (@rows) {
    my ($exponent, $coefficient) = @{$row};
    printf " %3d%17.8f%16.8f\n", $idx, $exponent, $coefficient;
    $idx++;
  }
}

1;

sub setupBasisTranslation {

  # Names that match ORCA's own internal basis-set library, so the
  # generator can emit a bare "! <name>" keyword instead of a full
  # NewGTO listing. Trimmed to names common between the ECCE standard
  # library and ORCA's library -- extend as needed.

  #  Added 2026-09-23, each one RUN against ORCA 6.1.1 on water rather
  #  than taken from the manual, with the basis-function count recorded so
  #  a future silent substitution shows up as a changed number.  Names
  #  ORCA REJECTS, and which therefore must keep falling back to explicit
  #  primitives: 3-21G*, 6-31++G, 6-31++G*, 6-31G(3df,3pd) -- note it
  #  accepts 6-31++G** while rejecting the other two 6-31++ variants.
  $NameToBasis{"cc-pv6z"} = "cc-pV6Z";                       # nbf 331
  $NameToBasis{"aug-cc-pv6z"} = "aug-cc-pV6Z";               # nbf 452
  $NameToBasis{"6-311++g(2d,2p)"} = "6-311++G(2d,2p)";       # nbf 47
  $NameToBasis{"6-311g(2df,2pd)"} = "6-311G(2df,2pd)";       # nbf 58
  $NameToBasis{"pc-1"} = "pc-1";                             # nbf 24
  $NameToBasis{"aug-pc-1"} = "aug-pc-1";                     # nbf 41
  $NameToBasis{"cc-pvdz-dk"} = "cc-pVDZ-DK";                 # nbf 30
  #  Also rejected by ORCA and therefore deliberately absent: 4-31G,
  #  3-21++G, cc-pV(T+d)Z, 6-31G(2df,p).
  $NameToBasis{"6-31+g*"} = "6-31+G*";                       # nbf 22
  $NameToBasis{"6-31++g**"} = "6-31++G**";                   # nbf 30
  $NameToBasis{"6-311g*"} = "6-311G*";                       # nbf 24
  $NameToBasis{"6-311+g*"} = "6-311+G*";                     # nbf 28
  $NameToBasis{"6-311++g**"} = "6-311++G**";                 # nbf 36
  $NameToBasis{"6-311++g(3df,3pd)"} = "6-311++G(3df,3pd)";   # nbf 75
  $NameToBasis{"aug-cc-pv5z"} = "aug-cc-pV5Z";               # nbf 295
  $NameToBasis{"def2-svp(p)"} = "def2-SV(P)";                # nbf 18
  $NameToBasis{"def2-tzvpp"} = "def2-TZVPP";                 # nbf 59
  $NameToBasis{"def2-qzvpp"} = "def2-QZVPP";                 # nbf 117
  #  The -3c composites' own bases, from the BSE; run against ORCA 6.1.1
  #  on water, nbf as ECCE's library entries give.
  $NameToBasis{"def2-mtzvp"} = "def2-mTZVP";                 # nbf 30
  $NameToBasis{"def2-mtzvpp"} = "def2-mTZVPP";               # nbf 34
  $NameToBasis{"vdzp"} = "vDZP";                             # nbf 23
  #  Derived from def2-SVP (tools/basissets/make_ma_basis.py); nbf matches
  #  ORCA's counts for the shipped organic/reactions outputs.
  $NameToBasis{"ma-def2-svp"} = "ma-def2-SVP";               # nbf 5 (H), 18 (C)
  $NameToBasis{"x2c-svpall"} = "x2c-SVPall";
  $NameToBasis{"x2c-tzvpall"} = "x2c-TZVPall";
  $NameToBasis{"x2c-tzvppall"} = "x2c-TZVPPall";
  $NameToBasis{"sarc-zora-tzvp"} = "SARC-ZORA-TZVP";
  $NameToBasis{"sarc-dkh-tzvp"} = "SARC-DKH-TZVP";

  #  Added for #118 from tests/basisload/named_basis_check.py: each keyword
  #  gave the same function count and an RHF energy within 1e-5 Eh of
  #  ECCE's own primitives on water (or N2/Ne/F2 for sets without
  #  hydrogen) under ORCA 6.1.1.  Run again after any change here.
  #  Checked and NOT added because ORCA's set differs from ECCE's:
  #  pcseg-0 (0.034 Eh) and Ahlrichs VTZ vs TZV (one function fewer).
  #  ORCA rejects 3-21G*, 4-31G, 6-31++G, 6-31++G*, STO-2G/6G, STO-3G*,
  #  cc-pV(D+d)Z, d-aug-cc-p*, DZ/SV (Dunning), MIDI! and 6-31G(3df,3pd).

  $NameToBasis{"3-21gsp"} = "3-21GSP";
  $NameToBasis{"4-22gsp"} = "4-22GSP";
  $NameToBasis{"ahlrichs tzv"} = "TZV";
  $NameToBasis{"ahlrichs vdz"} = "SV";
  $NameToBasis{"ahlrichs pvdz"} = "SVP";
  $NameToBasis{"iglo-ii"} = "IGLO-II";
  $NameToBasis{"iglo-iii"} = "IGLO-III";
  $NameToBasis{"midi (huzinaga)"} = "MIDI";
  $NameToBasis{"mini (huzinaga)"} = "MINI";
  $NameToBasis{"ugbs"} = "UGBS";
  $NameToBasis{"aug-cc-pcvdz"} = "aug-cc-pCVDZ";
  $NameToBasis{"aug-cc-pcvqz"} = "aug-cc-pCVQZ";
  $NameToBasis{"aug-cc-pcvtz"} = "aug-cc-pCVTZ";
  $NameToBasis{"aug-cc-pwcvdz"} = "aug-cc-pwCVDZ";
  $NameToBasis{"aug-cc-pwcvqz"} = "aug-cc-pwCVQZ";
  $NameToBasis{"aug-cc-pwcvtz"} = "aug-cc-pwCVTZ";
  $NameToBasis{"aug-pc-0"} = "aug-pc-0";
  $NameToBasis{"aug-pc-2"} = "aug-pc-2";
  $NameToBasis{"aug-pc-3"} = "aug-pc-3";
  $NameToBasis{"aug-pcsseg-0"} = "aug-pcSseg-0";
  $NameToBasis{"aug-pcsseg-1"} = "aug-pcSseg-1";
  $NameToBasis{"aug-pcsseg-2"} = "aug-pcSseg-2";
  $NameToBasis{"aug-pcsseg-3"} = "aug-pcSseg-3";
  $NameToBasis{"aug-pcseg-0"} = "aug-pcseg-0";
  $NameToBasis{"aug-pcseg-1"} = "aug-pcseg-1";
  $NameToBasis{"aug-pcseg-2"} = "aug-pcseg-2";
  $NameToBasis{"aug-pcseg-3"} = "aug-pcseg-3";
  $NameToBasis{"cc-pcvdz"} = "cc-pCVDZ";
  $NameToBasis{"cc-pcvqz"} = "cc-pCVQZ";
  $NameToBasis{"cc-pcvtz"} = "cc-pCVTZ";
  $NameToBasis{"cc-pvqz-dk"} = "cc-pVQZ-DK";
  $NameToBasis{"cc-pvtz-dk"} = "cc-pVTZ-DK";
  $NameToBasis{"cc-pwcvdz"} = "cc-pwCVDZ";
  $NameToBasis{"cc-pwcvqz"} = "cc-pwCVQZ";
  $NameToBasis{"cc-pwcvtz"} = "cc-pwCVTZ";
  $NameToBasis{"pc-2"} = "pc-2";
  $NameToBasis{"pc-3"} = "pc-3";
  $NameToBasis{"pc-4"} = "pc-4";
  $NameToBasis{"pcsseg-0"} = "pcSseg-0";
  $NameToBasis{"pcsseg-1"} = "pcSseg-1";
  $NameToBasis{"pcsseg-2"} = "pcSseg-2";
  $NameToBasis{"pcsseg-3"} = "pcSseg-3";
  $NameToBasis{"pcsseg-4"} = "pcSseg-4";
  $NameToBasis{"pcseg-1"} = "pcseg-1";
  $NameToBasis{"pcseg-2"} = "pcseg-2";
  $NameToBasis{"pcseg-3"} = "pcseg-3";
  $NameToBasis{"pcseg-4"} = "pcseg-4";

  $NameToBasis{"sto-3g"} = "STO-3G";
  $NameToBasis{"3-21g"} = "3-21G";
  $NameToBasis{"6-31g"} = "6-31G";
  $NameToBasis{"6-31g*"} = "6-31G*";
  $NameToBasis{"6-31g**"} = "6-31G**";
  $NameToBasis{"6-311g"} = "6-311G";
  $NameToBasis{"6-311g**"} = "6-311G**";
  $NameToBasis{"cc-pvdz"} = "cc-pVDZ";
  $NameToBasis{"cc-pvtz"} = "cc-pVTZ";
  $NameToBasis{"cc-pvqz"} = "cc-pVQZ";
  $NameToBasis{"cc-pv5z"} = "cc-pV5Z";
  $NameToBasis{"aug-cc-pvdz"} = "aug-cc-pVDZ";
  $NameToBasis{"aug-cc-pvtz"} = "aug-cc-pVTZ";
  $NameToBasis{"aug-cc-pvqz"} = "aug-cc-pVQZ";
  $NameToBasis{"def2-svp"} = "def2-SVP";
  $NameToBasis{"def2-tzvp"} = "def2-TZVP";
  $NameToBasis{"def2-qzvp"} = "def2-QZVP";
  #  The diffuse def2 sets (#981).  Without them ORCA.expt drops the basis
  #  of an imported def2-SVPD job.  ORCA lists the diffuse shells after
  #  the others; orca.mo's l-sort puts them where ECCE's library has them.
  $NameToBasis{"def2-svpd"} = "def2-SVPD";                   # nbf 39
  $NameToBasis{"def2-tzvpd"} = "def2-TZVPD";
  $NameToBasis{"def2-tzvppd"} = "def2-TZVPPD";
  $NameToBasis{"def2-qzvpd"} = "def2-QZVPD";
  $NameToBasis{"def2-qzvppd"} = "def2-QZVPPD";
}
