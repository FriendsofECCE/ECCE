"""Declarative test cases for the parser/property-pipeline regression suite.

Each CASE replays one real, checked-in job output file through one real
``.desc`` file and the real ``scripts/parsers/*`` scripts.  See README.md.

``expect`` is the hand-verified part: parse types that MUST fire on this
fixture, and property values that MUST come out.  Everything else in the
run is compared against the golden file in ``expected/``, so silent drift
anywhere in the pipeline shows up as a diff even where no explicit
assertion was written.

Value syntax in ``keys``:
    'KEY': {'values': '<exact whitespace-normalised values string>'}
    'KEY': {'values_contain': '<substring>'}
    'KEY': {'units': 'e'}
    'KEY': {}                      -- must merely be emitted, non-empty
``instance`` selects which delivered block's output to check (default -1,
the last one delivered -- which is what the ECCE property store ends up
holding for an overwriting scalar property).

``parse_args`` is what ``DavCalculation::getParseScriptArgs()`` would hand
the scripts for this calculation: ``('.', <runtype>, <theory category>,
<theory name>, <open shells>)``.  The runtype names are ECCE's own, from
``data/client/cap/<Code>.edml``: Energy, Gradient, Geometry, Vibration,
GeoVib, IRC, Magnetic, Polarizability, Car-Parrinello, Property.  Several
parser scripts gate their entire body on the runtype, so getting this
wrong makes a property look broken when it is only inapplicable.

``silent_ok`` lists parse types whose script deliberately emits nothing for
*this* calculation's runtype, with the reason.  Without an entry here, a
fired-but-silent parse type fails the suite (that is #85's shape).
"""

CASES = [
    dict(
        name='orca-nh2-epr',
        desc='orca.desc',
        fixture='orca/nh2_epr.out',
        parse_args=('.', 'Energy', 'SCF', 'UHF', '1'),
        silent_ok={'ORBSYM][ORBSYMBETA': 'the fixture does not request UseSym'},
        expect={
            'EPRG': dict(blocks=1, keys={'EPRG': {
                'size': '1 4', 'units': 'NA',
                'values': '2.0021656 2.0033156 2.0069052 2.0041288'}}),
            'EPRA][EPRQ': dict(blocks=1, keys={
                'EPRA': {'size': '3 4', 'units': 'MHz',
                         'rowlabels': '0-N 1-H 2-H',
                         'values': '80.6615 82.7827 203.4865 122.3102 '
                                   '-28.7800 -114.0087 -164.1407 -102.3098 '
                                   '-28.7800 -114.0087 -164.1407 -102.3098'},
                'EPRQ': {'size': '1 4', 'units': 'MHz', 'rowlabels': '0-N',
                         'values': '-4.099864 0.618834497126 '
                                   '1.431097502874 -2.049932'},
            }),
        },
    ),
    # -----------------------------------------------------------------
    # Gaussian 16
    # -----------------------------------------------------------------
    # #383: Opt+TD, 10 singlets.  The fixture keeps the first block and the
    # last (converged geometry); the last is what is stored.  Values are the
    # "Excited State" lines of that last block, which G16 itself prints.
    dict(
        name='g16-h2co-tddft',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2co_tddft.log',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no Orbital symmetries block in '
                                         'this fixture'},
        parse_args=('.', 'GeoVib', 'DFT', 'B3LYP', '0'),
        expect={
            'EXCIENERGY][EXCIOSC][EXCISYM][EXCITRANS': dict(blocks=2, keys={
                'EXCIENERGY': {'values': '3.3832 6.9578 7.6606 7.8721 '
                               '7.9066 8.2971 8.4586 9.5805 9.5907 10.3687',
                               'units': 'eV'},
                'EXCIOSC': {'values': '0.0000 0.0127 0.0296 0.0008 0.0315 '
                            '0.1738 0.0000 0.0468 0.0000 0.0495'},
                'EXCISYM': {'values_contain': 'Singlet-A2 Singlet-B2'},
                'EXCITRANS': {'values_contain': '8>9:'},
                # Opt TD (#521): the trace energy is the "Total Energy,
                # E(TD-HF/TD-DFT)" of each step (this fixture has no "SCF
                # Done" lines to rival it); TEVEC gets one point per block,
                # step 1 (-114.361650132) is in the golden.
                'TEVEC': {'values': '-114.372435238', 'units': 'Hartree'},
            }),
        },
    ),

    # #878: both enantiomers of methyloxirane, Opt+TD.  Only the rotatory
    # block is checked here; rotatory_test.py has the sign and value pairs.
    dict(
        name='g16-methyloxirane-td-r',
        desc='gaussian-16.desc',
        fixture='chiroptical/g16_methyloxirane_td_r.log',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no Orbital symmetries block in '
                                         'this fixture'},
        parse_args=('.', 'GeoVib', 'DFT', 'B3LYP', '0'),
        expect={
            'EXCIROTVEL][EXCIROTLEN': dict(keys={
                'EXCIROTLEN': {'values_contain': '-1.1051', 'units': '10^-40cgs'},
                'EXCIROTVEL': {'values_contain': '-2.2421', 'units': '10^-40cgs'},
            }),
        },
    ),

    # #878: optical rotation, B3LYP/6-31G(d) Polar=OptRot CPHF=RdFreq at
    # 589.3 and 355 nm; the (S) fixture gives the same values, sign flipped.
    dict(
        name='g16-methyloxirane-optrot',
        desc='gaussian-16.desc',
        fixture='gaussian-16/methyloxirane_optrot_r.log',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no Orbital symmetries block in '
                                         'this fixture',
                   'DELTAE': 'gated on runtype; Polarizability is not a '
                             'Geo run',
                   'RMSDP': 'gated on runtype; Polarizability is not a '
                            'Geo run',
                   'ESCF1][ESCFVEC': 'gated on runtype; Polarizability is '
                                     'not a Geo run'},
        parse_args=('.', 'Polarizability', 'DFT', 'B3LYP', '0'),
        expect={
            'OPTROT': dict(blocks=1, keys={
                'OPTROT': {'size': '2 1', 'rowlabels': '589.3nm 355nm',
                           'values': '32.30 40.88',
                           'units': 'deg*mL/(dm*g)'},
            }),
        },
    ),

    dict(
    #  #1331: the clean fixture with one extra row led by a UTF-8 no-break
    #  space.  Perl's \s was ASCII and never matched it, so the expected
    #  values are the clean case's; Python without re.ASCII took the decoy
    #  as data.
        name='g16-h2co-tddft-nbsp-decoy',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2co_tddft_nbsp_decoy.log',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no Orbital symmetries block in '
                                         'this fixture'},
        parse_args=('.', 'GeoVib', 'DFT', 'B3LYP', '0'),
        expect={
            'EXCIENERGY][EXCIOSC][EXCISYM][EXCITRANS': dict(blocks=2, keys={
                'EXCIENERGY': {'values': '3.3832 6.9578 7.6606 7.8721 '
                               '7.9066 8.2971 8.4586 9.5805 9.5907 10.3687',
                               'units': 'eV'},
                'EXCIOSC': {'values': '0.0000 0.0127 0.0296 0.0008 0.0315 '
                            '0.1738 0.0000 0.0468 0.0000 0.0495'},
                'EXCISYM': {'values_contain': 'Singlet-A2 Singlet-B2'},
                'EXCITRANS': {'values_contain': '8>9:'},
                # Opt TD (#521): the trace energy is the "Total Energy,
                # E(TD-HF/TD-DFT)" of each step (this fixture has no "SCF
                # Done" lines to rival it); TEVEC gets one point per block,
                # step 1 (-114.361650132) is in the golden.
                'TEVEC': {'values': '-114.372435238', 'units': 'Hartree'},
            }),
        },
    ),
    # #921: GFInput makes G16 echo the basis it used; CODEBASIS keeps it
    # (one line, "<centre> <L> exp coef ..." joined by "|").  HCl/cc-pVTZ,
    # Cl is centre 1.
    dict(
        name='g16-h2co-tddft-stray-byte',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2co_tddft_stray_byte.log',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no Orbital symmetries block in '
                                         'this fixture'},
        parse_args=('.', 'GeoVib', 'DFT', 'B3LYP', '0'),
        expect={
            'EXCIENERGY][EXCIOSC][EXCISYM][EXCITRANS': dict(blocks=2, keys={
                'EXCIENERGY': {'values': '3.3832 6.9578 7.6606 7.8721 '
                               '7.9066 8.2971 8.4586 9.5805 9.5907 10.3687',
                               'units': 'eV'},
                'EXCIOSC': {'values': '0.0000 0.0127 0.0296 0.0008 0.0315 '
                            '0.1738 0.0000 0.0468 0.0000 0.0495'},
                'EXCISYM': {'values_contain': 'Singlet-A2 Singlet-B2'},
                'EXCITRANS': {'values_contain': '8>9:'},
                # Opt TD (#521): the trace energy is the "Total Energy,
                # E(TD-HF/TD-DFT)" of each step (this fixture has no "SCF
                # Done" lines to rival it); TEVEC gets one point per block,
                # step 1 (-114.361650132) is in the golden.
                'TEVEC': {'values': '-114.372435238', 'units': 'Hartree'},
            }),
        },
    ),
    # INTENTIONAL DIVERGENCE FROM THE PERL: this golden records the Python
    # (U+FFFD in the EXCISYM label), not the Perl's raw byte.  Perl passes
    # the undecodable byte through, which is invalid UTF-8 inside a property
    # value; EXCISYM is a display label, so a replacement character is the
    # better result.  Do not regenerate this golden to match the Perl.
    dict(
        name='g16-h2co-tddft-stray-in-state',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2co_tddft_stray_in_state.log',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no Orbital symmetries block in '
                                         'this fixture'},
        parse_args=('.', 'GeoVib', 'DFT', 'B3LYP', '0'),
        expect={
            'EXCIENERGY][EXCIOSC][EXCISYM][EXCITRANS': dict(blocks=2, keys={
                'EXCIENERGY': {'values': '3.3832 6.9578 7.6606 7.8721 '
                               '7.9066 8.2971 8.4586 9.5805 9.5907 10.3687',
                               'units': 'eV'},
                'EXCIOSC': {'values': '0.0000 0.0127 0.0296 0.0008 0.0315 '
                            '0.1738 0.0000 0.0468 0.0000 0.0495'},
                'EXCISYM': {'values_contain': 'Singlet-A2 Singlet-\ufffdB\ufffd2'},
                'EXCITRANS': {'values_contain': '8>9:'},
            }),
        },
    ),
    # #921: GFInput makes G16 echo the basis it used; CODEBASIS keeps it
    # (one line, "<centre> <L> exp coef ..." joined by "|").  HCl/cc-pVTZ,
    # Cl is centre 1.
    dict(
        name='g16-hcl-gfinput-codebasis',
        desc='gaussian-16.desc',
        fixture='gaussian-16/hcl_ccpvtz_gfinput.log',
        parse_args=('.', 'Energy', 'SCF', 'RHF', '0'),
        silent_ok={
            'DELTAE': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'RMSDP': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'ESCF1][ESCFVEC': 'runtype-gated to /Geo/i (see g16-co-freq).',
        },
        expect={
            'CODEBASIS': dict(keys={
                'CODEBASIS': {'values_contain':
                              '1 S 0.4561000000E+06 0.4932288255E-04'}}),
        },
    ),
    dict(
        name='g16-h2o-optfreq',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2o_optfreq.log',
        # HF/STO-3G Opt Freq, closed shell
        parse_args=('.', 'GeoVib', 'SCF', 'RHF', '0'),
        expect={
            'MULLIKEN][SPINMOM': dict(keys={
                'MULLIKEN': {'values': '-0.330647 0.165312 0.165335',
                             'units': 'e'},
            }),
            # Printed: zero-point 0.024386, sums -74.938683 / -74.937739 /
            # -74.959907, S = 46.658 cal/mol-K at 298.15 K (see #176).
            'EZEROPT][ETHERM][ENTHALPY][EGIBBS][ENTROPY][THERMOTEMP][THERMOPRES][THERMOSIGMA': dict(
                keys={
                    'EZEROPT': {'values': '0.024386', 'units': 'Hartree'},
                    'ETHERM': {'values': '-74.938683', 'units': 'Hartree'},
                    'ENTHALPY': {'values': '-74.937739', 'units': 'Hartree'},
                    'EGIBBS': {'values': '-74.959907', 'units': 'Hartree'},
                    'ENTROPY': {'values': '0.02216872', 'units': 'Hartree'},
                }),
            # The vibrational block: one [VIB][VIBFREQ][VIBIR][VIBRAM][VIBSYM]
            # parse type, five properties out of one script invocation.
            'VIB][VIBFREQ][VIBIR][VIBRAM][VIBSYM][VIBROT': dict(keys={
                'VIBFREQ': {'values': '2169.8577 4141.5426 4392.6459'},
                'VIBSYM': {'values': "A' A' A'"},
                'VIB': {},
                'VIBIR': {},
                'VIBRAM': {},
            }),
            # Skip=5 must land exactly on the first atom row, so the very
            # first value the geometry parser sees is atom 1.  (This is the
            # off-by-one that silently produced zero output for ORCA.)
            # The last Standard block repeats the converged geometry and is dropped
            # (#498), so the last frame comes from the block before it.
            'GEOMTRACE1': dict(min_blocks=2, instance=-2, keys={'GEOMTRACE': {}}),
            # gaussian-16.energy emits ESCF/ESCFVEC and, when the theory
            # matches, TE/TEVEC -- all from the one 'SCF Done:' line.
            'ESCF1][ESCFVEC': dict(keys={'ESCF': {}, 'TE': {}}),
        },
    ),
    dict(
        name='g16-h2o-optfreq-stray-byte',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2o_optfreq_stray_byte.log',
        # HF/STO-3G Opt Freq, closed shell
        parse_args=('.', 'GeoVib', 'SCF', 'RHF', '0'),
        expect={
            'MULLIKEN][SPINMOM': dict(keys={
                'MULLIKEN': {'values': '-0.330647 0.165312 0.165335',
                             'units': 'e'},
            }),
            # Printed: zero-point 0.024386, sums -74.938683 / -74.937739 /
            # -74.959907, S = 46.658 cal/mol-K at 298.15 K (see #176).
            'EZEROPT][ETHERM][ENTHALPY][EGIBBS][ENTROPY][THERMOTEMP][THERMOPRES][THERMOSIGMA': dict(
                keys={
                    'EZEROPT': {'values': '0.024386', 'units': 'Hartree'},
                    'ETHERM': {'values': '-74.938683', 'units': 'Hartree'},
                    'ENTHALPY': {'values': '-74.937739', 'units': 'Hartree'},
                    'EGIBBS': {'values': '-74.959907', 'units': 'Hartree'},
                    'ENTROPY': {'values': '0.02216872', 'units': 'Hartree'},
                }),
            # The vibrational block: one [VIB][VIBFREQ][VIBIR][VIBRAM][VIBSYM]
            # parse type, five properties out of one script invocation.
            'VIB][VIBFREQ][VIBIR][VIBRAM][VIBSYM][VIBROT': dict(keys={
                'VIBFREQ': {'values': '2169.8577 4141.5426 4392.6459'},
                'VIBSYM': {'values': "A' A' A'"},
                'VIB': {},
                'VIBIR': {},
                'VIBRAM': {},
            }),
            # Skip=5 must land exactly on the first atom row, so the very
            # first value the geometry parser sees is atom 1.  (This is the
            # off-by-one that silently produced zero output for ORCA.)
            # The last Standard block repeats the converged geometry and is dropped
            # (#498), so the last frame comes from the block before it.
            'GEOMTRACE1': dict(min_blocks=2, instance=-2, keys={'GEOMTRACE': {}}),
            # gaussian-16.energy emits ESCF/ESCFVEC and, when the theory
            # matches, TE/TEVEC -- all from the one 'SCF Done:' line.
            'ESCF1][ESCFVEC': dict(keys={'ESCF': {}, 'TE': {}}),
        },
    ),
    dict(
        name='g16-h2o2-scan',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2o2_dihedral_scan.log',
        # HF/STO-3G Opt=ModRedundant, D 3 1 2 4 S 6 30.0 (#393).  Values are
        # the "Summary of Optimized Potential Surface Scan" read by eye:
        # D1 141.11993, 171.11993, -158.88007 ... -38.88007 (unwrapped here
        # to 201.11993 ...), energies -148.0 plus -0.76495 ... -0.75557.
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        expect={
            'SCANCOORD][SCANENERGY': dict(keys={
                'SCANCOORD': {'values': '141.11993 171.11993 201.11993 '
                              '231.11993 261.11993 291.11993 321.11993',
                              'units': 'Degree'},
                'SCANENERGY': {'values': '-148.76495 -148.76488 -148.76490 '
                               '-148.76499 -148.76455 -148.76161 -148.75557',
                               'units': 'Hartree'},
            }),
        },
    ),
    dict(
        name='g16-hcn-irc',
        desc='gaussian-16.desc',
        fixture='gaussian-16/hcn_irc.log',
        # HF/3-21G IRC from the HCN/HNC TS, both directions, 8 points each
        # (#417).  Values are the "Summary of reaction path following" rows
        # (relative energies added to the printed TS energy -92.246043),
        # in run order: the TS, the 8 forward points, the 8 reverse ones,
        # as the live points came (#948).  16 "CURRENT STRUCTURE" blocks
        # and the TS give the 17 structures.
        silent_ok={'EGRAD': 'gated on runtype; IRC is not a Geo/Grad run',
                   'DELTAE': 'gated on runtype', 'RMSDP': 'gated on runtype',
                   'ESCF1][ESCFVEC': 'gated on runtype',
                   'IRCDIR': 'holds the direction of the next point for gaussian-16.ircgeom'},
        parse_args=('.', 'IRC', 'SCF', 'RHF', '0'),
        expect={
            'IRCCOORD][IRCENERGY': dict(keys={
                'IRCCOORD': {'values': '0.00000 0.10847 0.21690 0.32533 '
                             '0.43377 0.54221 0.65065 0.75910 0.86754 '
                             '-0.10847 -0.21690 -0.32535 -0.43379 -0.54224 '
                             '-0.65068 -0.75913 -0.86757'},
                'IRCENERGY': {'values': '-92.246043 -92.246383 -92.247403 '
                              '-92.249123 -92.251513 -92.254543 -92.258163 '
                              '-92.262293 -92.266863 -92.246363 -92.247293 '
                              '-92.248763 -92.250693 -92.253023 -92.255673 '
                              '-92.258593 -92.261743', 'units': 'Hartree'},
            }),
            'IRCGEOM][IRCCOORD][IRCENERGY': dict(keys={
                'IRCGEOM': {'units': 'Angstrom'},
            }),
        },
    ),
    dict(
        name='g16-co-freq',
        desc='gaussian-16.desc',
        fixture='gaussian-16/co_freq.log',
        parse_args=('.', 'Vibration', 'SCF', 'RHF', '0'),
        silent_ok={
            'DELTAE': 'gaussian-16.deltae runs only for runtype =~ /Geo/i; a '
                      'Vibration job has no SCF-step energy trace to record.',
            'RMSDP': 'gaussian-16.rmsdp runs only for runtype =~ /Geo/i.',
            'ESCF1][ESCFVEC': 'gaussian-16.energy gates its whole body on '
                              'runtype =~ /Geo/i. For a non-optimisation job '
                              'the total energy is picked up from the archive '
                              'block instead, by gaussian-16.db.',
            'EGRAD': 'runtype-gated to /Geo/i, like DELTAE and RMSDP.',
        },
        # Regression guard for issue #85: a diatomic frequency job used to
        # produce NO vibrational data at all.
        expect={
            'VIB][VIBFREQ][VIBIR][VIBRAM][VIBSYM][VIBROT': dict(keys={
                'VIBFREQ': {'values': '2600.5673'},
                'VIBIR': {'values': '38.4596'},
                'VIBRAM': {'values': '5.7433'},
                'VIBSYM': {'values': 'SG'},
                'VIB': {'rowlabels': '1-C 2-O'},
            }),
        },
    ),
    dict(
        name='g16-oh-uhf',
        desc='gaussian-16.desc',
        fixture='gaussian-16/oh_uhf.log',
        # UHF doublet with Pop=Full, so the alpha/beta orbital path runs.
        parse_args=('.', 'Energy', 'SCF', 'UHF', '1'),
        silent_ok={
            'DELTAE': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'RMSDP': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'ESCF1][ESCFVEC': 'runtype-gated to /Geo/i (see g16-co-freq).',
        },
        expect={
            # ---------------------------------------------------------
            # REGRESSION GUARD, found by this suite on 2026-09-21 and
            # fixed the same day (same family as #80).  Gaussian 16
            # prints "Mulliken charges and spin densities:" for ANY
            # open-shell (UHF/UDFT/ROHF) job, but the Begin demanded a
            # colon straight after "charges", so Mulliken charges were
            # silently never extracted for any open-shell Gaussian
            # calculation.  Closed-shell jobs print "Mulliken charges:"
            # and worked, which is exactly why it hid.
            # The Begin must keep NOT matching the "... with hydrogens
            # summed into heavy atoms:" line that follows a few lines
            # later -- that is different data.
            # Pin the values too: the charge column is field 4, the spin
            # density the 5th; neither may be taken for the other.  Full precision is asserted deliberately -- the
            # parser used to chop() the last character, which removed
            # the trailing newline in closed-shell output (harmless) but
            # ate a real digit here, where the 5th column carries the
            # newline instead.
            # ---------------------------------------------------------
            'MULLIKEN][SPINMOM': dict(
                keys={'MULLIKEN': {'values': '-0.164453 0.164453',
                                   'units': 'e'},
                      'SPINMOM': {'values': '1.069761 -0.069761',
                                  'units': 'e'}}),
            # the value before annihilation, not the 0.7500 after it
            'S2': dict(blocks=1, keys={'S2': {'values': '0.7533'}}),
            'ORBOCC1][ORBOCCBETA': dict(keys={'ORBOCCBETA': {}}),
        },
    ),

    dict(
        name='g16-h2o-anharm',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2o_anharm.log',
        # B3LYP/STO-3G Freq=(Raman,Anharmonic,HPModes) on water: the three
        # things issue #110 added to the Runtype Details dialog, in one job.
        #
        # Raman: a DFT job computes Raman activities ONLY when Freq=Raman
        # is asked for.  gaussian-16.desc has parsed VIBRAM all along, but
        # until #110 nothing ECCE generates could request it, so for every
        # DFT frequency job the column was empty -- the dead-parser shape
        # of ORCA's CHELPG (#88).  The VIBRAM assertion below is what says
        # the request and the parser meet.
        #
        # HPModes: the regression guard for the fix in gaussian-16.vib.
        # Freq=HPModes prints the modes twice under the identical header,
        # so Frequency=first fed the parser the high-precision block; its
        # atom rows are "Coord Atom Element", not "Atom AN", so the block
        # scan ran on into the SECOND block and matched that block's
        # "Frequencies --" line a second time.  VIBFREQ then carried SIX
        # values for three row labels -- silently wrong, not missing.
        # Asserting the exact three-value string is what catches a
        # regression: with the fix reverted this reads
        # "1795.7977 4350.9332 4675.3839 1795.7977 4350.9332 4675.3839".
        #
        # Anharmonic: the new [ANHARMFREQ][ANHARMIR] entry.  Values read
        # off the "Anharmonic Infrared Spectroscopy / Fundamental Bands"
        # table.  Note Gaussian numbers anharmonic modes in DECREASING
        # harmonic frequency, the opposite of the harmonic block, which is
        # why the row labels carry the harmonic frequency.
        parse_args=('.', 'Vibration', 'DFT', 'B3LYP', '0'),
        silent_ok={
            'DELTAE': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'RMSDP': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'ESCF1][ESCFVEC': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'EGRAD': 'gaussian-16.egrad gates its whole body on '
                     'runtype =~ /Geo/i, like DELTAE and RMSDP: the maximum '
                     'force is a geometry-optimisation convergence number.',
        },
        expect={
            'VIB][VIBFREQ][VIBIR][VIBRAM][VIBSYM][VIBROT': dict(keys={
                'VIBFREQ': {'values': '1795.8002 4350.9344 4675.3841'},
                'VIBRAM': {'values': '8.0436 35.8257 14.7538'},
                'VIBIR': {'values': '6.9508 60.2248 34.0062'},
                'VIBSYM': {'values': 'A1 A1 B2'},
                'VIB': {'rowlabels': '1-O 2-H 3-H'},
            }),
            'ANHARMFREQ][ANHARMIR': dict(keys={
                'ANHARMFREQ': {'values': '4236.821 1728.487 4543.776',
                               'rowlabels': '1-h4350.934 2-h1795.800 '
                                            '3-h4675.384',
                               'units': 'cm-1'},
                'ANHARMIR': {'values': '56.53615267 7.61103307 32.24629709',
                             'units': 'KM/Mole'},
            }),
            # The vibration-rotation constants alpha (#1530): one row per
            # mode, one column per rotational axis, in cm-1.  Rows in the
            # harmonic numbering: Q1 is the bend (1795.8), which Gaussian's
            # anharmonic analysis calls mode 2 (its alpha_A is negative).
            'VIBALPHA': dict(keys={
                'VIBALPHA': {'size': '3 3',
                             'rowlabels': 'Q1 Q2 Q3',
                             'columnlabels': 'A(y) B(z) C(x)',
                             'values': '-2.90176 -0.03445 0.10798 0.16758 '
                                       '0.21026 0.10976 0.81126 0.05774 '
                                       '0.09576',
                             'units': 'cm-1'},
            }),
        },
    ),

    dict(
        name='g16-h2o-nmr',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2o_nmr.log',
        # RHF/STO-3G NMR on water. Added to cover the magnetic-shielding
        # entry, which no fixture exercised before -- gaussian-16.desc had
        # 30 of 50 parse types never firing, and the ORCA equivalent of
        # this one turned out to be silently dead (see orca.desc's
        # [ISOSHIELD] End-starvation fix), so it was worth checking that
        # Gaussian's is not.
        parse_args=('.', 'Magnetic', 'SCF', 'RHF', '0'),
        silent_ok={
            'DELTAE': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'RMSDP': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'ESCF1][ESCFVEC': 'runtype-gated to /Geo/i (see g16-co-freq).',
        },
        expect={
            # One script emits all four keys from the one shielding block.
            # Values checked by hand against the log: O is isotropic
            # 365.6728 / anisotropy 4.1792 with eigenvalues 363.1113
            # 365.4481 368.4589; H is isotropic 33.6821.
            'SHIELDTENSOR][ISOSHIELD][ANISOSHIELD][SHIELDEIGVAL': dict(keys={
                'ISOSHIELD': {'values_contain': '365.6728'},
                'ANISOSHIELD': {'values_contain': '4.1792'},
                'SHIELDTENSOR': {},
                'SHIELDEIGVAL': {'values_contain': '363.1113'},
            }),
        },
    ),

    dict(
        name='g16-h2o-ccsdt',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2o_ccsdt.log',
        # CCSD(T)/6-31G on water. Covers the correlated-method energy
        # branches, which no fixture exercised: [EMP21]/[EMP22] (the
        # documented EUMP2 Begin collision) and [ECCSDTPERT].
        parse_args=('.', 'Energy', 'CC', 'CCSD(T)', '0'),
        silent_ok={
            'DELTAE': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'RMSDP': 'runtype-gated to /Geo/i (see g16-co-freq).',
            # gaussian-16.energy gates its whole body on runtype =~ /Geo/i
            # (line 114), by design and documented in its own header: for a
            # non-optimisation job the energies come from the archive block
            # via gaussian-16.db instead, which the POLARIZ1 assertions
            # below verify actually happens. So every one of these matching
            # a block and emitting nothing is correct, not #85's shape --
            # worth spelling out, because six entries firing silently is
            # exactly what that bug looks like from the outside.
            'ESCF1][ESCFVEC': 'runtype-gated to /Geo/i; archive supplies it.',
            'EMP21][EMP2VEC': 'runtype-gated to /Geo/i; archive supplies it.',
            'EMP3][EMP3VEC': 'runtype-gated to /Geo/i; archive supplies it.',
            'EMP4DQ][EMP4DQVEC': 'runtype-gated to /Geo/i; archive supplies it.',
            'EMP4SDQ][EMP4SDQVEC': 'runtype-gated to /Geo/i; archive supplies it.',
            'ECCSDTPERT': 'runtype-gated to /Geo/i; archive supplies it.',
            'ECCD][ECCDVEC][ECCSD][ECCSDVEC':
                'runtype-gated to /Geo/i; archive supplies it.',
        },
        expect={
            # The archive block is where a single-point job's correlated
            # energies actually come from. Cross-checked against the
            # per-line values in the log: EUMP2 = -0.76111680142148D+02
            # and CCSD(T) = -0.76119325411D+02 agree with EMP2 and
            # ECCSDTPERT here.
            'POLARIZ1][HYPERPOL1': dict(keys={
                'ESCF': {'values': '-75.9838311'},
                'EMP2': {'values': '-76.1116801'},
                'EMP3': {'values': '-76.1133812'},
                'EMP4DQ': {'values': '-76.1169769'},
                'EMP4SDQ': {'values': '-76.117589'},
                'ECCSD': {'values': '-76.1183396'},
                'ECCSDTPERT': {'values': '-76.1193254'},
            }),
        },
    ),

    # -----------------------------------------------------------------
    # NWChem (ecce_print traces)
    # -----------------------------------------------------------------
    dict(
        name='nwchem-h2o-opt',
        desc='nwchem.desc',
        fixture='nwchem/h2o_opt.eprint',
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        expect={
            'GEOMTRACE': dict(min_blocks=2, keys={'GEOMTRACE': {}}),
        },
    ),
    # #298: NH3 + dummy X (atom 5, last) in a constrained optimisation. The
    # trace must keep five rows per step so atom numbers match the Builder.
    dict(
        name='nwchem-nh3-dummy-opt',
        desc='nwchem.desc',
        fixture='nwchem/nh3x_dummy_opt.eprint',
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        silent_ok={'MOLAB1': 'C1 geometry: no irrep block to map.'},
        expect={
            'GEOMTRACE': dict(min_blocks=2, keys={'GEOMTRACE': {}}),
        },
    ),
    # #706/#602: a DFT optimisation followed by its frequencies in one trace.
    dict(
        name='nwchem-h2o-dft-optfreq',
        desc='nwchem.desc',
        fixture='nwchem/h2o_dft_optfreq.eprint',
        parse_args=('.', 'GeoVib', 'DFT', 'RDFT', '0'),
        silent_ok={'GEOMHESS': 'The gradient blocks already hold the trace.'},
        expect={
            'TEVEC': dict(min_blocks=4, keys={'SCFITERVEC': {}, 'SCFCONVVEC': {'values': '1'}}),
        },
    ),
    # #706: the SCF gives up, so the step has no gradient and no energy.
    dict(
        name='nwchem-h2o-opt-scf-failed',
        desc='nwchem.desc',
        fixture='nwchem/h2o_opt_scf_failed.eprint',
        parse_args=('.', 'Geometry', 'DFT', 'RDFT', '0'),
        expect={
            'SCFFAILED][SCFITERVEC][SCFCONVVEC': dict(instance=0, keys={'SCFITERVEC': {'values': '4'}, 'SCFCONVVEC': {'values': '0'}}),
        },
    ),
    dict(
        name='nwchem-oh-uhf',
        desc='nwchem.desc',
        fixture='nwchem/oh_uhf.eprint',
        parse_args=('.', 'Energy', 'SCF', 'UHF', '1'),
        expect={
            # S^2 for a doublet.  The old regex here matched any line
            # containing the digit 2; this pins the real value.
            # nwchem.scalar reprints the value in %e form; the raw number in
            # the ecce_print trace is 0.753263362179062.
            'S2': dict(keys={'S2': {'values': '7.53263362179062e-01'}}),
        },
    ),
    dict(
        name='nwchem-oh-udft',
        desc='nwchem.desc',
        fixture='nwchem/oh_udft.eprint',
        parse_args=('.', 'Energy', 'DFT', 'UDFT', '1'),
        expect={},
    ),
    dict(
        name='nwchem-cp',
        desc='nwchem.desc',
        fixture='nwchem/cp_h2o.eprint',
        parse_args=('.', 'Car-Parrinello', 'Plane Wave', 'PSPW', '0'),
        silent_ok={
            'GEOMPROP': 'nwchem.geomtrace deliberately discards a coordinate '
                        'block that is not from the task matching the runtype '
                        '(for Car-Parrinello it keeps only task_car-parrinello '
                        'blocks), so the task_energy block emits no key.',
        },
        # Regression guard for issue #84: this block used to emit the key
        # EGRADVEC instead of the declared TGRADCPVEC.
        expect={
            # #1530: each step's forces also go to EGRADVEC, so the Energy
            # Gradient panel shows the last step.
            'TGRADCPVEC][EGRADVEC': dict(min_blocks=5,
                               keys={'TGRADCPVEC': {}, 'EGRADVEC': {}}),
            # Regression guard: Car-Parrinello's per-step lattice vectors
            # were matched by no .desc entry at all, so LATTICEVEC never
            # appeared for a CP run and nwchem.latvec's CP branch was dead
            # code. One block per CP step; the fixture's cell is the 8 Bohr
            # cube from its simulation_cell, unchanged across steps here
            # (CP at fixed cell), so pin the values as well as the count.
            'LATVECCPTRACE': dict(
                min_blocks=5,
                keys={'LATTICEVEC': {
                    'size': '1 3 3',
                    'values': '8.000000000000000e+00 0.000000000000000e+00 '
                              '0.000000000000000e+00 '
                              '0.000000000000000e+00 8.000000000000000e+00 '
                              '0.000000000000000e+00 '
                              '0.000000000000000e+00 0.000000000000000e+00 '
                              '8.000000000000000e+00'}}),
        },
    ),

    # -----------------------------------------------------------------
    # ORCA
    # -----------------------------------------------------------------
    # #942: ORCA's per-element contraction pattern; its cc-pVTZ is segmented
    # ({311/...}, {8811/...}) where ECCE stores the general contraction.
    dict(
        name='orca-ch4-ccpvtz-basispattern',
        desc='orca.desc',
        fixture='orca/ch4_ccpvtz_basis.out',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck, so ORCA '
                                         'prints no Irrep column'},
        parse_args=('.', 'Energy', 'SCF', 'RHF', '0'),
        expect={
            'BASISPATTERN': dict(keys={'BASISPATTERN': {
                'values': 'C 8811/311/11/1|H 311/11/1'}}),
        },
    ),
    # #298: NH3 + dummy atom DA (ORCA prints it as XX) with constrained
    # angles; the trace keeps the dummy as atom 5.
    dict(
        name='orca-nh3-dummy-opt',
        desc='orca.desc',
        fixture='orca/nh3x_dummy_opt.out',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck, so ORCA '
                                         'prints no Irrep column'},
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        expect={
            'GEOMTRACE': dict(min_blocks=2, keys={'GEOMTRACE': {
                'size': '1 5 3'}}),
        },
    ),
    # #383: TD-DFT (TDA) singlets.  Energies and f are the rows of ORCA's
    # "ABSORPTION SPECTRUM VIA TRANSITION ELECTRIC DIPOLE MOMENTS" table
    # (eV column, fosc column); orbital numbers are the printed ones plus 1.
    dict(
        name='orca-h2co-tddft',
        desc='orca.desc',
        fixture='orca/h2co_tddft.out',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck'},
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        expect={
            'EXCIENERGY][EXCIOSC][EXCISYM][EXCITRANS][EXCIROTLEN][EXCIROTVEL': dict(keys={
                'EXCIENERGY': {'values': '4.018493 8.255707 9.154494 '
                               '9.697642 10.280808 11.085267 11.610178 '
                               '11.620493 13.143637 13.187152', 'units': 'eV'},
                'EXCIOSC': {'values': '0.000000000 0.152342124 0.002342139 '
                            '0.004444079 0.000000000 0.012484217 '
                            '0.002710603 0.538095669 0.000000000 '
                            '0.131140061'},
                'EXCISYM': {'values_contain': 'Singlet Singlet'},
                'EXCITRANS': {'values_contain': '8a>9a:0.99901186'},
            }),
        },
    ),

    dict(
    #  #1331: the clean fixture with one extra row led by a UTF-8 no-break
    #  space.  Perl's \s was ASCII and never matched it, so the expected
    #  values are the clean case's; Python without re.ASCII took the decoy
    #  as data.
        name='orca-h2co-tddft-nbsp-decoy',
        desc='orca.desc',
        fixture='orca/h2co_tddft_nbsp_decoy.out',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck'},
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        expect={
            'EXCIENERGY][EXCIOSC][EXCISYM][EXCITRANS][EXCIROTLEN][EXCIROTVEL': dict(keys={
                'EXCIENERGY': {'values': '4.018493 8.255707 9.154494 '
                               '9.697642 10.280808 11.085267 11.610178 '
                               '11.620493 13.143637 13.187152', 'units': 'eV'},
                'EXCIOSC': {'values': '0.000000000 0.152342124 0.002342139 '
                            '0.004444079 0.000000000 0.012484217 '
                            '0.002710603 0.538095669 0.000000000 '
                            '0.131140061'},
                'EXCISYM': {'values_contain': 'Singlet Singlet'},
                'EXCITRANS': {'values_contain': '8a>9a:0.99901186'},
            }),
        },
    ),
    dict(
        name='orca-h2co-tddft-stray-byte',
        desc='orca.desc',
        fixture='orca/h2co_tddft_stray_byte.out',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck'},
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        expect={
            'EXCIENERGY][EXCIOSC][EXCISYM][EXCITRANS][EXCIROTLEN][EXCIROTVEL': dict(keys={
                'EXCIENERGY': {'values': '4.018493 8.255707 9.154494 '
                               '9.697642 10.280808 11.085267 11.610178 '
                               '11.620493 13.143637 13.187152', 'units': 'eV'},
                'EXCIOSC': {'values': '0.000000000 0.152342124 0.002342139 '
                            '0.004444079 0.000000000 0.012484217 '
                            '0.002710603 0.538095669 0.000000000 '
                            '0.131140061'},
                'EXCISYM': {'values_contain': 'Singlet Singlet'},
                'EXCITRANS': {'values_contain': '8a>9a:0.99901186'},
            }),
        },
    ),
    dict(
        # Stray bytes inside matched STATE/transition/spectrum lines, in the
        # \S+ fields the regexes cross but do not capture: the property text
        # must equal the clean run's, and equals the original Perl's.
        name='orca-h2co-tddft-stray-in-state',
        desc='orca.desc',
        fixture='orca/h2co_tddft_stray_in_state.out',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck'},
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        expect={
            'EXCIENERGY][EXCIOSC][EXCISYM][EXCITRANS][EXCIROTLEN][EXCIROTVEL': dict(keys={
                'EXCIENERGY': {'values': '4.018493 8.255707 9.154494 '
                               '9.697642 10.280808 11.085267 11.610178 '
                               '11.620493 13.143637 13.187152', 'units': 'eV'},
                'EXCIOSC': {'values': '0.000000000 0.152342124 0.002342139 '
                            '0.004444079 0.000000000 0.012484217 '
                            '0.002710603 0.538095669 0.000000000 '
                            '0.131140061'},
                'EXCISYM': {'values_contain': 'Singlet Singlet'},
                'EXCITRANS': {'values_contain': '8a>9a:0.99901186'},
            }),
        },
    ),
    dict(
        name='orca-hcn-irc',
        desc='orca.desc',
        fixture='orca/hcn_irc.out',
        # OptTS then IRC (10 iterations per direction, #417).  Energies are
        # the "IRC PATH SUMMARY" rows; the TS is row 11 of 21.
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck'},
        parse_args=('.', 'IRC', 'SCF', 'RHF', '0'),
        expect={
            'IRCCOORD][IRCENERGY': dict(keys={
                'IRCCOORD': {'values': '-10 -9 -8 -7 -6 -5 -4 -3 -2 -1 0 '
                             '1 2 3 4 5 6 7 8 9 10'},
                'IRCENERGY': {'values': '-92.343482 -92.335119 -92.324933 '
                              '-92.313264 -92.300378 -92.287038 -92.274821 '
                              '-92.262659 -92.254380 -92.248100 -92.246043 '
                              '-92.247913 -92.253878 -92.256148 -92.259286 '
                              '-92.263157 -92.266891 -92.271134 -92.275319 '
                              '-92.279805 -92.284290', 'units': 'Hartree'},
            }),
        },
    ),
    dict(
        name='orca-hcn-irc-mos',
        desc='orca.desc',
        fixture='orca/hcn_irc_mos.out',
        # Real HF/3-21G IRC with Print[P_MOs]; gensub's appended TS, backward
        # and forward end-point orbital blocks give three PTMO tables (#751).
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck'},
        parse_args=('.', 'IRC', 'SCF', 'RHF', '0'),
        expect={
            'PTMO][PTMOBETA][PTORB][PTORBBETA': dict(blocks=3),
        },
    ),
    dict(
        name='orca-h2o2-scan',
        desc='orca.desc',
        fixture='orca/h2o2_dihedral_scan.out',
        # HF/3-21G, Scan D 2 0 1 3 = 141.11993, 321.11993, 7 (#393); the
        # optimisation steps in the middle of the output are cut out.
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck'},
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        expect={
            'SCANCOORD][SCANENERGY': dict(keys={
                'SCANCOORD': {'values': '141.11993 171.11993 201.11993 '
                              '231.11993 261.11993 291.11993 321.11993'},
                'SCANENERGY': {'values': '-149.94558597 -149.94581384 '
                               '-149.94577698 -149.94526014 -149.94312807 '
                               '-149.93829441 -149.93180233',
                               'units': 'Hartree'},
            }),
        },
    ),
    # #706: h2o_opt.out with the banner of its third SCF changed to the
    # failure banner (derived, see fixtures/README.md).
    dict(
        name='orca-h2o-opt-scf-failed',
        desc='orca.desc',
        fixture='orca/h2o_opt_scf_failed.out',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck'},
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        expect={
            'SCFITERVEC][SCFCONVVEC': dict(blocks=5, keys={
                'SCFITERVEC': {'units': 'NA'},
                'SCFCONVVEC': {'units': 'NA'}}),
        },
    ),
    dict(
        name='orca-h2o-opt',
        desc='orca.desc',
        fixture='orca/h2o_opt.out',
        #  Captured before ai.orca could emit "! UseSym", so ORCA's
        #  ORBITAL ENERGIES block here has no Irrep column and
        #  orca.orbsym correctly emits nothing.  Emitting anything from
        #  this output would be the bug -- see orca-h2o-sym.
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck, so ORCA '
                                         'prints no Irrep column'},
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        expect={
            'GEOMTRACE': dict(min_blocks=2, keys={'GEOMTRACE': {}}),
        },
    ),

    # -----------------------------------------------------------------
    # NWChem, issue #45 round 2: the property/correlated-method paths the
    # first pass could not cover for lack of the right job types.
    # -----------------------------------------------------------------
    dict(
        # `task scf property` on a closed-shell molecule run UHF -- the one
        # wavefunction NWChem 7.2.3 will compute *all* of shielding,
        # spin-spin, efield, efieldgrad and electrondensity for.  (RHF
        # refuses spin-spin: "needs UHF wave function"; a genuinely
        # open-shell UHF refuses it too: "needs closed shell UHF!".)
        name='nwchem-h2o-property',
        desc='nwchem.desc',
        fixture='nwchem/h2o_prop.eprint',
        parse_args=('.', 'Property', 'SCF', 'UHF', '0'),
        silent_ok={
            'MOLAB2': 'This job is C1, so NWChem emits no "group irrep '
                      'names" block; [SYMLAB] never fires, the parseSym '
                      'side file nwchem.molab reads is never written, and '
                      'the numeric MO symmetry indices have nothing to map '
                      'to. NWChem itself prints no labels for C1 either.',
            'MOLAB3': 'See MOLAB2 -- same C1 case, beta spin.',
        },
        expect={
            # NMR shielding: one nwchem.nmr invocation, four properties.
            # Values are the raw ecce_print numbers, unchanged.
            'SHIELDTENSOR': dict(blocks=1, keys={
                'ISOSHIELD': {
                    'values': '3.65691596574806e+02 3.36736926051824e+01 '
                              '3.36736926051824e+01',
                    'rowlabels': 'O H H',
                    'units': 'ppm'},
                'ANISOSHIELD': {
                    'values': '4.02300283803942e+00 1.51661427193216e+01 '
                              '1.51661427193216e+01',
                    'units': 'ppm'},
                # 3 atoms x 9 tensor components, in the atom order of the
                # geometry -- pinned via the label vector, whose generation
                # is the fiddly part of nwchem.nmr.
                'SHIELDTENSOR': {
                    'size': '27',
                    'rowlabels': 'O-1-XX O-1-YX O-1-ZX O-1-XY O-1-YY O-1-ZY '
                                 'O-1-XZ O-1-YZ O-1-ZZ H-2-XX H-2-YX H-2-ZX '
                                 'H-2-XY H-2-YY H-2-ZY H-2-XZ H-2-YZ H-2-ZZ '
                                 'H-3-XX H-3-YX H-3-ZX H-3-XY H-3-YY H-3-ZY '
                                 'H-3-XZ H-3-YZ H-3-ZZ',
                    'values_contain': '3.68373598466833e+02'},
                'SHIELDEIGVAL': {
                    'size': '9',
                    'values_contain': '3.63677154189583e+02',
                    'units': 'ppm'},
            }),
            # Property module: [EFIELD]'s Begin/End are both '^EField', and
            # the block really does run from the module's entry line to its
            # exit line -- pin the whole table so an off-by-one block would
            # show up as a short/shifted value list.
            'EFIELD': dict(blocks=1, keys={'EFIELD': {
                'size': '3 3',
                'columnlabels': 'X Y Z',
                'values': '8.326672684688670e-16 -7.706535093075340e-17 '
                          '3.910117256700740e-01 -8.553998786128360e-02 '
                          '-5.613401779950160e-17 -2.756576639075070e-02 '
                          '8.553998786128340e-02 1.041423697688570e-16 '
                          '-2.756576639075090e-02',
                'units': 'e/Bohr**2'}}),
            # End='^EFG' (upper case) really is what closes the lower-case
            # '^efg' block: NWChem prints the module name capitalised on the
            # exit line.  If that ever changes the block runs away to EOF.
            'EFIELDGRAD': dict(blocks=1, keys={
                'EFIELDGRAD': {'size': '27',
                               'values_contain': '-2.34593896764136e+00',
                               'units': 'e/Bohr**3'},
                'EFIELDASYMM': {'values': '7.62015616059500e-01 '
                                          '1.27020322453368e-01 '
                                          '1.27020322453367e-01'},
                'EFIELDEIGVAL': {'size': '9'},
            }),
            'EDENS': dict(blocks=1, keys={'EDENS': {
                'size': '3',
                'values': '1.933138809532820e+02 3.627096967971920e-01 '
                          '3.627096967971920e-01',
                'units': 'e/Bohr**3'}}),
            'SPINSPIN': dict(blocks=1, keys={
                'SPINSPIN': {'size': '1 9',
                             'rowlabels': '2-3',
                             'columnlabels': 'XX YX ZX XY YY ZY XZ YZ ZZ',
                             'units': 'Hertz'},
                'SSISOTROPY': {'values': '-2.05163418156684e+01',
                               'units': 'Hertz'},
            }),
        },
    ),
    dict(
        # `property; hyperfine` needs a genuinely open-shell wavefunction,
        # so it cannot share the fixture above.
        name='nwchem-oh-hyperfine',
        desc='nwchem.desc',
        fixture='nwchem/oh_hfine.eprint',
        parse_args=('.', 'Property', 'SCF', 'UHF', '1'),
        expect={
            # Regression guard for a typo this suite found on 2026-09-21:
            # nwchem.mlknshell did print "\nn" instead of "\n" before the
            # units: header, so whenever the shell count was not a multiple
            # of 10 (i.e. nearly always) the record read "nunits: e" and the
            # units section was silently lost.
            'MLKNSHELL': dict(keys={'MLKNSHELL': {'units': 'e'}}),
            'FERMI': dict(blocks=1, keys={'FERMI': {
                'values': '-5.098865998460240e+01 -1.135131040009480e+02',
                'units': 'MHertz'}}),
            # [SPINDIPOLE] is a section label; the real keys are
            # DIPOLETENSOR / DIPOLEEIGVAL (see KNOWN_KEY_ALIASES).
            'SPINDIPOLE': dict(blocks=1, keys={
                'DIPOLETENSOR': {'size': '18',
                                 'values_contain': '-9.06057990151224e+01',
                                 'units': 'au'},
                'DIPOLEEIGVAL': {'size': '6',
                                 'rowlabels': 'O-1-1 O-1-2 O-1-3 H-2-1 '
                                              'H-2-2 H-2-3'},
            }),
        },
    ),
    dict(
        # `task mp2` then `task ccsd(t)` in one deck: the correlated-method
        # energies, plus the two nwchem.scalar branches nothing had ever
        # triggered.
        name='nwchem-h2o-mp2-ccsd',
        desc='nwchem.desc',
        fixture='nwchem/h2o_mp2ccsd.eprint',
        parse_args=('.', 'Energy', 'MP2', 'MP2', '0'),
        expect={
            # nwchem.emp2 picks its output key off the matched Begin line,
            # so all three of these share one script and must not be
            # confused for one another.  ECCSDTPERT2 in particular exists
            # only because /ccsd\(t\)/ does NOT match "ccsd+t(ccsd)".
            'EMP2': dict(blocks=1, keys={
                'EMP2': {'values': '-7.61128253843450e+01',
                         'units': 'Hartree'}}),
            'ECCSDTPERT': dict(blocks=1, keys={
                'ECCSDTPERT': {'values': '-7.61203498558917e+01'}}),
            'ECCSDTPERT2': dict(blocks=1, keys={
                'ECCSDTPERT2': {'values': '-7.61204485951318e+01'}}),
            # -------------------------------------------------------
            # REGRESSION GUARDS for two nwchem.desc fixes made while
            # closing #45 (same family as #80: the ecce_print tag
            # wording is not what the Begin was written against).
            #
            # [RESIDNORM] Begin was 'begin%rms error'.  NWChem 7.2.3
            # emits that tag only as 'ccsd rms error' -- the short form
            # appears nowhere in the binary -- so the entry could never
            # fire and Residual Norm was silently never extracted for
            # any job, ever.  Nine CCSD iterations, so nine blocks.
            'RESIDNORM': dict(blocks=9, keys={
                'RESIDNORM': {'values': '7.81549290660813e-08'}}),
            # [CORRELTN] Begin was 'begin%correlation energy', which the
            # mp2 and dft modules do emit but ccsd does not: it tags its
            # own as 'ccsd correlation energy'.  A plain `task ccsd(t)`
            # job therefore produced no Correlation Energy at all.  With
            # both matched this deck fires twice; the scalar overwrites,
            # so the value that survives is the later task's (CCSD).
            'CORRELTN': dict(blocks=2, keys={
                'CORRELTN': {'values': '-1.35379522206962e-01',
                             'units': 'Hartree'}}),
            # nwchem.te picks up an MP2 job's total energy as TE (see the
            # header comment in nwchem.emp2); here the last task is
            # CCSD(T), so TE holds the CCSD(T) energy.
            'TEPROP': dict(keys={'TE': {
                'values': '-7.61203498558917e+01'}}),
        },
    ),
    dict(
        # #297: the deck ai.nwchem writes for RCCSD(T) (ccsd module), water
        # 6-31G*, NWChem 7.2.3.  The printed totals are MP2 -76.199026586,
        # CCSD -76.207821883, CCSD+T(CCSD) -76.209802535, CCSD(T)
        # -76.209712484; CCSD corr. -0.197316892.
        name='nwchem-h2o-ccsdt-ai-deck',
        desc='nwchem.desc',
        fixture='nwchem/h2o_ccsdt.eprint',
        parse_args=('.', 'Energy', 'CC', 'RCCSD(T)', '0'),
        silent_ok={
            'MOLAB1': 'noautosym makes the job C1, so NWChem emits no '
                      'orbital symmetry labels (see nwchem-h2o-property).',
        },
        expect={
            'EMP2': dict(blocks=1, keys={
                'EMP2': {'values': '-7.61990265864712e+01'}}),
            'ECCSD': dict(blocks=1, keys={
                'ECCSD': {'values': '-7.62078218825773e+01'}}),
            'ECCSDTPERT': dict(blocks=1, keys={
                'ECCSDTPERT': {'values': '-7.62097124844685e+01'}}),
            'ECCSDTPERT2': dict(blocks=1, keys={
                'ECCSDTPERT2': {'values': '-7.62098025350484e+01'}}),
            'TEPROP': dict(keys={'TE': {
                'values': '-7.62097124844685e+01'}}),
        },
    ),
    # #297: open-shell OH UCCSD(T)/6-31G*, frozen core 1, through the tensor
    # contraction engine.  The trace carries only the final total energy
    # (TE = CCSD(T)); the correlated energies are in stdout (nwchem.thermo,
    # a File= entry).  Printed: CCSD -75.535653662 (corr. -0.153511007),
    # CCSD[T] -75.537040756, CCSD(T) -75.536959896.
    dict(
        name='nwchem-oh-uccsdt-tce-trace',
        desc='nwchem.desc',
        fixture='nwchem/oh_uccsdt.eprint',
        parse_args=('.', 'Energy', 'CC', 'UCCSD(T)', '0'),
        expect={
            'TEPROP': dict(keys={'TE': {
                'values': '-7.55369598960036e+01'}}),
        },
        expect_no_keys={'EMP2', 'ECCSDTPERT'},
    ),
    dict(
        # `task scf freq`.  The vibrational entries were hand-checked
        # against real output while closing #45 but had no fixture; this
        # turns that into a guard.
        name='nwchem-h2o-freq',
        desc='nwchem.desc',
        fixture='nwchem/h2o_freq.eprint',
        parse_args=('.', 'Vibration', 'SCF', 'RHF', '0'),
        silent_ok={
            'MOLAB1': 'C1 geometry, so no "group irrep names" block and '
                      'nothing for nwchem.molab to map (see '
                      'nwchem-h2o-property).',
        },
        expect={
            # The only geometry a frequency-only run prints; the modes are in
            # its frame (tests/parsers/vib_frame_test.py).
            'GEOMHESS': dict(blocks=1, keys={'GEOMTRACE': {
                'size': '1 3 3'}}),
            # All 3N modes are kept, the six near-zero translational/
            # rotational ones included, exactly as the trace prints them --
            # so a parser that silently dropped or shifted a column would
            # show here.  The three real modes are the last three.
            'VIBFREQ': dict(blocks=1, keys={'VIBFREQ': {
                'size': '9',
                'values': '-1.09717334689780e-05 0.00000000000000e+00 '
                          '0.00000000000000e+00 0.00000000000000e+00 '
                          '8.33018468071379e-06 5.05042273434360e-05 '
                          '2.04328901326101e+03 4.48845003855228e+03 '
                          '4.76758517976390e+03',
                'units': 'cm-1'}}),
            # Begin must stay on the '(KM/mol)' variant: NWChem also prints
            # a bare 'projected intensities' block and a
            # 'projected intensities (debye/ang)2' one just before it.
            'VIBIR': dict(blocks=1, keys={'VIBIR': {
                'size': '9',
                'values_contain': '2.00108732044751e+01',
                'units': 'KM/Mole'}}),
            # 9 modes x 3 atoms x 3 cartesian components.
            'VIB': dict(blocks=1, keys={'VIB': {
                'size': '9 3 3',
                'columnlabels': 'X Y Z',
                'units': 'Angstrom'}}),
        },
    ),

    # -----------------------------------------------------------------
    # ORCA round 2 (the 15 parse types no fixture exercised).  Two real
    # bugs came out of writing these; both are fixed in orca.desc and
    # both are guarded below -- see orca-h2o-optfreq's [VIB] note and
    # orca-h2o-nmr's [ISOSHIELD][ANISOSHIELD] note.
    # -----------------------------------------------------------------
    dict(
        # RHF/STO-3G Opt Freq: the whole optimisation + vibration +
        # thermochemistry side of orca.desc in one job.
        name='orca-h2o-optfreq',
        desc='orca.desc',
        fixture='orca/h2o_optfreq.out',
        #  Captured before ai.orca could emit "! UseSym", so ORCA's
        #  ORBITAL ENERGIES block here has no Irrep column and
        #  orca.orbsym correctly emits nothing.  Emitting anything from
        #  this output would be the bug -- see orca-h2o-sym.
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck, so ORCA '
                                         'prints no Irrep column'},
        parse_args=('.', 'GeoVib', 'SCF', 'RHF', '0'),
        expect={
            'GEOMTRACE': dict(min_blocks=5, keys={'GEOMTRACE': {
                'size': '1 3 3',
                'rowlabels': '1-O 2-H 3-H',
                'values': '0.000000 0.000000 0.123868 0.000000 0.758080 '
                          '-0.511934 0.000000 -0.758080 -0.511934',
                'units': 'Angstrom'}}),
            # One entry, Frequency=all: TE keeps being overwritten and ends
            # up holding the converged energy while TEVEC accumulates the
            # trace (the combined-entry pattern orca.desc documents).
            'TE][TEVEC': dict(blocks=5, keys={
                'TE': {'values': '-74.965901192193', 'units': 'Hartree'},
                'TEVEC': {'values': '-74.965901192193'},
            }),
            'NNREPUL][ONEELEC][TWOELEC': dict(blocks=5, keys={
                'NNREPUL': {'values': '8.90649018320854', 'units': 'Hartree'},
                'ONEELEC': {'values': '-121.83412579918161'},
                'TWOELEC': {'values': '37.96173442378014'},
            }),
            # Lines=2 must take the Potential Energy line AND the Kinetic
            # Energy line that follows it; a Lines=1 would leave KE empty.
            'PE][KE': dict(blocks=5, keys={
                'PE': {'values': '-149.48450353024197', 'units': 'Hartree'},
                'KE': {'values': '74.51860233804906'},
            }),
            # Needs ai.orca's "%output Print[P_MOs] 1 end"; the fixture's
            # deck carries it.  Closed shell, so the BETA keys are
            # correctly absent -- see orca-oh-uhf for those.
            'MO][MOBETA][ORBENG][ORBENGBETA][ORBOCC][ORBOCCBETA][MOAOORDER': dict(
                keys={
                    'ORBENG': {'values': '-20.25158 -1.25755 -0.59386 '
                                         '-0.45973 -0.39262 0.58179 0.69267',
                               'units': 'Hartree'},
                    'ORBOCC': {'values': '2.00000 2.00000 2.00000 2.00000 '
                                         '2.00000 0.00000 0.00000',
                               'units': 'electrons'},
                    'MO': {'size': '7 7'},
                    #  Tells MoAoOrder::reorderToNative() this MO's columns
                    #  are in canonical (atom, l) order, not ORCA's own --
                    #  see CLAUDE.md's ORCA MOOrdering fault A note.
                    'MOAOORDER': {'values': 'angular-momentum'},
                }),
            'EGRAD][EGRADVEC': dict(blocks=4, keys={
                'EGRAD': {'values': '0.0000258219', 'units': 'Hartree/Bohr'},
                'EGRADVEC': {'size': '3 3',
                             'values': '-0.000000000 0.000000000 0.000016520 '
                                       '0.000000000 0.000011345 -0.000008260 '
                                       '-0.000000000 -0.000011345 '
                                       '-0.000008260'},
            }),
            # ORCA prints a.u.; orca.dipole converts to Debye.
            # -0.672453762 au * 2.541746 = -1.70924... -- pinned because a
            # dropped conversion would still look like a plausible number.
            'DIPOLE': dict(keys={'DIPOLE': {
                'rowlabels': 'X Y Z',
                'values': '0 0 -1.70924162734408',
                'units': 'Debye'}}),
            # Needs ai.orca's "%elprop Quadrupole true end".
            'QUADPOLE': dict(keys={'QUADPOLE': {
                'rowlabels': 'XX XY XZ YY YZ ZZ',
                'values': '-4.554279009 -0.000000000 0.000000000 '
                          '-3.334921215 -0.000000000 -3.822777869',
                'units': 'au'}}),
            'MULLIKEN][SPINMOM': dict(keys={'MULLIKEN': {
                'values': '-0.330530 0.165265 0.165265', 'units': 'e'}}),
            # ---------------------------------------------------------
            # REGRESSION GUARD, bug found by this suite on 2026-09-21
            # and fixed in orca.desc the same day.
            #
            # [VIBFREQ]'s End used to be `NORMAL MODES`.  eccejobmonitor
            # consumes the End-matching line as part of the block, so it
            # ate the very line [VIB]'s Begin needs -- and [VIB] could
            # therefore NEVER fire, on any ORCA job, ever.  Because
            # PropertyPanelDescriptor.xml gates the "Vibrational
            # Frequencies" panel on VIB and not on VIBFREQ, that meant
            # ORCA frequency jobs extracted correct frequencies and
            # still showed no vibration panel at all, with no error
            # anywhere.  Same End-line starvation family as the .desc
            # bugs in CLAUDE.md; mopac.desc's header warns about
            # exactly this and ORCA had it.
            #
            # The fix stops [VIBFREQ] on the dashes line that precedes
            # the header instead.  [VIB]'s own End had the identical
            # problem one step further down the chain (End=`IR
            # SPECTRUM` would have starved [VIBIR] the moment [VIB]
            # started firing -- [VIBIR] only looked healthy because
            # [VIB] never fired), so it stops on dashes too.
            #
            # All three are asserted together on purpose: they are
            # row-indexed against each other by NModePanel, so the
            # lengths must agree -- 9 = 3N for water, translations and
            # rotations included as zeros.
            # ---------------------------------------------------------
            'VIBFREQ': dict(keys={'VIBFREQ': {
                'size': '9',
                'values': '0.00 0.00 0.00 0.00 0.00 0.00 2169.82 4139.63 '
                          '4390.66',
                'units': 'cm-1'}}),
            'VIB': dict(blocks=1, keys={'VIB': {
                'size': '9 3 3',
                'rowlabels': '1 2 3',
                'columnlabels': 'X Y Z'}}),
            'VIBIR': dict(keys={'VIBIR': {
                'size': '9',
                'values': '0 0 0 0 0 0 7.24 44.27 29.93',
                'units': 'KM/Mole'}}),
            'PNTGRP][THERMOSIGMA': dict(keys={
                'PNTGRP': {'values': 'C2v'},
                # "Point Group:  C2v, Symmetry Number:   2"
                'THERMOSIGMA': {'values': '2', 'units': 'NA'}}),
            'EZEROPT': dict(keys={'EZEROPT': {'values': '0.02437665',
                                              'units': 'Hartree'}}),
            'ETHERM': dict(keys={'ETHERM': {'values': '-74.93869172',
                                            'units': 'Hartree'}}),
            'ENTHALPY': dict(keys={'ENTHALPY': {'values': '-74.93774751',
                                                'units': 'Hartree'}}),
            'ENTROPY': dict(keys={'ENTROPY': {'values': '0.02151523',
                                              'units': 'Hartree'}}),
            'EGIBBS': dict(keys={'EGIBBS': {'values': '-74.95926274',
                                            'units': 'Hartree'}}),
            # orca.deltae matches the SCF iteration line's own shape, so
            # it fires once per iteration across all five SCF runs.  The
            # last delivered block is the last iteration of the final SCF.
            'DELTAE': dict(min_blocks=20, keys={'DELTAE': {
                'units': 'Hartree'}}),
            'ETIME': dict(keys={'ETIME': {}}),
        },
    ),
    dict(
        # RHF/def2-SVP Freq with Raman requested ("%elprop Polar 1 end",
        # issue #173) -- the real run this feature was verified against.
        # No geometry optimisation, so this is also the regression guard
        # for [VIBIR]'s new End: with Raman on, the old End ("The first
        # frequency considered to be a vibration") would swallow the
        # whole RAMAN SPECTRUM block and starve [VIBRAM]'s Begin -- the
        # exact bug this fixture exists to catch. VIBFREQ/VIBIR are
        # asserted unchanged from the no-Raman shape (orca-h2o-optfreq)
        # to confirm the End change is a no-op without Raman, and
        # row-aligned against VIBRAM/VIBRAMDEPOL the same way.
        name='orca-h2o-freq-raman',
        desc='orca.desc',
        fixture='orca/h2o_freq_raman.out',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck, so ORCA '
                                         'prints no Irrep column'},
        parse_args=('.', 'Vibration', 'SCF', 'RHF', '0'),
        expect={
            # #282: static polarizability, XX XY XZ YY YZ ZZ in a.u.
            'POLARIZ': dict(keys={'POLARIZ': {
                'size': '6', 'rowlabels': 'XX XY XZ YY YZ ZZ',
                'values': '2.981242637 -0.000000000 -0.000000000 '
                          '6.794122713 0.000000000 4.973381822'}}),
            'VIBFREQ': dict(keys={'VIBFREQ': {
                'size': '9',
                'values': '0.00 0.00 0.00 0.00 0.00 0.00 1789.30 3978.84 '
                          '4068.57',
                'units': 'cm-1'}}),
            'VIB': dict(blocks=1, keys={'VIB': {
                'size': '9 3 3',
                'columnlabels': 'X Y Z'}}),
            'VIBIR': dict(keys={'VIBIR': {
                'size': '9',
                'values': '0 0 0 0 0 0 80.07 25.44 68.75',
                'units': 'KM/Mole'}}),
            'VIBRAM][VIBRAMDEPOL': dict(keys={
                'VIBRAM': {'size': '9',
                           'values': '0 0 0 0 0 0 5.573684 73.133864 '
                                     '36.306747',
                           'units': 'A**4/AMU'},
                'VIBRAMDEPOL': {'size': '9',
                                'values': '0 0 0 0 0 0 0.530134 0.169961 '
                                          '0.750000'},
            }),
        },
    ),
    # #471: the converged NEB-TS path (PATH SUMMARY FOR NEB-TS) as IRCCOORD /
    # IRCENERGY, 6 images; the interpolated TS row is not one of them.
    dict(
        name='orca-nebts-path',
        desc='orca.desc',
        fixture='orca/nebts.out',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck'},
        parse_args=('.', 'Transition State (NEB-TS)', 'SCF', 'RHF', '0'),
        expect={
            'IRCENERGY][IRCCOORD': dict(keys={
                'IRCCOORD': {'size': '6', 'values': '0 1 2 3 4 5'},
                'IRCENERGY': {'size': '6', 'values': '-92.34348 -92.27462 '
                              '-92.25214 -92.24605 -92.25656 -92.28429'}}),
        },
    ),
    dict(
        # A real ORCA 6.1.1 NEB-CI run of the same path (#471); its images are
        # read in orca_polar_neb_test.py from hcn_nebci_MEP_trj.xyz.
        name='orca-nebci-path',
        desc='orca.desc',
        fixture='orca/hcn_nebci.out',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck'},
        parse_args=('.', 'Transition State (NEB-CI)', 'SCF', 'RHF', '0'),
        expect={
            'IRCENERGY][IRCCOORD': dict(keys={
                'IRCENERGY': {'size': '6', 'values': '-92.34348 -92.27487 '
                              '-92.25260 -92.24604 -92.25596 -92.28429'}}),
        },
    ),
    dict(
        # CH4/def2-SVP Freq with Raman -- degenerate modes (7/8, 9/10,
        # 12/13/14 are triply/doubly degenerate). ORCA's RAMAN SPECTRUM
        # lists every degenerate mode individually (unlike MOPAC's
        # DESCRIPTION OF VIBRATIONS, which collapses them -- see
        # CLAUDE.md), so orca.vibram needs no special handling, but this
        # confirms VIBFREQ/VIBIR/VIBRAM/VIBRAMDEPOL all stay the same
        # length and row-aligned when modes repeat.
        name='orca-ch4-freq-raman',
        desc='orca.desc',
        fixture='orca/ch4_freq_raman.out',
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck, so ORCA '
                                         'prints no Irrep column'},
        parse_args=('.', 'Vibration', 'SCF', 'RHF', '0'),
        expect={
            'VIBFREQ': dict(keys={'VIBFREQ': {'size': '15'}}),
            'VIBIR': dict(keys={'VIBIR': {'size': '15'}}),
            'VIBRAM][VIBRAMDEPOL': dict(keys={
                'VIBRAM': {
                    'size': '15',
                    'values': '0 0 0 0 0 0 1.368828 1.368828 1.368828 '
                              '25.770659 25.770659 158.887950 71.936445 '
                              '71.936445 71.936445',
                    'units': 'A**4/AMU'},
                'VIBRAMDEPOL': {
                    'size': '15',
                    'values': '0 0 0 0 0 0 0.750000 0.750000 0.750000 '
                              '0.750000 0.750000 0.000000 0.750000 '
                              '0.750000 0.750000'},
            }),
        },
    ),
    dict(
        # UHF/STO-3G doublet: S2 and the beta-spin orbital path, neither
        # of which any closed-shell fixture can reach.
        name='orca-oh-uhf',
        desc='orca.desc',
        fixture='orca/oh_uhf.out',
        #  Captured before ai.orca could emit "! UseSym", so ORCA's
        #  ORBITAL ENERGIES block here has no Irrep column and
        #  orca.orbsym correctly emits nothing.  Emitting anything from
        #  this output would be the bug -- see orca-h2o-sym.
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck, so ORCA '
                                         'prints no Irrep column'},
        parse_args=('.', 'Energy', 'SCF', 'UHF', '1'),
        expect={
            'S2': dict(keys={'S2': {'values': '0.753262'}}),
            'MO][MOBETA][ORBENG][ORBENGBETA][ORBOCC][ORBOCCBETA][MOAOORDER': dict(
                blocks=1, keys={
                    'ORBENG': {'values': '-20.28571 -1.29219 -0.55098 '
                                         '-0.52456 -0.42967 0.62006'},
                    'ORBENGBETA': {'values': '-20.25724 -1.12820 -0.50287 '
                                             '-0.37779 0.36003 0.65576'},
                    # A doublet: 5 alpha, 4 beta, occupations 1.0 not 2.0.
                    'ORBOCC': {'values': '1.00000 1.00000 1.00000 1.00000 '
                                         '1.00000 0.00000',
                               'units': 'electrons'},
                    'ORBOCCBETA': {'values': '1.00000 1.00000 1.00000 '
                                             '1.00000 0.00000 0.00000'},
                    'MO': {'size': '6 6'},
                    'MOBETA': {'size': '6 6'},
                }),
            # For an open-shell job ORCA's MULLIKEN ATOMIC CHARGES table
            # grows a second column (the spin population):
            #     0 O :   -0.164453    1.069760
            # The charge is column 1; the spin population must NOT be
            # mistaken for a second atom's charge or for the charge
            # itself.  That mistake, in the mirror-image direction, is
            # the open-shell Gaussian bug this suite found the same day
            # (see g16-oh-uhf), so pin it here for ORCA too.
            'MULLIKEN][SPINMOM': dict(keys={'MULLIKEN': {
                'size': '2',
                'values': '-0.164453 0.164453',
                'units': 'e'},
                'SPINMOM': {'size': '2', 'values': '1.069760 -0.069760',
                            'units': 'e'}}),
            'DIPOLE': dict(keys={'DIPOLE': {
                'values': '0 0 1.2784905855448', 'units': 'Debye'}}),
            'QUADPOLE': dict(keys={'QUADPOLE': {
                'values': '-3.696669441 0.296906302 0.000000000 '
                          '-3.717599094 0.000000000 -3.087273634'}}),
            'TE][TEVEC': dict(blocks=1, keys={
                'TE': {'values': '-74.362669195155'}}),
        },
    ),
    dict(
        #  RHF/STO-3G geometry optimisation with CHELPG charges -- a deck
        #  ECCE can now GENERATE, unlike orca-h2o-nmr whose CHELPG was
        #  added by hand before &ChelpgToken existed (#88).
        #
        #  THE POINT OF THIS FIXTURE IS THE MULTI-BLOCK CASE. ORCA emits
        #  a CHELPG block on every optimisation cycle -- five here -- and
        #  the charges genuinely move as the geometry relaxes: O goes
        #  from -0.618127 in the first block to -0.566360 in the last.
        #  [ESPFIT] is Frequency=last, so what must survive is the
        #  CONVERGED geometry's charges. Pinning the last block's values
        #  is the assertion that it does: were the frequency ever changed
        #  to first, or the buffering to deliver the wrong block, the
        #  panel would show charges for an intermediate geometry -- a
        #  perfectly plausible set of numbers for the wrong structure,
        #  which is the failure mode this suite exists to catch.
        #
        #  Verified against ORCA 6.1.1, which also accepts CHELPG
        #  alongside Opt, Freq, NMR and DFT -- checked because the
        #  checkbox is offered for every runtype.
        name='orca-h2o-opt-chelpg',
        desc='orca.desc',
        fixture='orca/h2o_opt_chelpg.out',
        #  Captured before ai.orca could emit "! UseSym", so ORCA's
        #  ORBITAL ENERGIES block here has no Irrep column and
        #  orca.orbsym correctly emits nothing.  Emitting anything from
        #  this output would be the bug -- see orca-h2o-sym.
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck, so ORCA '
                                         'prints no Irrep column'},
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        expect={
            #  blocks= counts DELIVERED blocks, and Frequency=last
            #  buffers the other four away -- the golden file records
            #  begins=5 delivered=1 buffered_away=4, which is the real
            #  assertion that all five were seen and the last one won.
            'ESPFIT': dict(blocks=1, keys={
                'ESPFIT': {'size': '3', 'sum': 0.0,
                           'values': '-0.566360 0.283186 0.283175'}}),
        },
    ),
    dict(
        #  RHF/def2-SVP water with "! UseSym" -- the ONLY way ORCA emits
        #  orbital symmetry labels at all, and therefore the only way
        #  [ORBSYM][ORBSYMBETA] can ever fire.  Without the keyword the
        #  "ORBITAL ENERGIES" block has no Irrep column and the entry
        #  correctly produces nothing, which is why every other ORCA
        #  fixture here leaves it silent.
        #
        #  THE POINT OF THIS FIXTURE IS THE LENGTH.  ORCA truncates that
        #  block to the first ten virtuals unless asked for more, so this
        #  deck carries "Print[P_OrbEn] 2" exactly as ai.orca now emits
        #  it.  def2-SVP water has 24 basis functions; without the flag
        #  ORCA lists 16 of them, verified.  A 16-long ORBSYM against a
        #  24-long ORBENG is worse than no symmetry column, because
        #  MoPanel::fillTable() reverses the two vectors independently
        #  before indexing them by the same row -- it does not run out at
        #  the end, it shifts, and mislabels every row.  Pinning size=24
        #  here is the assertion that the print flag is still in the
        #  generated deck.
        name='orca-h2o-sym',
        desc='orca.desc',
        fixture='orca/h2o_sym.out',
        parse_args=('.', 'Energy', 'SCF', 'RHF', '0'),
        expect={
            'ORBSYM][ORBSYMBETA': dict(blocks=1, keys={
                'ORBSYM': {'size': '24',
                           'values': 'A1 A1 B2 A1 B1 A1 B2 B2 A1 A1 B1 '
                                     'B2 A1 A2 A1 B1 B2 B2 A1 B1 A2 A1 '
                                     'A1 B2'}}),
        },
    ),
    dict(
        #  REGRESSION GUARD, found live on a real job after the symmetry
        #  work shipped.  Cs, so the irreps are A' and A" -- and the
        #  double-prime character is the whole point.
        #
        #  orca.orbsym's label pattern allowed the apostrophe but not the
        #  double quote, so every A" row failed to match, left a hole in
        #  the vector, and the script's own completeness check then
        #  dropped the WHOLE property rather than emit a gappy one.  The
        #  result was correct symmetries for C2v water and nothing
        #  whatsoever for any Cs molecule, with no error anywhere.
        #
        #  orca-h2o-sym could never have caught it: C2v's labels are
        #  A1/A2/B1/B2, none of which carry a prime.  Any future symmetry
        #  work needs a fixture whose point group has primed labels.
        name='orca-hof-sym',
        desc='orca.desc',
        fixture='orca/hof_sym.out',
        parse_args=('.', 'Energy', 'SCF', 'RHF', '0'),
        expect={
            'ORBSYM][ORBSYMBETA': dict(blocks=1, keys={
                'ORBSYM': {'size': '33'}}),
        },
    ),
    dict(
        # RHF/STO-3G NMR CHELPG: the NMR shielding and ESP-charge entries.
        # This deck's CHELPG was added BY HAND, because when it was
        # captured ai.orca had no CHELPG path and ESPCHARGE could not be
        # reached from the GUI at all (#88). It can now: the Runtype
        # Details "CHELPG charges" checkbox drives &ChelpgToken, and
        # orca-h2o-opt-chelpg below is a fixture from a deck ECCE can
        # actually generate. Kept as-is -- it covers CHELPG alongside NMR,
        # which that one does not.
        name='orca-h2o-nmr',
        desc='orca.desc',
        fixture='orca/h2o_nmr_chelpg.out',
        #  Captured before ai.orca could emit "! UseSym", so ORCA's
        #  ORBITAL ENERGIES block here has no Irrep column and
        #  orca.orbsym correctly emits nothing.  Emitting anything from
        #  this output would be the bug -- see orca-h2o-sym.
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck, so ORCA '
                                         'prints no Irrep column'},
        parse_args=('.', 'Magnetic', 'SCF', 'RHF', '0'),
        expect={
            # ---------------------------------------------------------
            # REGRESSION GUARD, second bug found by this suite on
            # 2026-09-21 and fixed in orca.desc the same day, same
            # End-line starvation family as [VIB] above.
            #
            # [ISOSHIELD][ANISOSHIELD]'s Begin used to be `CHEMICAL
            # SHIELDING SUMMARY \(ppm\)`.  [SHIELDTENSOR]'s End is
            # `CHEMICAL SHIELDING SUMMARY`, and the End-matching line is
            # consumed by that block -- so this Begin could never match
            # and ORCA NMR jobs silently never produced ISOSHIELD or
            # ANISOSHIELD, while SHIELDTENSOR/SHIELDEIGVAL from the very
            # same section worked fine.
            #
            # Fixed by anchoring the Begin on the summary table's own
            # column header, which lies past [SHIELDTENSOR]'s End line.
            # Cross-check that the two entries agree: SHIELDEIGVAL's
            # three H eigenvalues average to ISOSHIELD's H value
            # ((27.026+30.232+43.780)/3 = 33.679).
            # ---------------------------------------------------------
            'ISOSHIELD][ANISOSHIELD': dict(blocks=1, keys={
                'ISOSHIELD': {'rowlabels': '0-O 1-H 2-H',
                              'values': '365.694 33.679 33.679',
                              'units': 'ppm'},
                'ANISOSHIELD': {'values': '4.029 15.151 15.151',
                                'units': 'ppm'},
            }),
            'SHIELDTENSOR][SHIELDEIGVAL': dict(blocks=1, keys={
                'SHIELDTENSOR': {
                    'size': '27',
                    'rowlabels': '0-O-XX 0-O-XY 0-O-XZ 0-O-YX 0-O-YY 0-O-YZ '
                                 '0-O-ZX 0-O-ZY 0-O-ZZ 1-H-XX 1-H-XY 1-H-XZ '
                                 '1-H-YX 1-H-YY 1-H-YZ 1-H-ZX 1-H-ZY 1-H-ZZ '
                                 '2-H-XX 2-H-XY 2-H-XZ 2-H-YX 2-H-YY 2-H-YZ '
                                 '2-H-ZX 2-H-ZY 2-H-ZZ',
                    'units': 'ppm'},
                'SHIELDEIGVAL': {
                    'size': '9',
                    'values': '363.670 365.032 368.379 27.026 30.232 43.780 '
                              '27.026 30.232 43.780',
                    'units': 'ppm'},
            }),
            'ESPFIT': dict(blocks=1, keys={'ESPFIT': {
                'size': '3',
                'values': '-0.618788 0.309403 0.309386',
                'units': 'e'}}),
        },
    ),

    # -----------------------------------------------------------------
    # MOPAC (issue #86).  Integrated 2026-09-21 with no regression
    # coverage at all; these are the first cases for it.  MOPAC is
    # semiempirical, so the energies are heats of formation in kcal/mol
    # and there is no basis set anywhere in the pipeline.
    # -----------------------------------------------------------------
    # Real PM7 1SCF EPS=78.4 water output; citation/banner prose trimmed.
    dict(
        name='mopac-h2o-cosmo',
        desc='mopac.desc',
        fixture='mopac/h2o_cosmo.out',
        parse_args=('.', 'Energy', 'SE', 'RPM7', '0'),
        expect={
            'SOLVMODEL': dict(blocks=1, keys={'SOLVMODEL': {
                'values': 'COSMO, ε = 78.4', 'units': 'NA'}}),
        },
    ),
    # #298: NH3 + dummy XX; MOPAC leaves it out of its tables, so the trace
    # has the four real atoms (the viewer maps them onto the non-dummy atoms).
    dict(
        name='mopac-nh3-dummy-opt',
        desc='mopac.desc',
        fixture='mopac/nh3x_dummy_opt.out',
        parse_args=('.', 'Geometry', 'SE', 'RPM7', '0'),
        expect={
            'GEOMTRACE': dict(blocks=2, keys={'GEOMTRACE': {
                'size': '1 4 3', 'rowlabels': '1-N 2-H 3-H 4-H'}}),
        },
    ),
    dict(
        # PM7 EF PRECISE geometry optimisation of methane.
        name='mopac-ch4-opt',
        desc='mopac.desc',
        fixture='mopac/ch4_opt.out',
        parse_args=('.', 'Geometry', 'SE', 'RPM7', '0'),
        expect={
            # A geometry job prints the "FINAL HEAT OF FORMATION" wording,
            # which is the only one mopac.energy emits TEVEC for (a FORCE
            # job's repeated non-final wording would otherwise make TEVEC
            # longer than GEOMTRACE -- see mopac-ch4-force below).
            # kcal/mol is the Energy converter's own base unit, so the
            # number must pass through unconverted.
            'TE][TEVEC][HFENERGY': dict(blocks=1, keys={
                'TE': {'values': '-14.40441', 'units': 'kcal/mol'},
                'TEVEC': {'values': '-14.40441', 'units': 'kcal/mol'},
                'HFENERGY': {'values': '-14.40441', 'units': 'kcal/mol'},
            }),
            # MOPAC prints no per-cycle geometry at ordinary verbosity, so
            # this trace is the input echo (4 decimals) plus the final
            # geometry (9 decimals) -- two frames, deliberately, and the
            # last one is what CalcMgr's "reuse the optimized geometry"
            # path reads.  Both table layouts must parse despite only one
            # Skip value being available for both (mopac.desc's note).
            'GEOMTRACE': dict(blocks=2, keys={'GEOMTRACE': {
                'size': '1 5 3',
                'rowlabels': '1-C 2-H 3-H 4-H 5-H',
                'values_contain': '0.626527549',
                'units': 'Angstrom'}}),
            # One block, two properties: MOPAC prints the dipole table
            # immediately after the charge table with no separator, which
            # is why they are a single combined entry.
            'MULLIKEN][DIPOLE': dict(blocks=1, keys={
                'MULLIKEN': {'values': '-0.603058 0.150764 0.150764 '
                                       '0.150764 0.150764',
                             'units': 'e'},
                'DIPOLE': {'rowlabels': 'X Y Z', 'units': 'Debye'},
            }),
            # Frequency=last: MOPAC prints the point group twice (before
            # and after optimisation) and the post-optimisation one wins.
            # PRECISE is what gets methane to real Td here; a loosely
            # converged run reports D2d, so this also guards the fixture.
            'PNTGRP': dict(keys={'PNTGRP': {'values': 'Td'}}),
            'IP': dict(keys={'IP': {'values': '13.727659', 'units': 'eV'}}),
            'ETIME': dict(keys={'ETIME': {}}),
        },
    ),
    dict(
        # ---------------------------------------------------------------
        # PM7 FORCE THERMO on METHANE, not water, on purpose.
        #
        # MOPAC's friendly "DESCRIPTION OF VIBRATIONS" section COLLAPSES
        # symmetry-degenerate modes: CH4 has 9 modes but only 4 distinct
        # frequencies, so sourcing VIBFREQ from there against a 9-mode
        # VIB silently misaligns the two, and NModePanel indexes VIBFREQ,
        # VIBSYM and VIB against each other row by row.  mopac.desc
        # therefore takes all three from the single NORMAL COORDINATE
        # ANALYSIS block, which lists every mode.
        #
        # This case pins the mode COUNT (9) and the degeneracy pattern
        # (2 x E, 3 x T2, 3 x T2, 1 x A1) so that cannot be reintroduced.
        # A C2v molecule such as water has no degeneracies and cannot
        # expose it at all -- which is exactly how it hid the first time.
        # ---------------------------------------------------------------
        name='mopac-ch4-force',
        desc='mopac.desc',
        fixture='mopac/ch4_force.out',
        parse_args=('.', 'Vibration', 'SE', 'RPM7', '0'),
        silent_ok={
            'MOPFORCEFRAME': 'Leaves the force orientation in a side file '
                             'for mopac.vib; no property.',
        },
        expect={
            'VIBFREQ][VIBSYM][VIB': dict(blocks=1, keys={
                'VIBFREQ': {
                    'size': '9',
                    'values': '1291.2 1291.2 1306.5 1306.5 1306.5 2689.9 '
                              '2689.9 2689.9 2813.7',
                    'units': 'cm-1'},
                # Four distinct frequencies, nine modes: the degeneracy
                # pattern itself.  If VIBFREQ ever came from DESCRIPTION
                # OF VIBRATIONS again it would have four rows here.
                'VIBSYM': {'size': '9',
                           'values': '1E 1E 1T2 1T2 1T2 2T2 2T2 2T2 1A1'},
                # 9 modes x 5 atoms x 3 Cartesian components: same mode
                # count as VIBFREQ/VIBSYM, structurally.
                'VIB': {'size': '9 5 3',
                        'rowlabels': '1 2 3 4 5',
                        'columnlabels': 'X Y Z',
                        'units': 'Angstrom'},
            }),
            # A FORCE-only run prints the SHORTER "HEAT OF FORMATION ="
            # wording (no "FINAL", KCALS/MOLE not KCAL/MOL), twice.  The
            # one entry's optional "FINAL " covers both wordings -- a
            # Vibration runtype would otherwise extract no energy at all.
            # TEVEC is deliberately NOT emitted for this wording, so that
            # len(TEVEC) can never exceed len(GEOMTRACE).
            'TE][TEVEC][HFENERGY': dict(blocks=2, keys={
                'TE': {'values': '-14.404414', 'units': 'kcal/mol'},
                'HFENERGY': {'values': '-14.404414'},
            }),
            'EZEROPT': dict(keys={'EZEROPT': {'values': '24.854',
                                              'units': 'kcal/mol'}}),
            'GEOMTRACE': dict(blocks=1, keys={'GEOMTRACE': {}}),
            'PNTGRP': dict(keys={'PNTGRP': {'values': 'Td'}}),
        },
    ),
    dict(
        # PM7 EF + a second OLDGEO FORCE data set in one file: what
        # ai.mopac writes for the GeoVib runtype, and the only shape in
        # which MOPAC can express "optimise then vibrate".
        name='mopac-ch4-geovib',
        desc='mopac.desc',
        fixture='mopac/ch4_geovib.out',
        parse_args=('.', 'GeoVib', 'SE', 'RPM7', '0'),
        silent_ok={
            'MOPFORCEFRAME': 'Leaves the force orientation in a side file '
                             'for mopac.vib; no property.',
        },
        expect={
            #  Thermochemistry.  THERMOTEMP is the load-bearing one:
            #  MOPAC prints 298 K first and then scans upward from
            #  200 K, so any "take the last stanza" reading would report
            #  the top of the scan as room temperature -- a set of
            #  perfectly plausible numbers for the wrong temperature,
            #  which is the failure this suite exists to catch.  Pinning
            #  298.00 is the assertion that the right stanza was chosen.
            #
            #  The values are hand-checked against this fixture's own
            #  TOT. line, "-14.404  2403.7949  8.6898  44.4894":
            #    ENTHALPY = -14.404 kcal/mol / 627.5094740631
            #    ENTROPY  = 44.4894 * 298.00 / 1000 / 627.5094740631
            #  ENTROPY is T*S, not S, because that is what ECCE's key
            #  holds -- its label is literally "Entropy Term (T·S)".
            #
            #  EGIBBS is absent by design, not by omission: MOPAC has no
            #  absolute energy, so H - T*S here would not mean what that
            #  key means for ORCA and Gaussian.
            #
            #  ETHERM IS NOT THE TABLE'S "ENTHALPY" COLUMN, and pinning
            #  it here is what stops it being "corrected" back to one.
            #  That column is the H(T)-H(0) correction, and its own
            #  footnote says "Hvib: Zero-point energy is not included" --
            #  using it would discard the ZPE and put a ~2 kcal/mol
            #  correction in the row where ORCA shows a total.
            #
            #  MOPAC's heat of formation already contains the zero-point
            #  and thermal terms (its manual: E_SCF = E_eq + E_zpe +
            #  E_vib + E_rot + E_tra + PV), so the internal energy is
            #  H.O.F. - RT.  The two values below differ by exactly
            #  RT = 1.987204259 * 298.00 / 1000 kcal/mol, which is ORCA's
            #  own "H = U + kB*T" seen from the other side.
            #  VIBIR must be exactly as long as VIBFREQ.  MOPAC's
            #  DESCRIPTION OF VIBRATIONS collapses degenerate modes --
            #  four stanzas for CH4's nine modes -- and mopac.vibir
            #  expands them back out; a short vector would silently
            #  misalign the spectrum against the frequencies.
            #
            #  Its presence here is also the regression guard for the
            #  End that had to be an alternation: ending only on the
            #  force-constant table header swallowed the thermochemistry
            #  entry's Begin on this very fixture, so if VIBIR appears
            #  and the thermochemistry below does not, the End has drifted
            #  too far again.
            'VIBIR': dict(blocks=1, keys={'VIBIR': {'size': '9'}}),
            'ENTHALPY][ETHERM][ENTROPY][HEATCAP][THERMOTEMP': dict(
                blocks=1, keys={
                    'ENTHALPY': {'values': '-0.022954235107774',
                                 'units': 'Hartree'},
                    'ETHERM': {'values': '-0.0238979449538543',
                               'units': 'Hartree'},
                    'THERMOTEMP': {'values': '298.00', 'units': 'Kelvin'},
                    'HEATCAP': {'values': '8.6898',
                                'units': 'cal/(K*mol)'},
                }),
            # Three energy matches (one FINAL from the optimisation, two
            # non-FINAL from the FORCE data set) but only ONE TEVEC
            # frame, against three GEOMTRACE frames: the invariant
            # mopac.desc relies on to keep the Geometry Trace plot from
            # having more points than the trace has frames (which would
            # drive GTStepCmd into PropTSVecTable::value()'s
            # out-of-bounds path).
            'TE][TEVEC][HFENERGY': dict(blocks=3, keys={
                'TE': {'values': '-14.404414'},
                'HFENERGY': {'values': '-14.404414'},
            }),
            'GEOMTRACE': dict(blocks=3, keys={'GEOMTRACE': {
                'size': '1 5 3',
                'units': 'Angstrom'}}),
            # Both data sets' vibrational output is in one file; the
            # second data set is the one with the NORMAL COORDINATE
            # ANALYSIS block, and Frequency=last picks it.
            'VIBFREQ][VIBSYM][VIB': dict(blocks=1, keys={
                'VIBFREQ': {'size': '9'},
                'VIBSYM': {'size': '9'},
                'VIB': {'size': '9 5 3'},
            }),
            'EZEROPT': dict(keys={'EZEROPT': {'units': 'kcal/mol'}}),
            'MULLIKEN][DIPOLE': dict(blocks=1, keys={'MULLIKEN': {}}),
            'PNTGRP': dict(keys={'PNTGRP': {'values': 'Td'}}),
            'IP': dict(keys={'IP': {'values': '13.727659'}}),
        },
    ),
    dict(
        # PM7 1SCF GRADIENTS -- the only runtype that produces MOPAC's
        # PARAMETER/ATOM/TYPE gradient table, and so the only one that
        # can exercise [EGRADVEC].
        name='mopac-h2o-grad',
        desc='mopac.desc',
        fixture='mopac/h2o_grad.out',
        parse_args=('.', 'Gradient', 'SE', 'RPM7', '0'),
        expect={
            # MOPAC prints kcal/mol per Angstrom; ECCE wants Hartree/Bohr.
            # Pinned at full precision because a dropped or doubled
            # conversion still yields a plausible-looking gradient:
            # -1.252503 kcal/(mol A) * 0.001593601451 * 0.52917725 =
            # -0.0010562327 Hartree/Bohr.
            'EGRADVEC': dict(blocks=1, keys={'EGRADVEC': {
                'size': '3 3',
                'columnlabels': 'X Y Z',
                'values': '-0.0010562327 0.0000000000 -0.0026106831 '
                          '0.0007823575 0.0000000000 0.0018591557 '
                          '0.0002738752 0.0000000000 0.0007515265',
                'units': 'Hartree/Bohr'}}),
            'TE][TEVEC][HFENERGY': dict(keys={
                'TE': {'values': '-57.78812', 'units': 'kcal/mol'},
                'TEVEC': {'values': '-57.78812'},
            }),
            'MULLIKEN][DIPOLE': dict(blocks=1, keys={
                'MULLIKEN': {'values': '-0.645579 0.323084 0.322495',
                             'units': 'e'},
                # A real, non-zero dipole (water, unlike methane), so the
                # X/Y/Z row split is actually exercised.
                'DIPOLE': {'values': '1.690 -0.000 1.315',
                           'rowlabels': 'X Y Z',
                           'units': 'Debye'},
            }),
            'PNTGRP': dict(keys={'PNTGRP': {'values': 'C2v'}}),
            'IP': dict(keys={'IP': {'values': '12.092724', 'units': 'eV'}}),
        },
    ),
    dict(
        # PM7 ESP 1SCF water (#272).  The ESP table is a second charge
        # table after the Mulliken-style one; the MULLIKEN entry must
        # still see only its own.
        name='mopac-h2o-esp',
        desc='mopac.desc',
        fixture='mopac/h2o_esp.out',
        parse_args=('.', 'Energy', 'SE', 'RPM7', '0'),
        expect={
            'ESPFIT': dict(blocks=1, keys={'ESPFIT': {
                'size': '3', 'sum': 0.0,
                'values': '-0.5889 0.2944 0.2944', 'units': 'e'}}),
            'MULLIKEN][DIPOLE': dict(blocks=1, keys={'MULLIKEN': {
                'values': '-0.645360 0.322680 0.322680'}}),
        },
    ),
    dict(
        # PM7 UHF 1SCF DOUBLET methyl radical: the open-shell path.
        # MOPAC's charge table has the same shape open- or closed-shell
        # (no spin-density column, unlike Gaussian's and ORCA's), so the
        # value list must be one entry per atom and nothing else -- the
        # guard for the open-shell-charge-table bug family (#80,
        # g16-oh-uhf, orca-oh-uhf).
        name='mopac-ch3-uhf',
        desc='mopac.desc',
        fixture='mopac/ch3_uhf.out',
        parse_args=('.', 'Energy', 'SE', 'UPM7', '1'),
        expect={
            'MULLIKEN][DIPOLE': dict(blocks=1, keys={'MULLIKEN': {
                'size': '4',
                'values': '-0.411272 0.137160 0.137056 0.137056',
                'units': 'e'}}),
            'TE][TEVEC][HFENERGY': dict(keys={
                'TE': {'values': '28.40785', 'units': 'kcal/mol'},
                'HFENERGY': {'values': '28.40785'},
            }),
            'PNTGRP': dict(keys={'PNTGRP': {'values': 'D3h'}}),
            'IP': dict(keys={'IP': {'values': '9.910583', 'units': 'eV'}}),
            'GEOMTRACE': dict(blocks=2, keys={'GEOMTRACE': {
                'size': '1 4 3'}}),
            'ETIME': dict(keys={'ETIME': {}}),
        },
    ),
    # -----------------------------------------------------------------
    # Quantum ESPRESSO (pw.x), phase 1.  Integrated 2026-09-21 against
    # the real Debian quantum-espresso 6.7-3+b1 binary; these are the
    # first cases for it.  QE is a PLANE-WAVE code, so there is no basis
    # set anywhere in the pipeline (needsBasis="false"), periodicity is
    # mandatory, and every fixture deck below was GENERATED BY ai.qe
    # itself from a real .param/.frag pair and then run to completion
    # ("JOB DONE.") -- so these cases exercise the input generator and
    # the parsers together, not just the parsers.
    #
    # pw.x prints its energies in RYDBERG, and EnergyConverter
    # (src/util/units/EnergyConverter.C) has no Rydberg entry at all, so
    # every energy below is converted to Hartree (x 0.5) by the parser
    # scripts.  The values are pinned at full precision because a
    # dropped or doubled conversion still yields a plausible-looking
    # energy -- exactly the shape of the MOPAC gradient-unit assertion.
    # -----------------------------------------------------------------
    dict(
        # Bulk silicon, primitive fcc cell, 4x4x4 Monkhorst-Pack,
        # occupations='fixed', tprnfor and tstress both on.  This is the
        # reference periodic case: a real crystal with a real k-point
        # grid.
        name='qe-si-scf',
        desc='qe.desc',
        fixture='qe/si_scf.pwout',
        parse_args=('.', 'Energy', 'PW', 'PW', '0'),
        expect={
            'VERSION': dict(keys={'VERSION': {'values': 'PWSCF 6.7MaX'}}),
            # -22.82339475 Ry / 2 = -11.411697375 Hartree.  The '!' prefix
            # is the only thing distinguishing this line from the
            # per-iteration ones, which is why [TE] is anchored ^! and
            # [EWVEC] is anchored ^\s+ -- see qe.desc.
            'TE][GEOMTRACE][LATTICEVEC][TEVEC': dict(blocks=1, keys={
                'TE': {'values': '-11.411697375', 'units': 'Hartree'}}),
            #  tstress was on, so pw.x printed the tensor -- and until
            #  qe.stress existed nothing read it back, making the Runtype
            #  Details "Stress" checkbox a dead control (ORCA CHELPG, #88).
            'STRESS][PRESSURE][STRESSVEC': dict(blocks=1, keys={
                'STRESS': {'size': '9', 'units': 'kbar'},
                'PRESSURE': {'size': '1', 'units': 'kbar'}}),
            # Four SCF iterations printed an energy before convergence
            # (the fifth, converged one carries the '!' and belongs to
            # [TE]).  EWVEC, not TEVEC: TEVEC is indexed by Geometry Step
            # and an scf run has no GEOMTRACE for it to be indexed
            # against (CLAUDE.md's len(TEVEC) <= len(GEOMTRACE) rule).
            'EWVEC': dict(blocks=4, keys={
                'EWVEC': {'values': '-11.41169429', 'units': 'Hartree'}}),
            # One per iteration plus one more printed immediately after
            # the converged energy -- five in total.  That last one is
            # only reachable because [TE] uses Lines=1 and so releases
            # the block instead of swallowing it; an End= there would
            # starve this entry permanently (the ORCA VIBFREQ/VIB shape).
            'DELTAE': dict(blocks=5, keys={
                'DELTAE': {'values': '4e-07', 'units': 'Hartree'}}),
            # Silicon's forces are zero by symmetry, which is the point
            # of also having the water case below: this pins the SHAPE
            # (2 atoms x 3), the water case pins the conversion.
            'EGRADVEC': dict(blocks=1, keys={'EGRADVEC': {
                'size': '2 3',
                'rowlabels': '1 2',
                'columnlabels': 'X Y Z',
                'units': 'Hartree/Bohr'}}),
            # One line, two properties: pw.x puts the CPU and the wall
            # time on the same "PWSCF : ...s CPU ...s WALL" row.
            'CPUSEC][ETIME': dict(blocks=1, keys={
                'CPUSEC': {}, 'ETIME': {}}),
        },
    ),
    dict(
        # Water in a 10 Angstrom cubic box at the gamma point.  Two
        # species (so ATOMIC_SPECIES has two rows and two different
        # pseudopotential files were resolved from pseudo_dir), and
        # NON-ZERO forces, which is what actually pins qe.egradvec's
        # sign flip and Ry/bohr -> Hartree/bohr conversion.
        name='qe-h2o-gamma',
        desc='qe.desc',
        fixture='qe/h2o_gamma.pwout',
        parse_args=('.', 'Energy', 'PW', 'PW', '0'),
        expect={
            'VERSION': dict(keys={'VERSION': {'values': 'PWSCF 6.7MaX'}}),
            'TE][GEOMTRACE][LATTICEVEC][TEVEC': dict(blocks=1, keys={
                'TE': {'values': '-21.985236255', 'units': 'Hartree'}}),
            # pw.x prints FORCES; EGRADVEC is a GRADIENT, so the whole
            # conversion is a multiply by -0.5 (sign flip for
            # force -> gradient, times 0.5 for Ry -> Hartree).  Pinned at
            # full precision: with the sign flip dropped, or the factor
            # left at 1.0, or applied twice, the numbers still look like
            # a perfectly ordinary water gradient.
            #   O z: -0.04591947 Ry/bohr force -> +0.0229597350 Ha/bohr
            #   H x: +0.02957214 Ry/bohr force -> -0.0147860700 Ha/bohr
            'EGRADVEC': dict(blocks=1, keys={'EGRADVEC': {
                'size': '3 3',
                'rowlabels': '1 2 3',
                'columnlabels': 'X Y Z',
                'values': '0.0000000000 0.0000000000 0.0229597350 '
                          '-0.0147860700 0.0000000000 -0.0114798700 '
                          '0.0147860700 0.0000000000 -0.0114798700',
                'units': 'Hartree/Bohr'}}),
            'EWVEC': dict(blocks=9, keys={'EWVEC': {'units': 'Hartree'}}),
            'DELTAE': dict(blocks=10, keys={'DELTAE': {'units': 'Hartree'}}),
            'CPUSEC][ETIME': dict(blocks=1, keys={
                'CPUSEC': {}, 'ETIME': {}}),
        },
    ),
    dict(
        # SCF and bands run of silicon in one output, as the job script
        # joins them (#153); values are checked in qe_bands_test.py.
        name='qe-si-bands',
        desc='qe.desc',
        fixture='qe/si_bands.pwout',
        parse_args=('.', 'Energy', 'PW', 'PW', '0'),
        expect={
            'BANDPATH][BANDS][BANDSBETA][BANDFILL][BANDFILLBETA][BANDGAP': dict(blocks=1, keys={
                'BANDS': {'size': '51 8', 'units': 'eV'},
                'BANDPATH': {'size': '51 4', 'units': 'NA'},
                'BANDFILL': {'values': '4'},
                'BANDGAP': {'units': 'eV'}}),
            'KPOINTS': dict(blocks=1, keys={'KPOINTS': {'size': '8 4'}}),
            'KEIGEN][EFERMI': dict(blocks=1, keys={'KEIGEN': {'size': '8 4', 'units': 'eV'}}),
        },
    ),
    dict(
        # SCF and density of states run of silicon in one output (#153);
        # values are checked against dos.x in qe_dos_test.py.
        name='qe-si-dos',
        desc='qe.desc',
        fixture='qe/si_dos.pwout',
        parse_args=('.', 'Energy', 'PW', 'PW', '0'),
        expect={
            'DOS][DOSALPHA][DOSBETA][VALENCETOP][CONDUCTIONBOTTOM': dict(blocks=1, keys={
                'DOS': {}}),
        },
    ),
    dict(
        # fcc ALUMINIUM -- a METAL, with occupations='smearing' and
        # Marzari-Vanderbilt smearing.  docs/QE_ROADMAP.md section 7
        # calls for this explicitly: QE's output differs between a metal
        # and an insulator (a metal prints "the Fermi energy is ...", a
        # "smearing contrib. (-TS)" term and no "highest occupied
        # level"), and testing only insulators is the same mistake as
        # testing MOPAC frequencies only on water.  It confirms none of
        # the extra metal-only lines collide with any Begin here.
        #
        # Also the only fixture with tstress on AND a non-zero pressure,
        # so it is the one that would notice if a stress entry were ever
        # added and started starving a neighbour.
        name='qe-al-smear',
        desc='qe.desc',
        fixture='qe/al_smear.pwout',
        parse_args=('.', 'Energy', 'PW', 'PW', '0'),
        expect={
            'VERSION': dict(keys={'VERSION': {'values': 'PWSCF 6.7MaX'}}),
            'TE][GEOMTRACE][LATTICEVEC][TEVEC': dict(blocks=1, keys={
                'TE': {'values': '-19.740479745', 'units': 'Hartree'}}),
            'EWVEC': dict(blocks=2, keys={'EWVEC': {'units': 'Hartree'}}),
            'DELTAE': dict(blocks=3, keys={'DELTAE': {'units': 'Hartree'}}),
            'EGRADVEC': dict(blocks=1, keys={'EGRADVEC': {
                'size': '1 3',
                'units': 'Hartree/Bohr'}}),
            'CPUSEC][ETIME': dict(blocks=1, keys={
                'CPUSEC': {}, 'ETIME': {}}),
        },
    ),
    # #706: h2o_relax with the second SCF not converging (derived, see
    # fixtures/README.md).
    dict(
        name='qe-h2o-relax-scf-failed',
        desc='qe.desc',
        fixture='qe/h2o_relax_scf_failed.pwout',
        parse_args=('.', 'GeomOpt', 'PW', 'PW', '0'),
        silent_ok={
            'GEOMTRACE': 'Stashed; qe.energy publishes it with the energy.',
            'LATTICEVEC': 'Stashed; qe.energy publishes it with the energy.'},
        expect={
            'SCFITERVEC][SCFCONVVEC': dict(blocks=4, keys={
                'SCFITERVEC': {'units': 'NA'},
                'SCFCONVVEC': {'units': 'NA'}}),
        },
    ),
    dict(
        #  The only QE fixture that is an OPTIMISATION rather than a single
        #  point, and therefore the only one that exercises [GEOMTRACE].
        #
        #  Like its siblings, the deck was GENERATED BY ai.qe (with
        #  RunType: Geometry) and then run to completion by the real
        #  pw.x 6.7 on this machine -- so this case exercises the whole
        #  chain: the Geometry runtype reaching calculation='relax', the
        #  &IONS namelist an scf run must not have, forc_conv_thr and
        #  nstep from the runtype dialog's keys, pw.x accepting all of it,
        #  and qe.desc reading the trajectory back.
        #
        #  4 ATOMIC_POSITIONS blocks: 3 BFGS steps plus the duplicate
        #  printed inside "Begin final coordinates". The duplicate is
        #  harmless for animation (the last frame simply repeats) and is
        #  asserted so that a future QE version dropping it is noticed
        #  rather than silently absorbed.
        name='qe-h2o-relax',
        desc='qe.desc',
        fixture='qe/h2o_relax.pwout',
        parse_args=('.', 'GeomOpt', 'PW', 'PW', '0'),
        silent_ok={
            'GEOMTRACE': 'Stashed; qe.energy publishes it with the energy.',
            'LATTICEVEC': 'Stashed; qe.energy publishes it with the energy.'},
        expect={
            'SCFITERVEC][SCFCONVVEC': dict(blocks=4, keys={
                'SCFITERVEC': {'values': '3', 'units': 'NA'},
                'SCFCONVVEC': {'values': '1', 'units': 'NA'}}),
            'VERSION': dict(keys={'VERSION': {'values': 'PWSCF 6.7MaX'}}),
            #  4 energies, 4 blocks: 3 frames, each with the next energy
            #  (the last block repeats the final geometry, no SCF follows).
            'TE][GEOMTRACE][LATTICEVEC][TEVEC': dict(blocks=4, keys={
                'GEOMTRACE': {'size': '1 3 3', 'units': 'Angstrom'},
                'TEVEC': {'values': '-21.98593035', 'units': 'Hartree'}}),
        },
    ),
    dict(
        #  Born-Oppenheimer molecular dynamics (calculation='md'): two
        #  silicon atoms, 5 steps, Berendsen thermostat at 600 K, deck
        #  generated by ai.qe (RunType: Dynamics).  pw.x prints 5
        #  ATOMIC_POSITIONS blocks and 5 "kinetic energy / temperature /
        #  Ekin + Etot" triplets, so the step vectors are as long as the
        #  trace.  The expected numbers are the last triplet of the
        #  fixture: 610.16257779 K and Ekin + Etot = -22.64029090 Ry.
        name='qe-si-md',
        desc='qe.desc',
        fixture='qe/si_md.pwout',
        parse_args=('.', 'Dynamics', 'PW', 'PW', '0'),
        expect={
            'GEOMTRACE': dict(blocks=5, keys={'GEOMTRACE': {
                'size': '1 2 3', 'units': 'Angstrom'}}),
            'TEVEC][KEVEC][PEVEC][TEMPVEC': dict(blocks=5, keys={
                'TEMPVEC': {'values': '610.16257779', 'units': 'Kelvin'},
                'TEVEC': {'values': '-11.32014545', 'units': 'Hartree'},
                'KEVEC': {'units': 'Hartree'},
                'PEVEC': {'units': 'Hartree'}}),
        },
    ),
    dict(
        #  DFT+U (the lda_plus_u form pw.x 6.7 needs), NiO, U = 4 eV on Ni.
        #  "Hubbard energy = 0.04600653 Ry" is half that in Hartree.
        name='qe-nio-hubbard',
        desc='qe.desc',
        fixture='qe/nio_u.pwout',
        parse_args=('.', 'Energy', 'PW', 'PW', '0'),
        expect={
            'EHUBBARD': dict(blocks=1, keys={
                'EHUBBARD': {'values': '0.023003265', 'units': 'Hartree'}}),
            #  The "magn:" column of the fixture, Ni then O.
            'SPHERESPIN': dict(blocks=1, keys={
                'SPHERESPIN': {'size': '2', 'values': '1.6572 0.3197'}}),
        },
    ),
    dict(
        #  Ferromagnetic iron, one atom: the moment in the sphere (2.2716)
        #  differs from the total magnetization of the cell (2.21).
        name='qe-fe-site-moment',
        desc='qe.desc',
        fixture='qe/spin/fe_scf.pwout',
        parse_args=('.', 'Energy', 'PW', 'PW', '0'),
        expect={
            'SPHERESPIN': dict(blocks=1, keys={
                'SPHERESPIN': {'size': '1', 'values': '2.2716'}}),
        },
    ),
    dict(
        #  Antiferromagnetic chromium, two atoms with the species labels Cr1
        #  and Cr2; deck generated by ai.qe.  Values: the "magn:" column.
        name='qe-cr-antiferromagnetic',
        desc='qe.desc',
        fixture='qe/spin/cr2_afm.pwout',
        parse_args=('.', 'Energy', 'PW', 'PW', '0'),
        expect={
            'SPHERESPIN': dict(blocks=1, keys={
                'SPHERESPIN': {'size': '2', 'values': '1.2117 -1.2119'}}),
        },
    ),
    dict(
        #  Two hydrogen atoms 1.9 Angstrom apart, opposite starting spins,
        #  relaxed to the molecule: the moments (0.4577 in the first step)
        #  vanish, and the table of the last SCF cycle is the one kept.
        name='qe-h2-afm-relax',
        desc='qe.desc',
        fixture='qe/spin/h2_afm_relax.pwout',
        parse_args=('.', 'Geometry', 'PW', 'PW', '0'),
        silent_ok={
            'GEOMTRACE': 'Stashed; qe.energy publishes it with the energy.'},
        expect={
            'SPHERESPIN': dict(blocks=14, keys={
                'SPHERESPIN': {'size': '2', 'values': '0.0000 -0.0000'}}),
        },
    ),
    dict(
        #  Grimme D3 (zero damping), two argon atoms.
        name='qe-ar2-d3',
        desc='qe.desc',
        fixture='qe/ar2_d3.pwout',
        parse_args=('.', 'Energy', 'PW', 'PW', '0'),
        expect={
            'EDISP': dict(blocks=1, keys={
                'EDISP': {'values': '-0.000411165', 'units': 'Hartree'}}),
        },
    ),
    dict(
        #  XDM prints its own label ("Dispersion XDM Correction").
        name='qe-co-xdm',
        desc='qe.desc',
        fixture='qe/co_xdm.pwout',
        parse_args=('.', 'Energy', 'PW', 'PW', '0'),
        expect={
            'EDISP': dict(blocks=1, keys={
                'EDISP': {'values': '-0.00042627', 'units': 'Hartree'}}),
        },
    ),
    # -----------------------------------------------------------------
    # GROMACS (mdrun .log).  GROUNDWORK ONLY -- there is no GROMACS.edml,
    # so no calculation can be created for this code and none of this is
    # reachable from the GUI.  It is here because the monitoring half of
    # a GROMACS integration can be built and verified independently of
    # the topology/force-field question that dominates the rest of it;
    # see docs/GROMACS_ROADMAP.md.
    #
    # Both fixtures are real GROMACS 2025.2 runs performed on this
    # machine (221 SPC waters, OPLS-AA, PME), with their .mdp and .top
    # checked in beside them.
    # -----------------------------------------------------------------
    dict(
        #  Steepest-descents minimisation, converged in 5 steps.
        #  5 step headers, 5 energy blocks, so all 5 are real steps --
        #  a minimisation prints no AVERAGES summary.
        #
        #  One header/value pair per block, so "Total Energy" does not
        #  exist and gromacs.energy falls back to "Potential". Pinning
        #  the value pins that fallback: an earlier version of the parser
        #  returned Potential for DYNAMICS runs too, where Total Energy
        #  does exist and is what was wanted.
        name='gromacs-water-em',
        desc='gromacs.desc',
        fixture='gromacs/water_em.log',
        parse_args=('.', 'Energy', 'MD', 'OPLS', '0'),
        expect={
            #  A minimisation prints no pressure column at all, so
            #  PRESSURE is absent here by design -- the parser guards on
            #  the term being present rather than emitting an empty one.
            'TE][TEVEC][PRESSURE][MDPEVEC][MDKEVEC][MDVOLVEC][MDDENSVEC': dict(blocks=5, keys={
                'TE': {'values': '-8.19803e+03', 'units': 'kJoule/Mole'},
                'TEVEC': {'units': 'kJoule/Mole'},
                'MDPEVEC': {'units': 'kJoule/Mole'}}),
            #  "Maximum force     =  5.3351556e+02 on atom 74", read off the
            #  end of the fixture by hand.
            'FMAX': dict(blocks=1, keys={
                'FMAX': {'values': '5.3351556e+02', 'units': 'kJ/mol/nm'}}),
        },
    ),
    dict(
        #  500-step NVT run, v-rescale thermostat.
        #
        #  6 step headers but SEVEN energy blocks: the extra one is the
        #  end-of-run AVERAGES summary, which carries the identical
        #  "Energies (kJ/mol)" marker and would be parsed as one more
        #  step if the .desc anchored there. blocks=6 is the assertion
        #  that it does not -- an average over the whole run appearing as
        #  a final point on an energy-vs-step plot is exactly the kind of
        #  plausible-looking wrong answer this suite exists to catch.
        #
        #  Two header/value pairs per block here, so "Total Energy" is
        #  present and must win over "Potential".
        name='gromacs-water-md',
        desc='gromacs.desc',
        fixture='gromacs/water_md.log',
        parse_args=('.', 'Dynamics', 'MD', 'OPLS', '0'),
        expect={
            #  TE is overwriting, so after the last block it holds the
            #  LAST STEP's Total Energy, -7.11568e+03. The AVERAGES
            #  summary's Total Energy is -7.36020e+03. Pinning this value
            #  is the assertion that the summary was excluded -- if the
            #  [NULL] suppressor ever stops swallowing it, TE lands on
            #  the run average and this fails loudly instead of quietly
            #  reporting a plausible wrong number.
            'TE][TEVEC][PRESSURE][MDPEVEC][MDKEVEC][MDVOLVEC][MDDENSVEC': dict(blocks=6, keys={
                'TE': {'values': '-7.11568e+03', 'units': 'kJoule/Mole'},
                'TEVEC': {'units': 'kJoule/Mole'},
                #  Same argument as TE: the LAST STEP's pressure, not the
                #  averages block's. Units must be one PressureConverter
                #  knows -- it throws on anything else.
                'PRESSURE': {'values': '-2.13868e+03', 'units': 'Bar'},
                'MDKEVEC': {'units': 'kJoule/Mole'}}),
            #  The AVERAGES block, read off the fixture by hand (lines
            #  524-528): these are the run averages, not the last step's.
            'MDPEAVG][MDKEAVG][MDTEAVG][MDTEMPAVG][MDPRESAVG][MDVOLAVG]'
            '[MDDENSAVG': dict(blocks=1, keys={
                'MDPEAVG': {'values': '-8.68093e+03', 'units': 'kJoule/Mole'},
                'MDKEAVG': {'values': '1.32073e+03', 'units': 'kJoule/Mole'},
                'MDTEAVG': {'values': '-7.36020e+03', 'units': 'kJoule/Mole'},
                'MDTEMPAVG': {'values': '2.40132e+02', 'units': 'Kelvin'},
                'MDPRESAVG': {'values': '-2.19113e+03', 'units': 'Bar'}}),
        },
    ),
    dict(
        #  A GROMACS Prepare (Trp-cage, dodecahedron, 0.15 M): the two
        #  ECCE-PREPARE result lines gensub writes.  Every key comes out of
        #  the one call (the script is found by the first key only).
        name='gromacs-prepare',
        desc='gromacs.desc',
        fixture='gromacs/prepare.gmxlog',
        parse_args=('.', 'Prepare', 'MD', 'AMBER', '0'),
        expect={
            'NATOMS][NRESIDUES][NWATERS][NIONSPOS][NIONSNEG][SYSCHARGE0]'
            '[SYSCHARGE][BOXA][BOXB][BOXC][BOXALPHA][BOXBETA][BOXGAMMA':
                dict(blocks=1, keys={
                    'NATOMS': {'values': '5913', 'units': 'NA'},
                    'NRESIDUES': {'values': '20'},
                    'NWATERS': {'values': '1866'},
                    'NIONSPOS': {'values': '5'},
                    'NIONSNEG': {'values': '6'},
                    'SYSCHARGE0': {'values': '1.000000'},
                    'SYSCHARGE': {'values': '0'},
                    'BOXA': {'values': '4.392', 'units': 'nm'},
                    'BOXALPHA': {'values': '60.00', 'units': 'Degree'},
                    'BOXGAMMA': {'values': '90.00', 'units': 'Degree'}}),
        },
    ),
    dict(
        #  Variable-cell relaxation of silicon, started from a cell
        #  compressed to 2.60 A so the optimiser has work to do. The only
        #  fixture exercising [LATTICEVEC], and the only one where the
        #  BOX CHANGES between steps.
        #
        #  GEOMTRACE and LATTICEVEC must have the SAME number of blocks:
        #  GTStepCmd assigns both by the same step index, so a cell
        #  vector shorter than the geometry trace means later frames draw
        #  the wrong box, and a longer one runs off the end. In vc-relax
        #  output the two blocks are adjacent, which also makes this the
        #  fixture that would catch [LATTICEVEC]'s End swallowing
        #  [GEOMTRACE]'s Begin.
        name='qe-si-vcrelax',
        desc='qe.desc',
        fixture='qe/si_vcrelax.pwout',
        parse_args=('.', 'GeomOpt', 'PW', 'PW', '0'),
        silent_ok={
            'GEOMTRACE': 'Stashed; qe.energy publishes it with the energy.',
            'LATTICEVEC': 'Stashed; qe.energy publishes it with the energy.'},
        expect={
            'TE][GEOMTRACE][LATTICEVEC][TEVEC': dict(blocks=6, keys={
                'GEOMTRACE': {'size': '1 2 3', 'units': 'Angstrom'},
                'LATTICEVEC': {'size': '1 3 3', 'units': 'Angstrom'},
                'TEVEC': {'units': 'Hartree'}}),
            #  Six stress blocks, one per vc-relax step. Both keys come
            #  from every one of them; STRESS and PRESSURE overwrite, so
            #  what survives is the converged cell's.
            'STRESS][PRESSURE][STRESSVEC': dict(blocks=6, keys={
                'STRESS': {'size': '9', 'units': 'kbar'},
                'PRESSURE': {'size': '1', 'units': 'kbar'}}),
        },
    ),
    dict(
        #  MOPAC with "VECTORS ALLVEC", the deck ai.mopac now generates
        #  when the theory dialog's "Print molecular orbitals" box is
        #  ticked.  MOPAC is the Molecular Orbital PACkage and had no MO
        #  extraction of any kind before this.
        #
        #  The Begin is ANCHORED to a line containing nothing but the
        #  word.  MOPAC echoes its keywords at the top of every output as
        #  "*  VECTORS    - FINAL EIGENVECTORS TO BE PRINTED"; an
        #  unanchored Begin matches THAT line instead, opening the block
        #  a hundred lines early and swallowing [GEOMTRACE], [PNTGRP] and
        #  [IP] whole.  Observed, not theorised.
        #
        #  ORBENG is pinned in Hartree: MOPAC prints eV, and MoPanel
        #  hard-codes its column label to "Energy Hartree", so a missing
        #  conversion would display numbers 27x too large with no error.
        name='mopac-ch4-mos',
        desc='mopac.desc',
        fixture='mopac/ch4_mos.out',
        parse_args=('.', 'Energy', 'SE', 'PM7', '0'),
        expect={
            'MO][MOBETA][ORBENG][ORBENGBETA][ORBSYM][ORBSYMBETA': dict(
                blocks=1, keys={
                    'ORBENG': {'size': '8', 'units': 'Hartree'},
                    'ORBSYM': {'size': '8'},
                    'MO': {'size': '8 8'}}),
            #  Sized over ALL orbitals, not just the filled ones --
            #  MoPanel indexes the occupancy vector over the energy
            #  vector's range, so a shorter one reads past its end.
            'ORBOCC][ORBOCCBETA': dict(blocks=1, keys={
                'ORBOCC': {'size': '8',
                           'values': '2.0000 2.0000 2.0000 2.0000 0.0000 '
                                     '0.0000 0.0000 0.0000',
                           'units': 'electrons'}}),
        },
    ),
    dict(
        #  The UHF counterpart, and the one that matters most here.
        #
        #  MOPAC prints "ALPHA EIGENVECTORS" and "BETA EIGENVECTORS" as
        #  two headings, but they arrive as ONE block: the entry's End is
        #  "NET ATOMIC CHARGES", which lies past both.  An earlier version
        #  of mopac.mo switched its output keys on seeing the BETA
        #  heading and silently dropped the entire alpha set -- pinning
        #  both ORBENG and ORBENGBETA here is what catches that.
        #
        #  The occupancies are the real assertion.  MOPAC states them
        #  ("NO. OF ALPHA ELECTRONS = 4", "BETA = 3") in a summary block
        #  that cannot be reached without starving [PNTGRP] and [IP], so
        #  mopac.orbocc reconstructs them from the electron populations
        #  plus the open-shell count ECCE passes as argv[4].  These values
        #  are the check that the reconstruction agrees with what MOPAC
        #  itself said.
        name='mopac-ch3-uhf-mos',
        desc='mopac.desc',
        fixture='mopac/ch3_uhf_mos.out',
        parse_args=('.', 'Energy', 'SE', 'UPM7', '1'),
        expect={
            'MO][MOBETA][ORBENG][ORBENGBETA][ORBSYM][ORBSYMBETA': dict(
                blocks=1, keys={
                    'ORBENG': {'size': '7', 'units': 'Hartree'},
                    'ORBENGBETA': {'size': '7', 'units': 'Hartree'},
                    'MO': {'size': '7 7'},
                    'MOBETA': {'size': '7 7'}}),
            'ORBOCC][ORBOCCBETA': dict(blocks=1, keys={
                'ORBOCC': {'size': '7',
                           'values': '1.0000 1.0000 1.0000 1.0000 0.0000 '
                                     '0.0000 0.0000'},
                'ORBOCCBETA': {'size': '7',
                               'values': '1.0000 1.0000 1.0000 0.0000 '
                                         '0.0000 0.0000 0.0000'}}),
        },
    ),
    dict(
        #  THE REGRESSION FIXTURE FOR THE VIBRATION END-ANCHOR BUG.
        #
        #  A real CH4 PM7 FORCE job from 2026-09-22 that killed
        #  eccejobmonitor on every poll:
        #
        #    FATAL ERROR: JobOutputGet: end of file encountered while
        #    reading parse type VIBIR
        #
        #  Same molecule and symmetry as ch4_force.out, and that is the
        #  point -- what differs is that this run produced no
        #  thermochemistry section, so "SYMMETRY NUMBER FOR POINT-GROUP"
        #  never appears. The withdrawn [VIBIR] entry used that string as
        #  its End, so its Begin matched, the End never came, and the
        #  monitor Died at EOF. See #103.
        #
        #  Kept as a case even though [VIBIR] is currently commented out,
        #  because the suite ALREADY fails a "runaway parse type" -- the
        #  machinery was there and only the fixture was missing. Anyone
        #  re-enabling that entry with a similarly optional End will be
        #  told immediately rather than after shipping it.
        name='mopac-ch4-force-nothermo',
        desc='mopac.desc',
        fixture='mopac/ch4_force_nothermo.out',
        parse_args=('.', 'Vibration', 'SE', 'PM7', '0'),
        silent_ok={
            'MOPFORCEFRAME': 'Leaves the force orientation in a side file '
                             'for mopac.vib; no property.',
        },
        expect={
            'TE][TEVEC][HFENERGY': dict(keys={'TE': {}}),
            'VIBFREQ][VIBSYM][VIB': dict(keys={
                'VIBFREQ': {'units': 'cm-1'}}),
        },
    ),

    # -----------------------------------------------------------------
    # ECCE-QM (the bundled engine, src/qm).  Real output of ecce-qm, the
    # input decks are beside the fixtures.
    # -----------------------------------------------------------------
    dict(
        # An ion's dipole depends on the origin (#746): the run says which.
        name='ecceqm-cn-anion-dipole-origin',
        desc='ecceqm.desc',
        fixture='ecceqm/cn_anion.qmout',
        parse_args=('.', 'Energy', 'SCF', 'DFT', '0'),
        silent_ok={'*': 'only the dipole keys are pinned here'},
        expect={
            'DIPOLE': dict(keys={'DIPOLE': {'rowlabels': 'X Y Z',
                                            'units': 'Debye'}}),
            'DIPOLEORIGIN': dict(keys={'DIPOLEORIGIN': {
                'values': 'centre_of_mass'}}),
        },
    ),
    dict(
        #  A refinement (#1590): one structure and one relative energy per
        #  member, the lowest first; the blocks follow end_of_output.
        name='ecceqm-h2o-refine-conformers',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_refine.qmout',
        parse_args=('.', 'Energy', 'SCF', 'HF', '0'),
        silent_ok={'*': 'only the conformer keys are pinned here'},
        expect={
            'GEOMTRACE][CONFREL': dict(blocks=3, instance=1, keys={
                'GEOMTRACE': {},
                'CONFREL': {'values': '0.8728', 'units': 'kcal/mol'}}),
        },
    ),
    dict(
        # The functional's exchange and correlation apart, exact exchange (#1570).
        name='ecceqm-xc-parts',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_pbe0_xc_parts.qmout',
        parse_args=('.', 'Energy', 'DFT', 'DFT', '0'),
        silent_ok={'*': 'only the exchange and correlation keys are pinned here'},
        expect={
            'EXDFT': dict(keys={'EXDFT': {'values': '-6.704206547728', 'units': 'Hartree'}}),
            'ECDFT': dict(keys={'ECDFT': {'values': '-0.331500486298', 'units': 'Hartree'}}),
            'EXEXACT': dict(keys={'EXEXACT': {'values': '-8.957584140409', 'units': 'Hartree'}}),
        },
    ),
    dict(
        # MP2 total and correlation energy (#1570), density fitted, frozen core.
        name='ecceqm-mp2',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_mp2.qmout',
        parse_args=('.', 'Energy', 'MP2', 'RHF', '0'),
        silent_ok={'*': 'only the MP2 keys are pinned here'},
        expect={
            'EMP2': dict(keys={'EMP2': {'values': '-76.228422896574', 'units': 'Hartree'}}),
            'CORRELTN': dict(keys={'CORRELTN': {'values': '-0.201650843181', 'units': 'Hartree'}}),
        },
    ),
    dict(
        name='ecceqm-scf-trace',
        desc='ecceqm.desc',
        fixture='ecceqm/water_scf_trace.qmout',
        parse_args=('.', 'Energy', 'SCF', 'RHF', '1'),
        expect={
            'SCFSTEPS][SCFLEVELS][SCFLEVELOCC][SCFLEVELSBETA][SCFLEVELOCCBETA][SCFEQUATIONS': dict(blocks=1, keys={
                'SCFSTEPS': {'size': '11 10', 'units': 'Hartree'},
                'SCFLEVELS': {'size': '11 9', 'units': 'Hartree'},
                'SCFLEVELOCC': {'size': '9', 'units': 'e'},
                'SCFEQUATIONS': {'size': '1', 'units': 'NA'},
            }),
        },
    ),
    dict(
        name='ecceqm-oh-bond-orders',
        desc='ecceqm.desc',
        fixture='bondorders/oh_uhf.qmout',
        parse_args=('.', 'Energy', 'SCF', 'UHF', '1'),
        expect={
            'BONDORDER': dict(blocks=1, keys={'BONDORDER': {
                'size': '1 2', 'rowlabels': 'O1-H2', 'units': 'NA',
                'values': '0.9700 0.9681'}}),
        },
    ),
    dict(
        name='ecceqm-h2o-hf',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_hf.qmout',
        parse_args=('.', 'Energy', 'SCF', 'HF', '0'),
        expect={
            'TE': dict(keys={'TE': {'values': '-74.963023138467',
                                    'units': 'Hartree'}}),
            'NNREPUL': dict(keys={'NNREPUL': {}}),
            'ONEELEC': dict(keys={'ONEELEC': {}}),
            'COULOMB': dict(keys={'COULOMB': {}}),
            'EXCHANGE': dict(keys={'EXCHANGE': {}}),
            'DIPOLE': dict(keys={'DIPOLE': {'rowlabels': 'X Y Z',
                                            'units': 'Debye'}}),
            'MULLIKEN': dict(keys={'MULLIKEN': {'size': '3', 'units': 'e'}}),
            'ORBENG][ORBOCC': dict(keys={
                'ORBENG': {'size': '7', 'units': 'Hartree'},
                'ORBOCC': {'values': '2.000000000000 2.000000000000 '
                                     '2.000000000000 2.000000000000 '
                                     '2.000000000000 0.000000000000 '
                                     '0.000000000000',
                           'units': 'electrons'}}),
            'MO][MOAOORDER': dict(keys={
                'MO': {'size': '7 7'},
                #  ecce-qm's columns are already in ECCE's canonical order.
                'MOAOORDER': {'values': 'angular-momentum'}}),
            'ETIME': dict(keys={'ETIME': {}}),
        },
    ),
    dict(
        #  CPCM water: the polarisation energy (already in TE) and the model.
        name='ecceqm-h2o-cpcm',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_cpcm.qmout',
        parse_args=('.', 'Energy', 'SCF', 'HF', '0'),
        expect={
            'EPCM': dict(keys={'EPCM': {'units': 'Hartree'}}),
            'SOLVMODEL': dict(keys={'SOLVMODEL': {'values': 'CPCM, Water'}}),
        },
    ),
    dict(
        #  Three singlets and three triplets of formaldehyde (TDA, #454).
        name='ecceqm-h2co-tda',
        desc='ecceqm.desc',
        fixture='ecceqm/h2co_tda.qmout',
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        expect={
            'EXCIENERGY][EXCIOSC][EXCISYM][EXCITRANS': dict(keys={
                'EXCIENERGY': {'values': '4.02576 8.25661 9.16342 3.29089 '
                               '5.86837 7.59527', 'units': 'eV'},
                'EXCIOSC': {'values': '0.00000000 0.15270246 0.00231506 '
                            '0.00000000 0.00000000 0.00000000'},
                #  Lower case: the panel doubles the weights of "Singlet".
                'EXCISYM': {'values': 'singlet singlet singlet triplet '
                            'triplet triplet'},
                'EXCITRANS': {'values_contain': '8>9:0.999009 8>10:0.997630'},
            }),
        },
    ),
    dict(
        #  The NH2 radical, UB3LYP TDA: states of an open shell are labelled by
        #  <S^2>, the transitions by the orbital sets (#454).
        name='ecceqm-nh2-tda',
        desc='ecceqm.desc',
        fixture='ecceqm/nh2_tda.qmout',
        parse_args=('.', 'Energy', 'DFT', 'UB3LYP', '1'),
        expect={
            'EXCIENERGY][EXCIOSC][EXCISYM][EXCITRANS': dict(keys={
                'EXCIENERGY': {'values': '2.37464 6.80314 7.70284', 'units': 'eV'},
                'EXCIOSC': {'values': '0.00373869 0.00000000 0.00551695'},
                'EXCISYM': {'values': 'S2=0.7546 S2=0.7554 S2=2.6183'},
            }),
        },
    ),
    dict(
        #  Water, B3LYP full TD-DFT, singlets and triplets (#454).
        name='ecceqm-h2o-full',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_full.qmout',
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        expect={
            'EXCIENERGY][EXCIOSC][EXCISYM][EXCITRANS': dict(keys={
                'EXCIENERGY': {'values': '7.58370 9.51207 9.85569 6.90406 '
                               '8.90024 9.02099', 'units': 'eV'},
                'EXCIOSC': {'values': '0.01816745 0.00000000 0.07832195 '
                            '0.00000000 0.00000000 0.00000000'},
                'EXCISYM': {'values': 'singlet singlet singlet triplet '
                            'triplet triplet'},
            }),
        },
    ),
    dict(
        #  B3LYP-D3(BJ)/def2-SVP Ar2 gradient (#453): the dispersion energy,
        #  already in TE, as EDISP.
        name='ecceqm-ar2-d3bj',
        desc='ecceqm.desc',
        fixture='ecceqm/ar2_d3bj.qmout',
        parse_args=('.', 'Gradient', 'DFT', 'RDFT', '0'),
        expect={
            'EDISP': dict(keys={'EDISP': {'units': 'Hartree'}}),
        },
    ),
    dict(
        #  HF/STO-3G IRC from the HCN/HNC TS, 3 points per direction (#452):
        #  7 structures, the TS in the middle, one per IRCCOORD point.
        name='ecceqm-hcn-irc',
        desc='ecceqm.desc',
        fixture='ecceqm/hcn_irc.qmout',
        parse_args=('.', 'IRC', 'SCF', 'HF', '0'),
        expect={
            'IRCCOORD][IRCENERGY': dict(keys={'IRCCOORD': {}, 'IRCENERGY': {}}),
            'IRCGEOM': dict(min_blocks=7, keys={'IRCGEOM': {'size': '1 3 3'}}),
        },
    ),
    dict(
        #  Localised orbitals of ethene (HF/6-31G*): labels carry "_" for
        #  spaces, the coefficients are one row per orbital.
        name='ecceqm-ethene-localised',
        desc='ecceqm.desc',
        fixture='ecceqm/ethene_loc.qmout',
        parse_args=('.', 'Energy', 'SCF', 'HF', '0'),
        expect={
            'LOCMOENG][LOCMOOCC][LOCMOLABEL': dict(keys={
                'LOCMOENG': {'size': '8', 'units': 'Hartree'},
                'LOCMOOCC': {'units': 'electrons'},
                'LOCMOLABEL': {'size': '8'}}),
            'LOCMO': dict(keys={'LOCMO': {'size': '8 36'}}),
        },
    ),
    dict(
        #  Improved virtuals: a one-value note property, "ivo".
        name='ecceqm-he-ivo',
        desc='ecceqm.desc',
        fixture='ecceqm/he_ivo.qmout',
        parse_args=('.', 'Energy', 'SCF', 'HF', '0'),
        expect={
            'MOVIRTNOTE': dict(keys={'MOVIRTNOTE': {'size': '1'}}),
        },
    ),
    dict(
        #  "charges loewdin chelpg mk": three extra blocks, one key each.
        name='ecceqm-h2o-charges',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_charges.qmout',
        parse_args=('.', 'Energy', 'SCF', 'HF', '0'),
        silent_ok={},
        expect={
            'LOEWDIN': dict(keys={'LOEWDIN': {'size': '3', 'sum': 0.0,
                                              'units': 'e'}}),
            'ESPFIT': dict(keys={'ESPFIT': {'size': '3', 'sum': 0.0,
                                            'units': 'e'}}),
            'MKFIT': dict(keys={'MKFIT': {'size': '3', 'sum': 0.0,
                                          'units': 'e'}}),
        },
    ),
    dict(
        # Restricted open-shell Kohn-Sham triplet: one orbital set with
        # occupations 2, 1, 0 (the case the Builder draws as an open shell).
        name='ecceqm-o2-roks',
        desc='ecceqm.desc',
        fixture='ecceqm/o2_roks.qmout',
        parse_args=('.', 'Energy', 'DFT', 'DFT', '2'),
        expect={
            'TE': dict(keys={'TE': {'values': '-148.209302635988'}}),
            'EXCORR': dict(keys={'EXCORR': {'units': 'Hartree'}}),
            'S2': dict(keys={'S2': {'values': '2.000000000000'}}),
            'ORBENG][ORBOCC': dict(keys={
                'ORBOCC': {'values': '2.000000000000 2.000000000000 '
                                     '2.000000000000 2.000000000000 '
                                     '2.000000000000 2.000000000000 '
                                     '2.000000000000 1.000000000000 '
                                     '1.000000000000 0.000000000000'}}),
            'MO][MOAOORDER': dict(keys={'MO': {'size': '10 10'}}),
        },
    ),
    dict(
        # Open-shell localisation: alpha and beta localised sets (O2 triplet).
        name='ecceqm-o2-localised',
        desc='ecceqm.desc',
        fixture='ecceqm/o2_uks_loc.qmout',
        parse_args=('.', 'GeoVib', 'DFT', 'DFT', '2'),
        expect={
            'LOCMOENGBETA][LOCMOOCCBETA][LOCMOLABELBETA': dict(keys={
                'LOCMOENGBETA': {'units': 'Hartree'},
                'LOCMOLABELBETA': {}}),
        },
    ),
    dict(
        # An unconverged SCF skips the localisation and says why.
        name='ecceqm-locmo-skipped',
        desc='ecceqm.desc',
        fixture='ecceqm/f_locskip.qmout',
        parse_args=('.', 'Energy', 'DFT', 'DFT', '2'),
        expect={
            'LOCMONOTE': dict(keys={'LOCMONOTE': {'size': '1'}}),
        },
    ),
    dict(
        # Unrestricted: alpha and beta sets, MOBETA/ORBENGBETA/ORBOCCBETA.
        name='ecceqm-o2-uks',
        desc='ecceqm.desc',
        fixture='ecceqm/o2_uks.qmout',
        parse_args=('.', 'Energy', 'DFT', 'DFT', '2'),
        expect={
            'TE': dict(keys={'TE': {'values': '-148.209647776897'}}),
            'ORBENG][ORBOCC': dict(keys={
                'ORBOCC': {'values': '1.000000000000 1.000000000000 '
                                     '1.000000000000 1.000000000000 '
                                     '1.000000000000 1.000000000000 '
                                     '1.000000000000 1.000000000000 '
                                     '1.000000000000 0.000000000000'}}),
            'ORBENGBETA][ORBOCCBETA': dict(keys={
                'ORBENGBETA': {'size': '10'},
                'ORBOCCBETA': {'values': '1.000000000000 1.000000000000 '
                                         '1.000000000000 1.000000000000 '
                                         '1.000000000000 1.000000000000 '
                                         '1.000000000000 0.000000000000 '
                                         '0.000000000000 0.000000000000'}}),
            'MO][MOAOORDER': dict(keys={'MO': {'size': '10 10'}}),
            'MOBETA': dict(keys={'MOBETA': {'size': '10 10'}}),
        },
    ),
    dict(
        # Relaxed scan (#450): H2O2 HF/STO-3G torsion 120 to 240 degrees in 7
        # points.  The table is rewritten after every point so only the last
        # counts; each point's structure is a block of its own.
        name='ecceqm-h2o2-scan',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o2_scan.qmout',
        parse_args=('.', 'Geometry', 'SCF', 'HF', '0'),
        expect={
            'SCANCOORD][SCANENERGY': dict(keys={
                'SCANCOORD': {'values': '120.00000 140.00000 160.00000 '
                              '180.00000 200.00000 220.00000 240.00000',
                              'units': 'Degree'},
                'SCANENERGY': {'size': '7', 'units': 'Hartree'}}),
            'SCANGEOM': dict(blocks=7, keys={'SCANGEOM': {
                'size': '1 4 3', 'rowlabels': '1-O 2-O 3-H 4-H',
                'units': 'Angstrom'}}),
        },
    ),
    dict(
        # Relaxed scan with each point's orbitals (#549): H2O HF/STO-3G, O-H
        # 0.90 to 1.10 A in 5 points; one PTORB and one PTMO table per point.
        name='ecceqm-h2o-scan-orbitals',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_scan_orb.qmout',
        parse_args=('.', 'Geometry', 'SCF', 'HF', '0'),
        expect={
            'SCANGEOM': dict(blocks=5, keys={'SCANGEOM': {'size': '1 3 3'}}),
            'PTORB][PTORBBETA': dict(blocks=5, keys={'PTORB': {
                'size': '1 7 2', 'columnlabels': 'Energy Occupation'}}),
            'PTMO][PTMOBETA': dict(blocks=5, keys={'PTMO': {
                'size': '1 7 7', 'units': 'Electrons'}}),
        },
    ),
    dict(
        # Geometry optimisation: one geometry/energy/gradient block per
        # step.  TE stays the final energy while TEVEC, GEOMTRACE and EGRAD
        # accumulate the trace (ORCA's RHF/STO-3G value for this molecule is
        # -74.965901192, tests/parsers/fixtures/orca/h2o_optfreq.out).
        name='ecceqm-h2o-opt',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_opt.qmout',
        parse_args=('.', 'Geometry', 'SCF', 'HF', '0'),
        expect={
            'TE': dict(keys={'TE': {'values': '-74.965901191979'}}),
            'TEVEC': dict(blocks=4, keys={
                'TEVEC': {'values': '-74.965901191979', 'units': 'Hartree'}}),
            'GEOMTRACE': dict(blocks=4, keys={'GEOMTRACE': {
                'size': '1 3 3', 'rowlabels': '1-O 2-H 3-H',
                'units': 'Angstrom'}}),
            'EGRAD][EGRADVEC': dict(blocks=4, keys={
                'EGRAD': {'units': 'Hartree/Bohr'},
                'EGRADVEC': {'size': '3 3', 'units': 'Hartree/Bohr'}}),
        },
    ),
    # #706: h2o_opt with the scf_iterations / scf_converged lines write_opt_step
    # adds after energy_step (derived, see fixtures/README.md).
    dict(
        name='ecceqm-h2o-opt-scf',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_opt_scf.qmout',
        parse_args=('.', 'Geometry', 'SCF', 'HF', '0'),
        expect={
            'SCFITERVEC': dict(blocks=4, keys={
                'SCFITERVEC': {'values': '4', 'units': 'NA'}}),
            'SCFCONVVEC': dict(blocks=4, keys={
                'SCFCONVVEC': {'values': '1', 'units': 'NA'}}),
        },
    ),
    dict(
        # Optimisation followed by frequencies (runtype optfreq).  Like
        # ORCA's, VIBFREQ/VIBIR/VIB hold all 3N modes with the six
        # translations and rotations first at zero, so the rows line up;
        # ORCA's RHF/STO-3G water frequencies for this molecule are
        # 2169.86 4141.54 4392.65 (fixtures/orca/h2o_optfreq.out).
        name='ecceqm-h2o-optfreq',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_optfreq.qmout',
        parse_args=('.', 'GeoVib', 'SCF', 'HF', '0'),
        expect={
            'TE': dict(keys={'TE': {'values': '-74.965901191978'}}),
            'VIBFREQ][VIBIR': dict(keys={
                'VIBFREQ': {'size': '9', 'units': 'cm-1',
                            'values': '0.0000 0.0000 0.0000 0.0000 0.0000 0.0000 2170.0148 4140.0307 4391.0749'},
                'VIBIR': {'size': '9', 'units': 'KM/Mole',
                          'values': '0.0000 0.0000 0.0000 0.0000 0.0000 0.0000 7.2372 44.2883 29.9724'}}),
            'VIB': dict(keys={'VIB': {'size': '9 3 3', 'units': 'Angstrom'}}),
            # thermo_temperature 298.150000000000, thermo_pressure_atm 1.000000000000
            'THERMOTEMP': dict(keys={'THERMOTEMP': {'values': '298.15', 'units': 'Kelvin'}}),
            'THERMOPRES': dict(keys={'THERMOPRES': {'values': '1', 'units': 'atm'}}),
            'EZEROPT': dict(keys={'EZEROPT': {'values': '0.024378945906', 'units': 'Hartree'}}),
            'ETHERM': dict(keys={'ETHERM': {'values': '-74.938689411361', 'units': 'Hartree'}}),
            'ENTHALPY': dict(keys={'ENTHALPY': {'values': '-74.937745226493', 'units': 'Hartree'}}),
            'ENTROPY': dict(keys={'ENTROPY': {'values': '0.021514702198', 'units': 'Hartree'}}),
            'EGIBBS': dict(keys={'EGIBBS': {'values': '-74.959259928692', 'units': 'Hartree'}}),
        },
    ),
    dict(
        # A real run of the same input with the results of the optimised
        # structure written before the frequencies start (#602): at the end
        # the stored results are the same as above.
        name='ecceqm-h2o-optfreq-early',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_optfreq_early.qmout',
        parse_args=('.', 'GeoVib', 'SCF', 'HF', '0'),
        expect={
            'TE': dict(keys={'TE': {'values': '-74.965901191978'}}),
            'VIBFREQ][VIBIR': dict(keys={
                'VIBFREQ': {'size': '9', 'units': 'cm-1'},
                'VIBIR': {'size': '9', 'units': 'KM/Mole'}}),
        },
    ),
    dict(
        #  Vibration with "raman true": VIBRAM/VIBRAMDEPOL row-aligned with
        #  VIBFREQ (translations and rotations at 0) and the polarisability.
        name='ecceqm-h2o-raman',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_raman.qmout',
        parse_args=('.', 'Vibration', 'SCF', 'HF', '0'),
        expect={
            'VIBRAM][VIBRAMDEPOL': dict(keys={
                'VIBRAM': {'size': '9', 'units': 'A**4/AMU',
                           'values': '0.000000 0.000000 0.000000 0.000000 0.000000 0.000000 5.613610 73.833619 38.931967'},
                'VIBRAMDEPOL': {'size': '9', 'units': 'NA',
                                'values': '0.000000 0.000000 0.000000 0.000000 0.000000 0.000000 0.526162 0.190386 0.750000'}}),
            'POLARIZ': dict(keys={'POLARIZ': {'size': '6', 'rowlabels': 'XX XY XZ YY YZ ZZ'}}),
        },
    ),
    dict(
        #  RHF/STO-3G water, frequencies only.  The numbers of the HESSIAN are
        #  checked against the printed frequencies in hessian_test.py.
        name='ecceqm-h2o-hessian',
        desc='ecceqm.desc',
        fixture='ecceqm/h2o_hessian.qmout',
        parse_args=('.', 'Vibration', 'SCF', 'HF', '0'),
        expect={
            'HESSIAN': dict(keys={'HESSIAN': {'size': '45', 'units': 'Hartree/Bohr**2'}}),
        },
    ),
    # -----------------------------------------------------------------
    # Partial charges beyond Mulliken (#272).  Every value below is read off
    # the printed block; 'sum' is the molecule's total charge (0).
    # -----------------------------------------------------------------
    dict(
        #  RHF/STO-3G water with ! Hirshfeld CHELPG MBIS.  Loewdin is
        #  printed unasked; the others only on request.  CHELPG feeds the
        #  ESPFIT vector (and no separate ESPCHARGE table: it listed the same charges twice).
        name='orca-h2o-hirshfeld-mbis',
        desc='orca.desc',
        fixture='orca/h2o_hirshfeld_mbis.out',
        parse_args=('.', 'Energy', 'SCF', 'RHF', '0'),
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym, so no Irrep column'},
        expect={
            'LOEWDIN': dict(keys={'LOEWDIN': {
                'size': '3', 'values': '-0.253314 0.126657 0.126657',
                'sum': 0.0, 'units': 'e'}}),
            'HIRSHFELD': dict(keys={'HIRSHFELD': {
                'size': '3', 'values': '-0.311560 0.155782 0.155782',
                'sum': 0.0, 'units': 'e'}}),
            'MBIS': dict(keys={'MBIS': {
                'size': '3', 'values': '-0.589391 0.294697 0.294697',
                'sum': 0.0, 'units': 'e'}}),
            'ESPFIT': dict(keys={'ESPFIT': {
                'size': '3', 'values': '-0.619444 0.309729 0.309715',
                'sum': 0.0, 'units': 'e'}}),
        },
    ),
    dict(
        #  ORCA with ! NBO (NBO 7): the Natural Population table is NBO's
        #  own text, read for the NPA vector.
        name='orca-h2o-nbo-npa',
        desc='orca.desc',
        fixture='orca/h2o_nbo.out',
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym, so no Irrep column'},
        expect={
            'NPA': dict(keys={'NPA': {
                'size': '3', 'values': '-0.88855 0.44428 0.44428',
                'sum': 0.0, 'units': 'e'}}),
        },
    ),
    dict(
        #  UHF: ORCA prints charge and spin columns; only the charge may
        #  be taken, and Loewdin has no "Sum" line to stop on.
        name='orca-oh-uhf-loewdin',
        desc='orca.desc',
        fixture='orca/oh_uhf.out',
        parse_args=('.', 'Energy', 'SCF', 'UHF', '1'),
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym, so no Irrep column'},
        expect={
            'LOEWDIN': dict(keys={'LOEWDIN': {
                'size': '2', 'values': '-0.109515 0.109515', 'sum': 0.0}}),
        },
    ),
    dict(
    #  #1331: the fixture is the clean one with one extra row led by a
    #  UTF-8 no-break space.  Perl's \s was ASCII and never matched it, so
    #  the expected values are the clean case's; Python without re.ASCII
    #  took the decoy as data.
        name='orca-oh-uhf-loewdin-nbsp-decoy',
        desc='orca.desc',
        fixture='orca/oh_uhf_nbsp_decoy.out',
        parse_args=('.', 'Energy', 'SCF', 'UHF', '1'),
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym, so no Irrep column'},
        expect={
            'LOEWDIN': dict(keys={'LOEWDIN': {
                'size': '2', 'values': '-0.109515 0.109515', 'sum': 0.0}}),
        },
    ),
    dict(
        #  The UHF case with one undecodable byte in a non-matching line:
        #  the Perl parser tolerated it, so the property must still come out.
        name='orca-oh-uhf-loewdin-stray-byte',
        desc='orca.desc',
        fixture='orca/oh_uhf_stray_byte.out',
        parse_args=('.', 'Energy', 'SCF', 'UHF', '1'),
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym, so no Irrep column'},
        expect={
            'LOEWDIN': dict(keys={'LOEWDIN': {
                'size': '2', 'values': '-0.109515 0.109515', 'sum': 0.0}}),
        },
    ),
    dict(
        #  HF/STO-3G Freq Pop=(Full,NPA,Hirshfeld,CM5,MK): APT, the
        #  Merz-Kollman ESP fit and NPA.  (Hirshfeld/CM5 print nothing
        #  here -- Gaussian wants Pop=Hirshfeld or Pop=CM5 on its own;
        #  see the next case.)
        name='g16-h2o-pop-charges',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2o_pop_charges.log',
        parse_args=('.', 'Vibration', 'SCF', 'RHF', '0'),
        silent_ok={
            'DELTAE': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'RMSDP': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'ESCF1][ESCFVEC': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'EGRAD': 'runtype-gated to /Geo/i (see g16-co-freq).',
        },
        expect={
            'APT': dict(keys={'APT': {
                'size': '3', 'values': '-0.210563 0.105282 0.105282',
                'sum': 0.0, 'units': 'e'}}),
            'ESPFIT': dict(keys={'ESPFIT': {
                'size': '3', 'values': '-0.614670 0.307335 0.307335',
                'sum': 0.0, 'units': 'e'}}),
            'NPA': dict(keys={'NPA': {
                'size': '3', 'values': '-0.39526 0.19763 0.19763',
                'sum': 0.0, 'units': 'e'}}),
        },
    ),
    dict(
        #  B3LYP/6-31G(d) Pop=CM5: one table, Q-H first and Q-CM5 last.
        name='g16-h2o-hirshfeld-cm5',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2o_hirshfeld_cm5.log',
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        silent_ok={
            'DELTAE': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'RMSDP': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'ESCF1][ESCFVEC': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'EGRAD': 'runtype-gated to /Geo/i (see g16-co-freq).',
        },
        expect={
            'HIRSHFELD][CM5': dict(keys={
                'HIRSHFELD': {'size': '3', 'sum': 0.0, 'units': 'e',
                              'values': '-0.323144 0.161572 0.161572'},
                'CM5': {'size': '3', 'sum': 0.0, 'units': 'e',
                        'values': '-0.659188 0.329594 0.329594'}}),
        },
    ),
    dict(
        #  B3LYP/6-31G(d) Pop=(Full,CM5,MK): the Hirshfeld/CM5 table is
        #  printed whenever exactly one of Hirshfeld and CM5 is named, with
        #  any other Pop keywords alongside (naming both prints neither, see
        #  h2o_pop_charges), so the entry must not depend on Pop being alone.
        name='g16-h2o-cm5-full-mk',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2o_cm5_full_mk.log',
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        silent_ok={
            'DELTAE': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'RMSDP': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'ESCF1][ESCFVEC': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'EGRAD': 'runtype-gated to /Geo/i (see g16-co-freq).',
        },
        expect={
            'HIRSHFELD][CM5': dict(keys={
                'HIRSHFELD': {'size': '3', 'sum': 0.0, 'units': 'e',
                              'values': '-0.323144 0.161572 0.161572'},
                'CM5': {'size': '3', 'sum': 0.0, 'units': 'e',
                        'values': '-0.659188 0.329594 0.329594'}}),
            'ESPFIT': dict(keys={'ESPFIT': {'size': '3', 'sum': 0.0,
                                            'units': 'e'}}),
        },
    ),

    dict(
        #  Route written by ai.gauss16 with Hirshfeld and Merz-Kollman ticked
        #  (one Pop=(...) keyword); a real g16 run of CO.
        name='g16-co-pop-hirshfeld-mk',
        desc='gaussian-16.desc',
        fixture='gaussian-16/co_pop_all.log',
        parse_args=('.', 'Energy', 'DFT', 'rPBE1PBE', '0'),
        silent_ok={
            'DELTAE': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'RMSDP': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'ESCF1][ESCFVEC': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'EGRAD': 'runtype-gated to /Geo/i (see g16-co-freq).',
        },
        expect={
            'HIRSHFELD][CM5': dict(keys={
                'HIRSHFELD': {'size': '2', 'sum': 0.0, 'units': 'e',
                              'values': '0.163068 -0.163068'},
                'CM5': {'size': '2', 'sum': 0.0, 'units': 'e',
                        'values': '0.187346 -0.187346'}}),
            'ESPFIT': dict(keys={'ESPFIT': {'size': '2', 'sum': 0.0,
                                            'units': 'e',
                                            'values': '0.121482 -0.121482'}}),
        },
    ),

    dict(
    #  #1331: the clean fixture with one extra row led by a UTF-8 no-break
    #  space.  Perl's \s was ASCII and never matched it, so the expected
    #  values are the clean case's; Python without re.ASCII took the decoy
    #  as data.
        name='g16-co-pop-hirshfeld-mk-nbsp-decoy',
        desc='gaussian-16.desc',
        fixture='gaussian-16/co_pop_all_nbsp_decoy.log',
        parse_args=('.', 'Energy', 'DFT', 'rPBE1PBE', '0'),
        silent_ok={
            'DELTAE': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'RMSDP': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'ESCF1][ESCFVEC': 'runtype-gated to /Geo/i (see g16-co-freq).',
            'EGRAD': 'runtype-gated to /Geo/i (see g16-co-freq).',
        },
        expect={
            'HIRSHFELD][CM5': dict(keys={
                'HIRSHFELD': {'size': '2', 'sum': 0.0, 'units': 'e',
                              'values': '0.163068 -0.163068'},
                'CM5': {'size': '2', 'sum': 0.0, 'units': 'e',
                        'values': '0.187346 -0.187346'}}),
            'ESPFIT': dict(keys={'ESPFIT': {'size': '2', 'sum': 0.0,
                                            'units': 'e',
                                            'values': '0.121482 -0.121482'}}),
        },
    ),

    dict(
        #  AIM=(CP): section I maps attractors to nuclei, section III has the
        #  charges; trimmed from a real CO job.
        name='g16-co-aim',
        desc='gaussian-16.desc',
        fixture='gaussian-16/co_aim_cp.log',
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        expect={
            'AIM': dict(keys={'AIM': {'size': '2',
                                      'units': 'e',
                                      'values': '0.890256 -0.891752'}}),
        },
    ),

    dict(
    #  #1331: the clean fixture with one extra row led by a UTF-8 no-break
    #  space.  Perl's \s was ASCII and never matched it, so the expected
    #  values are the clean case's; Python without re.ASCII took the decoy
    #  as data.
    #  The decoy is an attractor row with no charge row, so Python dropped
    #  AIM entirely (len(values) != len(order)).
        name='g16-co-aim-nbsp-decoy',
        desc='gaussian-16.desc',
        fixture='gaussian-16/co_aim_cp_nbsp_decoy.log',
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        expect={
            'AIM': dict(keys={'AIM': {'size': '2',
                                      'units': 'e',
                                      'values': '0.890256 -0.891752'}}),
        },
    ),

    dict(
        #  AIM=(CP): section I maps attractors to nuclei, section III has the
        #  charges; real job, atoms H,O,H with unequal O-H lengths.
        name='g16-h2o-aim-asymmetric',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2o_asym_aim.log',
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        expect={
            'AIM': dict(keys={'AIM': {'size': '3',
                                      'units': 'e',
                                      'values': '0.582868 -1.088424 0.504995'}}),
        },
    ),

    # -----------------------------------------------------------------
    # Thermochemistry and solvation (#176).  Every expected value below
    # is a number the code printed in its own summary lines, re-derived
    # here by hand, never taken from the parser's output:
    #   ENTROPY is T*S in Hartree: S [cal/mol-K] * T / 1000 / 627.509474.
    # Gaussian and ORCA print no gas-phase total with SMD, so they give
    # ESOLVCDS (the CDS term) only; ESOLV needs both totals (NWChem COSMO).
    # -----------------------------------------------------------------
    dict(
        name='g16-h2o-freq-thermo',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2o_freq_thermo.log',
        # B3LYP/6-31G(d) Opt Freq: S(total) = 45.137 cal/mol-K at 298.15 K
        parse_args=('.', 'GeoVib', 'SCF', 'RHF', '0'),
        expect={
            'EZEROPT][ETHERM][ENTHALPY][EGIBBS][ENTROPY][THERMOTEMP][THERMOPRES][THERMOSIGMA': dict(
                blocks=1, keys={
                    'EZEROPT': {'values': '0.021164', 'units': 'Hartree'},
                    'ETHERM': {'values': '-76.384955', 'units': 'Hartree'},
                    'ENTHALPY': {'values': '-76.384011', 'units': 'Hartree'},
                    'EGIBBS': {'values': '-76.405457', 'units': 'Hartree'},
                    'ENTROPY': {'values': '0.02144605', 'units': 'Hartree'},
                    'THERMOTEMP': {'values': '298.150', 'units': 'Kelvin'},
                    # "Temperature 298.150 Kelvin.  Pressure 1.00000 Atm."
                    'THERMOPRES': {'values': '1.00000', 'units': 'atm'},
                    # "Rotational symmetry number  2." (C2v)
                    'THERMOSIGMA': {'values': '2', 'units': 'NA'},
                }),
        },
        silent_ok={
            'ESOLVCDS': 'gas-phase job: no SMD term printed',
            'SOLVMODEL': 'gas-phase job: no PCM block printed',
        },
    ),
    dict(
        name='g16-h2o-smd',
        desc='gaussian-16.desc',
        fixture='gaussian-16/h2o_smd.log',
        # SMD(water) Opt Freq: S(total) = 45.157 cal/mol-K
        parse_args=('.', 'GeoVib', 'SCF', 'RHF', '0'),
        expect={
            'EZEROPT][ETHERM][ENTHALPY][EGIBBS][ENTROPY][THERMOTEMP][THERMOPRES][THERMOSIGMA': dict(
                blocks=1, keys={
                    'EZEROPT': {'values': '0.020987', 'units': 'Hartree'},
                    'ETHERM': {'values': '-76.398294', 'units': 'Hartree'},
                    'ENTHALPY': {'values': '-76.397350', 'units': 'Hartree'},
                    'EGIBBS': {'values': '-76.418806', 'units': 'Hartree'},
                    'ENTROPY': {'values': '0.02145555', 'units': 'Hartree'},
                    'THERMOPRES': {'values': '1.00000', 'units': 'atm'},
                }),
            # "Model : PCM." with "Atomic radii : SMD-Coulomb." and
            # "Solvent : Water, Eps=  78.355300".
            'SOLVMODEL': dict(keys={
                'SOLVMODEL': {'values': 'SMD, Water', 'units': 'NA'}}),
            # "SMD-CDS (non-electrostatic) energy (kcal/mol) = 1.43"
            # on the final geometry's SCF, 1.43 / 627.5094740631.
            'ESOLVCDS': dict(keys={
                'ESOLVCDS': {'values': '0.0022788501',
                             'units': 'Hartree'}}),
        },
    ),
    # #706: derived from nh3_dummy_zmat_opt.log, the SCF of step 2 not converged.
    dict(
        name='g16-nh3-opt-scf-failed',
        desc='gaussian-16.desc',
        fixture='gaussian-16/nh3_opt_scf_failed.log',
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        expect={
            'ESCF1][ESCFVEC': dict(
                blocks=3, keys={'SCFITERVEC': {}, 'SCFCONVVEC': {}}),
        },
    ),
    dict(
        name='g16-octane-cpcm',
        desc='gaussian-16.desc',
        fixture='gaussian-16/octane_pcm.log',
        # HF/STO-3G CPCM(water) Opt=Loose, 9 steps.  With 26 cavity spheres
        # G16 prints no "Spheres list", so the PCM block must end on the
        # rule after "Solvent :" or it swallows every later property (#491).
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        expect={
            'GEOMTRACE': dict(blocks=9),
            'SOLVMODEL': dict(keys={
                'SOLVMODEL': {'values': 'C-PCM, Water', 'units': 'NA'}}),
        },
    ),
    dict(
        name='orca-h2o-smd',
        desc='orca.desc',
        fixture='orca/h2o_smd.out',
        # B3LYP/def2-SVP Opt Freq, CPCM(water) with SMD.  The last
        # "SMD CDS (Gcds)" is the last SCF of the numerical frequency
        # run (a displaced geometry), within 2e-5 Eh of the final
        # geometry's value.
        parse_args=('.', 'GeoVib', 'SCF', 'RHF', '0'),
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck, so ORCA '
                                         'prints no Irrep column'},
        expect={
            'EZEROPT': dict(keys={'EZEROPT': {'values': '0.02098747',
                                              'units': 'Hartree'}}),
            'ETHERM': dict(keys={'ETHERM': {'values': '-76.30917009',
                                            'units': 'Hartree'}}),
            'ENTHALPY': dict(keys={'ENTHALPY': {'values': '-76.30822588',
                                                'units': 'Hartree'}}),
            'ENTROPY': dict(keys={'ENTROPY': {'values': '0.02145401',
                                              'units': 'Hartree'}}),
            'EGIBBS': dict(keys={'EGIBBS': {'values': '-76.32967989',
                                            'units': 'Hartree'}}),
            'ESOLVCDS': dict(keys={'ESOLVCDS': {
                'values': '0.00230618459683', 'units': 'Hartree'}}),
            # "Temperature ... 298.15 K", "Pressure ... 1.00 atm".
            'THERMOTEMP][THERMOPRES': dict(keys={
                'THERMOTEMP': {'values': '298.15', 'units': 'Kelvin'},
                'THERMOPRES': {'values': '1.00', 'units': 'atm'}}),
            # "Epsilon function type ... CPCM" is overruled by the SMD
            # descriptors; "Solvent: ... WATER".
            'SOLVMODEL': dict(keys={
                'SOLVMODEL': {'values': 'SMD, Water', 'units': 'NA'}}),
        },
    ),
    dict(
        name='orca-h2-ccsd-scan-step',
        desc='orca.desc',
        fixture='orca/h2_ccsd_scan_step1.out',
        # First step of the H2 CCSD relaxed scan (#858): the MDCI gradient
        # is "CARTESIAN GRADIENT (ANALYTIC)", has no norm line and no
        # TIMINGS block after it.
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        silent_ok={'ORBSYM][ORBSYMBETA': 'no UseSym in this deck, so ORCA '
                                         'prints no Irrep column'},
        expect={
            'EGRAD][EGRADVEC': dict(blocks=2),
        },
    ),

    # -----------------------------------------------------------------
    # CP2K 2025.1 (Quickstep), #329.  The decks were written by ai.cp2k and
    # run by the real cp2k.psmp (tests/cp2k_features keeps them), so these
    # cases exercise the generator and the parsers together.  CP2K prints
    # Hartree, which is what ECCE stores, so there is no conversion to pin:
    # the values are the ones CP2K printed.
    # -----------------------------------------------------------------
    dict(
        #  Bulk silicon, PBE, OT SCF, RUN_TYPE ENERGY_FORCE: 35 SCF
        #  iterations in one table, the final energy, the forces block and
        #  both population tables of a restricted run.
        name='cp2k-si-scf',
        desc='cp2k.desc',
        fixture='cp2k/si_scf.cp2kout',
        silent_ok={'LATTICEVEC': 'the cell does not change (#702)'},
        parse_args=('.', 'Energy', 'QS', 'GPW', '0'),
        expect={
            'VERSION': dict(keys={'VERSION': {'values': 'CP2K 2025.1'}}),
            'TE': dict(blocks=1, keys={
                'TE': {'values': '-7.244611704690247', 'units': 'Hartree'}}),
            #  One line per OT step; the line-search rows ("OT LS") have no
            #  change column and must not be counted.
            'EWVEC][DELTAE': dict(blocks=35, keys={
                'EWVEC': {'values': '-7.2446117047', 'units': 'Hartree'},
                'DELTAE': {'units': 'Hartree'}}),
            'EGRADVEC': dict(blocks=1, keys={'EGRADVEC': {
                'size': '2 3', 'rowlabels': '1 2', 'columnlabels': 'X Y Z',
                'units': 'Hartree/Bohr'}}),
            'MULLIKEN][SPINMOM': dict(blocks=1, keys={
                'MULLIKEN': {'size': '2', 'units': 'e'}}),
            'ETIME': dict(blocks=1, keys={'ETIME': {}}),
        },
    ),
    dict(
        #  A real CP2K 2025.1 CELL_OPT (silicon, 8 atoms, 3 steps, MAX_ITER
        #  reached).  The start cell is printed twice, then once per step: 5
        #  blocks, 4 stored cells (start, 1, 2, 3) like the 4 energies.
        name='cp2k-cell-opt',
        desc='cp2k.desc',
        fixture='cp2k/si8_cellopt.cp2kout',
        parse_args=('.', 'Geometry', 'QS', 'GPW', '0'),
        expect={
            'TE': dict(blocks=4, keys={}),
            'LATTICEVEC': dict(blocks=5, keys={'LATTICEVEC': {
                'size': '1 3 3', 'columnlabels': 'X Y Z', 'units': 'Angstrom'}}),
            'PRESSVEC': dict(blocks=4, keys={'PRESSVEC': {
                'size': '1', 'units': 'Bar'}}),
        },
    ),
    dict(
        #  The same cell without OT (diagonalisation, Broyden mixing, 300 K
        #  smearing, no forces): the SCF table's method column is one word
        #  (NoMix/Diag., Broy./Diag.) and its first row has no mixing.
        name='cp2k-si-diag',
        desc='cp2k.desc',
        fixture='cp2k/si_diag.cp2kout',
        silent_ok={'LATTICEVEC': 'the cell does not change (#702)'},
        parse_args=('.', 'Energy', 'QS', 'GPW', '0'),
        expect={
            'EWVEC][DELTAE': dict(blocks=8, keys={
                'EWVEC': {'units': 'Hartree'}, 'DELTAE': {'units': 'Hartree'}}),
            'TE': dict(blocks=1, keys={'TE': {'units': 'Hartree'}}),
        },
    ),
    dict(
        #  A NiO cell, U on Ni 3d, UKS with multiplicity 3, GEO_OPT stopped
        #  after 3 steps: the start and three trajectory frames (each carries its own
        #  energy, so TEVEC is as long as GEOMTRACE), the forces after every
        #  step (the last is kept), and the unrestricted Mulliken table with
        #  a spin moment per atom.
        name='cp2k-nio-u-opt',
        desc='cp2k.desc',
        fixture='cp2k/nio_u_opt.cp2kout',
        silent_ok={'LATTICEVEC': 'the cell does not change (#702)'},
        parse_args=('.', 'Geometry', 'QS', 'GPW', '0'),
        expect={
            'CP2KSTARTGEOM': dict(blocks=1, keys={}),
            'GEOMTRACE][TEVEC': dict(blocks=3, keys={
                'GEOMTRACE': {'size': '1 2 3', 'rowlabels': '1-Ni 2-O',
                              'columnlabels': 'X Y Z', 'units': 'Angstrom'},
                'TEVEC': {'values': '-184.9534017873', 'units': 'Hartree'}}),
            'EGRADVEC': dict(blocks=1, keys={'EGRADVEC': {
                'size': '2 3', 'units': 'Hartree/Bohr'}}),
            'MULLIKEN][SPINMOM': dict(blocks=1, keys={
                'MULLIKEN': {'size': '2', 'units': 'e'},
                'SPINMOM': {'size': '2', 'units': 'e'}}),
            'SCFITERVEC][SCFCONVVEC': dict(blocks=4, keys={
                'SCFITERVEC': {'units': 'NA'},
                'SCFCONVVEC': {'units': 'NA'}}),
        },
    ),
    # #706: nio_u_opt with step 2 not converged and step 3 run as two inner
    # SCFs under an outer loop (derived, see fixtures/README.md).
    dict(
        name='cp2k-nio-u-opt-scf-failed',
        desc='cp2k.desc',
        fixture='cp2k/nio_u_opt_scf_failed.cp2kout',
        silent_ok={'LATTICEVEC': 'the cell does not change (#702)'},
        parse_args=('.', 'Geometry', 'QS', 'GPW', '0'),
        expect={
            'SCFITERVEC][SCFCONVVEC': dict(blocks=4, keys={
                'SCFITERVEC': {'units': 'NA'},
                'SCFCONVVEC': {'units': 'NA'}}),
        },
    ),
    dict(
        #  A water molecule in an 8 A box, the deck ai.cp2k writes with its
        #  defaults (DZVP-MOLOPT, 400/60 Ry, OT DIIS, BFGS), optimised to
        #  convergence by CP2K 2025.1: 18 SCFs, 17 trajectory frames, the
        #  forces of the last step and a restricted Mulliken table.
        name='cp2k-water-opt',
        desc='cp2k.desc',
        fixture='cp2k/water_opt.cp2kout',
        silent_ok={'LATTICEVEC': 'the cell does not change (#702)'},
        parse_args=('.', 'Geometry', 'QS', 'GPW', '0'),
        expect={
            'VERSION': dict(keys={'VERSION': {'values': 'CP2K 2025.1'}}),
            'TE': dict(blocks=18, keys={
                'TE': {'values': '-17.220033011275543', 'units': 'Hartree'}}),
            'CP2KSTARTGEOM': dict(blocks=1, keys={}),
            'GEOMTRACE][TEVEC': dict(blocks=17, keys={
                'GEOMTRACE': {'size': '1 3 3', 'rowlabels': '1-O 2-H 3-H',
                              'columnlabels': 'X Y Z', 'units': 'Angstrom'},
                'TEVEC': {'values': '-17.2200330113', 'units': 'Hartree'}}),
            'EGRADVEC': dict(keys={'EGRADVEC': {
                'size': '3 3', 'units': 'Hartree/Bohr'}}),
            'MULLIKEN][SPINMOM': dict(keys={
                'MULLIKEN': {'values': '-0.250510 0.125268 0.125242', 'units': 'e'}}),
            'SCFITERVEC][SCFCONVVEC': dict(blocks=18, keys={}),
            'ETIME': dict(blocks=1, keys={'ETIME': {}}),
        },
    ),
    dict(
        #  Synthetic excerpt, not genuine CP2K output: the gap is printed
        #  only with &DFT/&PRINT/&MO EIGENVALUES on, and none of the
        #  captured runs turns it on.  Both spellings across CP2K versions
        #  appear so cp2k.hlgap's two branches are both exercised; the last
        #  block is the one a Frequency=all scalar keeps.
        name='cp2k-si-diag-gap',
        desc='cp2k.desc',
        fixture='cp2k/si_diag_gap.cp2kout',
        parse_args=('.', 'Energy', 'QS', 'GPW', '0'),
        expect={
            'HLGAP': dict(blocks=1, keys={
                'HLGAP': {'values': '10.756318', 'units': 'eV'}}),
        },
    ),
    # -----------------------------------------------------------------
    # xtb 6.7.1 (#362).  The fixtures are what scripts/gensub's xtb() sub
    # leaves in the output file: xtb's own report followed by the
    # ECCE-XTB-FRAME blocks.
    # -----------------------------------------------------------------
    dict(
        # GFN2-xTB single point of water: no optimizer, so the one frame
        # is the input geometry and carries no energy (no TEVEC).
        name='xtb-h2o-sp',
        desc='xtb.desc',
        fixture='xtb/h2o_sp.out',
        parse_args=('.', 'Energy', 'SE', 'GFN2-xTB', '0'),
        expect={
            'TE': dict(keys={'TE': {'values': '-5.070370761845',
                                    'units': 'Hartree'}}),
            'HLGAP': dict(keys={'HLGAP': {'values': '14.629673576893',
                                          'units': 'eV'}}),
            'DIPOLE': dict(keys={'DIPOLE': {'rowlabels': 'X Y Z',
                                            'units': 'Debye'}}),
            'GEOMTRACE][TEVEC][TIMEVEC][POSESCORE][CONFREL': dict(blocks=1, keys={'GEOMTRACE': {
                'size': '1 3 3', 'rowlabels': '1-O 2-H 3-H',
                'units': 'Angstrom'}}),
        },
    ),
    dict(
        # Same water run with the Molden file gensub appends (--molden):
        # 6 orbitals over 6 basis functions (O s,p; two H s), 4 occupied.
        name='xtb-h2o-sp-molden',
        desc='xtb.desc',
        fixture='xtb/h2o_sp_molden.out',
        parse_args=('.', 'Energy', 'SE', 'GFN2-xTB', '0'),
        expect={
            'TE': dict(keys={'TE': {'values': '-5.070370761845'}}),
            'MO][MOBETA][ORBENG][ORBENGBETA][ORBOCC][ORBOCCBETA]'
            '[MOAOORDER][GTOBASIS': dict(blocks=1, keys={
                'ORBENG': {'units': 'Hartree'},
                'ORBOCC': {'values': '2.000000 2.000000 2.000000 2.000000 '
                                     '0.000000 0.000000',
                           'units': 'electrons'},
                'MO': {'size': '6 6'},
                'MOAOORDER': {'values': 'angular-momentum'},
                'GTOBASIS': {'size': '11 5'},
            }),
        },
    ),
    dict(
        # SO2 has a Cartesian d shell on S (18 basis functions); only the
        # Molden block, as gensub appends it.  See xtb_trace_ps_test.py.
        name='xtb-so2-molden',
        desc='xtb.desc',
        fixture='xtb/so2_molden.out',
        parse_args=('.', 'Energy', 'SE', 'GFN2-xTB', '0'),
        expect={
            'MO][MOBETA][ORBENG][ORBENGBETA][ORBOCC][ORBOCCBETA]'
            '[MOAOORDER][GTOBASIS': dict(blocks=1, keys={
                'MO': {'size': '17 18'},
                'ORBOCC': {'units': 'electrons'},
            }),
        },
    ),
    dict(
        # xtb dock (aISS), water onto water, from an xtb newer than the 6.7.1
        # release (which aborts in dock): 15 poses.  The frame comment carries
        # the total energy, so TEVEC is Hartree; POSESCORE is the E_int table
        # of the output, matched by row.
        name='xtb-dock-h2o-dimer',
        desc='xtb.desc',
        fixture='xtb/h2o_dimer_dock.out',
        parse_args=('.', 'Docking (aISS)', 'SE', 'GFN2-xTB', '0'),
        expect={
            'GEOMTRACE][TEVEC][TIMEVEC][POSESCORE][CONFREL': dict(blocks=15, keys={
                'GEOMTRACE': {'size': '1 6 3',
                              'rowlabels': '1-O 2-H 3-H 4-O 5-H 6-H',
                              'units': 'Angstrom'},
                'TEVEC': {'units': 'Hartree'},
                'POSESCORE': {'units': 'kcal/mol'}}),
        },
    ),
    dict(
        # Methane --opt normal: 12 cycles, so 12 frames and 12 TEVEC entries
        # (TEVEC may never outnumber GEOMTRACE).
        name='xtb-ch4-opt',
        desc='xtb.desc',
        fixture='xtb/ch4_opt.out',
        parse_args=('.', 'Geometry', 'SE', 'GFN2-xTB', '0'),
        expect={
            'TE': dict(keys={'TE': {'values': '-4.175217784720',
                                    'units': 'Hartree'}}),
            'HLGAP': dict(keys={'HLGAP': {'values': '17.346667996473',
                                          'units': 'eV'}}),
            'DIPOLE': dict(keys={'DIPOLE': {'units': 'Debye'}}),
            'GEOMTRACE][TEVEC][TIMEVEC][POSESCORE][CONFREL': dict(blocks=12, keys={
                'GEOMTRACE': {'size': '1 5 3',
                              'rowlabels': '1-C 2-H 3-H 4-H 5-H',
                              'units': 'Angstrom'},
                'TEVEC': {'units': 'Hartree'}}),
        },
    ),
    dict(
        # Optimization stopped at its cycle limit: xtb exits 0 and still
        # prints a result, which gensub turns into "not converged".
        name='xtb-ch4-notconverged',
        desc='xtb.desc',
        fixture='xtb/ch4_notconverged.out',
        parse_args=('.', 'Geometry', 'SE', 'GFN2-xTB', '0'),
        expect={
            'TE': dict(keys={'TE': {'units': 'Hartree'}}),
            'GEOMTRACE][TEVEC][TIMEVEC][POSESCORE][CONFREL': dict(blocks=3, keys={'GEOMTRACE': {
                'size': '1 5 3'}}),
        },
    ),
    dict(
        # GFN2-xTB --ohess water: charges, frequencies (3 real modes after
        # 6 rigid ones), IR, normal modes and thermochemistry.
        name='xtb-h2o-ohess',
        desc='xtb.desc',
        fixture='xtb/h2o_ohess.out',
        parse_args=('.', 'GeoVib', 'SE', 'GFN2-xTB', '0'),
        expect={
            'MULLIKEN': dict(keys={'MULLIKEN': {
                'size': '3', 'values': '-0.56474259 0.28237129 0.28237129',
                'units': 'e'}}),
            'VIBFREQ][VIBIR': dict(keys={
                'VIBFREQ': {'size': '9', 'units': 'cm-1'},
                'VIBIR': {'size': '9', 'units': 'KM/Mole'}}),
            'VIB': dict(keys={'VIB': {'size': '9 3 3',
                                      'units': 'Angstrom'}}),
            'EZEROPT': dict(keys={'EZEROPT': {
                'values': '0.020120859945', 'units': 'Hartree'}}),
            'ENTHALPY': dict(keys={'ENTHALPY': {
                'values': '-5.046642494166'}}),
            'EGIBBS': dict(keys={'EGIBBS': {'values': '-5.068041464462'}}),
            'ENTROPY][THERMOTEMP': dict(keys={
                'ENTROPY': {'values': '0.021399000000'},
                'THERMOTEMP': {'values': '298.15'}}),
        },
    ),
    dict(
        # Methane --ohess: 15 rows, 9 vibrations, the degenerate ones listed
        # individually.
        name='xtb-ch4-ohess',
        desc='xtb.desc',
        fixture='xtb/ch4_ohess.out',
        parse_args=('.', 'GeoVib', 'SE', 'GFN2-xTB', '0'),
        expect={
            'VIBFREQ][VIBIR': dict(keys={'VIBFREQ': {'size': '15'},
                                         'VIBIR': {'size': '15'}}),
            'VIB': dict(keys={'VIB': {'size': '15 5 3'}}),
        },
    ),
]


# ---------------------------------------------------------------------------
# File=-based parse types (the auxiliary-file scripts, e.g. gaussian-16.mo
# reading fort.7) are NOT modelled by eccejobmonitor_sim.py -- MsgSendFile
# ships the whole named file to the parser script in one piece, rather than
# a Begin/Skip/End-selected block from the job's stdout stream, so
# ``Desc.live_entries()`` deliberately excludes them (see its docstring) and
# none of the CASES above ever exercise one.
#
# These cases replay a real auxiliary file straight through the real script,
# bypassing the .desc/Begin/Skip/End machinery entirely, the same way
# run_expt_cases replays a real full output file through <Code>.expt.
#
# Regression for #160: G16 writes fort.7 as nothing but its archive entry
# ("1\1\GINC-...\\@") when the job has no MO coefficient block to punch
# (e.g. no pop=full) -- gaussian-16.mo's first loop then never finds the
# "(nDx.y)" Fortran-format marker line it waits for before reading orbital
# data, consumes the whole file, and used to print "size:\n0\n" for ORBENG,
# which PropertyInterpreter rejects as invalid XML ('rows' attribute = 0)
# and silently drops -- reported live from a real NH3 optimisation import.
# The fixture is that real fort.7, copied in verbatim.
MOFILE_CASES = [
    # CP2K Hirshfeld (#669): the table does not name its shape function, the
    # echoed input does.  No echo (an older or imported run) means CP2K's
    # default, GAUSSIAN, whose charges are kept under their own key.
    dict(
        name='cp2k-hirshfeld-density',
        script='cp2k.hirshfeldfile',
        fixture='cp2k/nacl_hirshfeld_density.cp2kout',
        parse_args=('.', 'Energy', 'QS', 'GPW', '0'),
        expect={'HIRSHFELD': {'size': '8', 'units': 'e'}},
        expect_no_keys={'HIRSHFELDGAUSS'},
    ),
    # Unrestricted: the spin moment is the column before the net charge (#592).
    dict(
        name='cp2k-hirshfeld-spin',
        script='cp2k.hirshfeldfile',
        fixture='cp2k/nio_u_hirshfeld_density.cp2kout',
        parse_args=('.', 'Energy', 'QS', 'GPW', '0'),
        expect={'HIRSHFELD': {'values': '-0.897 0.897', 'units': 'e'},
                'HIRSHFELDSPIN': {'size': '2', 'values': '1.087 0.913',
                                  'units': 'e'}},
        expect_no_keys={'HIRSHFELDGAUSS'},
    ),
    dict(
        name='cp2k-hirshfeld-spin-gaussian',
        script='cp2k.hirshfeldfile',
        fixture='cp2k/nio_u_opt.cp2kout',
        parse_args=('.', 'Energy', 'QS', 'GPW', '0'),
        expect={'HIRSHFELDGAUSS': {'size': '2', 'units': 'e'}},
        expect_no_keys={'HIRSHFELD', 'HIRSHFELDSPIN'},
    ),
    dict(
        name='cp2k-hirshfeld-gaussian-default',
        script='cp2k.hirshfeldfile',
        fixture='cp2k/si_scf.cp2kout',
        parse_args=('.', 'Energy', 'QS', 'GPW', '0'),
        expect={'HIRSHFELDGAUSS': {'size': '2', 'units': 'e'}},
        expect_no_keys={'HIRSHFELD'},
    ),
    # G16 relaxed scan structures (#410): the whole log, one frame per
    # "Optimization completed" (7 scan points).
    dict(
        name='g16-h2o2-scan-scangeom',
        script='gaussian-16.scangeom',
        fixture='gaussian-16/h2o2_dihedral_scan.log',
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        expect={'SCANGEOM': {'size': '1 4 3', 'columnlabels': 'X Y Z'}},
    ),
    # Rigid scans (#818): one job per structure, the title carries
    # "ecce-rigid-scan <kind> <value>"; the energy is each job's SCF Done.
    dict(
        name='g16-rigid-scan-bond',
        script='gaussian-16.rigidscan',
        fixture='gaussian-16/rigid_scan_h2.log',
        parse_args=('.', 'Energy', 'SCF', 'RHF', '0'),
        expect={
            'SCANCOORD': {'size': '6', 'units': 'Angstrom',
                          'values': '0.50000 0.70000 0.90000 1.10000 1.30000 1.50000'},
            'SCANENERGY': {'size': '6', 'units': 'Hartree',
                           'values': '-1.05080141 -1.12199496 -1.10836350 '
                                     '-1.07204568 -1.03154819 -0.99221713'},
            'SCANGEOM': {'size': '1 2 3', 'columnlabels': 'X Y Z'},
        },
    ),
    dict(
        name='g16-rigid-scan-torsion',
        script='gaussian-16.rigidscan',
        fixture='gaussian-16/rigid_scan_eth.log',
        parse_args=('.', 'Energy', 'SCF', 'RHF', '0'),
        expect={
            'SCANCOORD': {'size': '7', 'units': 'Degree',
                          'values': '-60.00000 -30.00000 0.00000 30.00000 '
                                    '60.00000 90.00000 120.00000'},
            'SCANENERGY': {'size': '7', 'units': 'Hartree'},
            'SCANGEOM': {'size': '1 8 3', 'columnlabels': 'X Y Z'},
        },
    ),
    # A plain optimisation has one "Optimization completed" too, but no
    # coordinate marked Scan: no frames, so no Relaxed Scan panel.
    dict(
        name='g16-h2co-opt-no-scangeom',
        script='gaussian-16.scangeom',
        fixture='gaussian-16/h2co_nosymm_opt.log',
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        expect={},
        expect_no_keys={'SCANGEOM'},
    ),
    # ORCA rigid scan (#818): the jobs ai.orca writes for H2 at six bond
    # lengths (HF/3-21G), run with real ORCA 6.1.1.
    dict(
        name='orca-h2-rigid-scan',
        script='orca.rigidscan',
        fixture='orca/h2_rigid_scan.out',
        parse_args=('.', 'Energy', 'SCF', 'RHF', '0'),
        expect={
            'SCANCOORD': {'values': '0.50000 0.70000 0.90000 1.10000 1.30000 1.50000', 'units': 'Angstrom'},
            'SCANENERGY': {'values': '-1.050801398304 -1.121994953418 -1.108363487183 -1.072045646817 '
                                     '-1.031548127625 -0.992217025127', 'units': 'Hartree'},
            'SCANGEOM': {'size': '1 2 3', 'columnlabels': 'X Y Z'},
        },
    ),
    # ORCA relaxed scan structures (#410): real ORCA 6.1.1 .allxyz of the
    # h2o2 dihedral scan (7 points); the last frame is point 7.
    dict(
        name='orca-h2o2-scan-scangeom',
        script='orca.scangeom',
        fixture='orca/h2o2_dihedral_scan.allxyz',
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        expect={'SCANGEOM': {'size': '1 4 3', 'columnlabels': 'X Y Z'}},
    ),
    # The IRC structures of the real ORCA HCN run (#417), a File= entry:
    # 21 frames, path order; this is the last (point +10).
    dict(
        name='orca-hcn-irc-ircgeom',
        script='orca.ircgeom',
        fixture='orca/hcn_irc_IRC_Full_trj.xyz',
        parse_args=('.', 'IRC', 'SCF', 'RHF', '0'),
        expect={'IRCGEOM': {'size': '1 3 3', 'columnlabels': 'X Y Z'}},
    ),
    dict(
        name='g16-nh3-opt-nopopfull-mofile',
        script='gaussian-16.mo',
        fixture='gaussian-16/nh3_opt_nopopfull.fort7',
        parse_args=('.', 'Geometry', 'SCF', 'RHF', '0'),
        # The fix: no MO data in the file -> emit nothing, not rows=0.
        expect_no_keys={'ORBENG', 'ORBENGBETA', 'MO', 'MOBETA'},
    ),
    dict(
        name='g16-h2o-mo-popfull-mofile',
        script='gaussian-16.mo',
        fixture='gaussian-16/h2o_mo_popfull.fort7',
        parse_args=('.', 'Energy', 'SCF', 'RHF', '0'),
        # Positive control: a fort.7 that DOES carry a punched MO block
        # must still emit ORBENG/MO normally after the #160 fix.
        expect={
            'ORBENG': {'size': '5', 'units': 'Hartree'},
            'MO': {'size': '5 5'},
        },
    ),
    # An IRC job punches the MOs of its last path point into fort.7 (#751);
    # real G16 run, HCN IRC HF/3-21G, last point is the HNC side.
    dict(
        name='g16-hcn-irc-mofile',
        script='gaussian-16.mo',
        fixture='gaussian-16/hcn_irc_mo.fort7',
        parse_args=('.', 'IRC', 'SCF', 'RHF', '0'),
        expect={
            'ORBENG': {'size': '20', 'units': 'Hartree'},
            'MO': {'size': '20 20'},
        },
    ),
    # The MSD of the NaCl-dissolving example (#544): three ECCE-MDMSD
    # records (NA, CL, SOL, ~1250 characters each) from the mdanalysis
    # program become one MDMSD vector of three strings.
    dict(
        name='gromacs-nacl-mdmsd',
        script='gromacs.md',
        fixture='gromacs/nacl_dissolving_ecce-parse-md.txt',
        parse_args=('.', 'Dynamics', 'MD', 'none', '0'),
        expect={'MDMSD': {'size': '3', 'rowlabels': '1 2 3'}},
        expect_no_keys={'MDSPEED'},
    ),
    # `task esp` after an SCF task (Theory Details tick box, #272): the
    # fit goes to <job>.q, read as a File= entry.  Real NWChem 7.2.3,
    # H2O HF/6-31G*; the charges sum to zero.
    dict(
        name='nwchem-h2o-esp-q',
        script='nwchem.esp',
        fixture='nwchem/h2o_esp.q',
        parse_args=('.', 'Energy', 'SCF', 'RHF', '0'),
        expect={'ESPCHARGE': {'size': '3 1', 'columnlabels': 'ESP',
                              'units': 'e'}},
    ),
    # NWChem thermochemistry and COSMO live only in stdout, read as a
    # File= entry (nwchem.desc), so they are replayed here.
    # Printed: E = -74.963023129097 (SCF), corrections 0.028561 / 0.029505
    # au, S = 45.039 cal/mol-K at 298.15 K.
    #   ETHERM   = E + 0.028561 = -74.934462129
    #   ENTHALPY = E + 0.029505 = -74.933518129
    #   T*S      = 45.039 * 298.15 / 1000 / 627.509474 = 0.0213994822
    #   EGIBBS   = ENTHALPY - T*S = -74.954917611
    dict(
        name='nwchem-h2o-freq-thermo-stdout',
        script='nwchem.thermo',
        fixture='nwchem/h2o_freq_thermo.nwout',
        parse_args=('.', 'Vibration', 'SCF', 'RHF', '0'),
        expect={
            'EZEROPT': {'values': '0.025729', 'units': 'Hartree'},
            'ETHERM': {'values': '-74.93446213', 'units': 'Hartree'},
            'ENTHALPY': {'values': '-74.93351813', 'units': 'Hartree'},
            'ENTROPY': {'values': '0.02139948', 'units': 'Hartree'},
            'EGIBBS': {'values': '-74.95491761', 'units': 'Hartree'},
            'THERMOTEMP': {'values': '298.15', 'units': 'Kelvin'},
        },
        expect_no_keys={'ESOLV'},
    ),
    # COSMO: gas -76.408731344414, sol -76.420535365515 (printed), so
    # ESOLV = sol - gas = -0.011804021101 Hartree (-7.41 kcal/mol, the
    # magnitude NWChem prints as "(electrostatic) solvation energy").
    dict(
        name='nwchem-h2o-cosmo-stdout',
        script='nwchem.thermo',
        fixture='nwchem/h2o_cosmo.nwout',
        parse_args=('.', 'Energy', 'DFT', 'B3LYP', '0'),
        # "dielectric constant -eps- = 78.40"; NWChem names no solvent
        # ("solvname_long: unknown"), so the dielectric is the label.
        expect={'ESOLV': {'values': '-0.0118040211', 'units': 'Hartree'},
                'SOLVMODEL': {'values': 'COSMO, ε = 78.4', 'units': 'NA'}},
        expect_no_keys={'EGIBBS', 'ENTHALPY'},
    ),
    dict(
        name='nwchem-oh-uccsdt-tce-stdout',
        script='nwchem.thermo',
        fixture='nwchem/oh_uccsdt.nwout',
        parse_args=('.', 'Energy', 'CC', 'UCCSD(T)', '0'),
        expect={
            'ECCSD': {'values': '-75.535653661891132', 'units': 'Hartree'},
            'ECCSDTPERT': {'values': '-75.536959896003580',
                           'units': 'Hartree'},
            'ECCSDTPERT2': {'values': '-75.537040756007514',
                            'units': 'Hartree'},
            'CORRELTN': {'values': '-0.153511006591657',
                         'units': 'Hartree'},
        },
        expect_no_keys={'EMP2'},
    ),
]


# ---------------------------------------------------------------------------
# Documented, accepted deviations.  Anything NOT listed here fails the suite.
# Each entry must carry a reason; a stale entry (one that no longer applies)
# is itself reported as a failure, so this list cannot rot silently.
# ---------------------------------------------------------------------------

# Begin-string collisions.  PDFileRead keys %gPdTable by the literal Begin
# string and "silently ignore[s] duplicate parse handles", so the second and
# later entries are never stored and can never match.
KNOWN_COLLISIONS = {
    ('gaussian-16.desc', 'EUMP2'):
        "[EMP22][EMP2VEC] duplicates [EMP21][EMP2VEC]'s Begin. Harmless: both "
        "name the same Script (gaussian-16.energy), which picks its output "
        "key from the matched line, so the surviving entry does the work of "
        "both.",
    ('gaussian-09.desc', 'EUMP2'):
        "Same duplicated-MP2-entry shape as gaussian-16.desc; harmless for "
        "the same reason.",
    ('gaussian-03.desc', 'EUMP2'):
        "Same duplicated-MP2-entry shape as gaussian-16.desc; harmless for "
        "the same reason.",
    ('gamess-uk.desc', 'total energy'):
        "[TENERGY] (Frequency=first) duplicates [TEVEC]'s Begin (Frequency="
        "all), so only [TEVEC] survives. Harmless, and in fact the pattern "
        "CLAUDE.md recommends: the one script gamess-uk.te emits both TE and "
        "TEVEC on every invocation, so the scalar TE ends up holding the last "
        "value while TEVEC accumulates the whole trace. Nothing is lost by "
        "[TENERGY] being dropped -- but note the dropped entry is the one "
        "that asked for Frequency=first, so the surviving behaviour is "
        "Frequency=all. (No fixture yet; found by the .desc lint.)",
    ('gaussian-98.desc', 'EUMP2'):
        "Same duplicated-MP2-entry shape as gaussian-16.desc; harmless for "
        "the same reason.",
}

# Parse types that fire but whose script legitimately emits no property.
KNOWN_SILENT_SCRIPTS = {
    'cp2k.startgeom': 'Keeps the starting structure for cp2k.geomtrace.',
    'mopac.startheat': 'Keeps the start energy for mopac.energy.',
    'gaussian-16.scfnotmet': 'Only leaves a note for gaussian-16.energy, which '
                             'stores the step as not converged (#706).',
    'qe.frametime': 'Only stashes the time of an MD frame; qe.geomtrace '
                    'publishes it with the positions (#153).',
    'gaussian-16.anharmorder': 'Only leaves the anharmonic mode numbering for '
                               'gaussian-16.vibalpha.',
    'gaussian-16.routeflag': 'Only leaves a flag file for gaussian-16.excited '
                             'and gaussian-16.energy (Opt TD, #521).',
    'gaussian-16.null': 'A deliberate no-op; the entry exists only to consume '
                        'a block of output so other Begins do not match '
                        'inside it.',
    'gaussian-09.null': 'Deliberate no-op (see gaussian-16.null).',
    'gaussian-03.null': 'Deliberate no-op (see gaussian-16.null).',
    'nwchem.null': 'Deliberate no-op (see gaussian-16.null).',
    'orca.null': 'Deliberate no-op (see gaussian-16.null).',
    'orca.cisde': 'Only leaves the excitation energy DE(CIS) for orca.energy, '
                  'which takes it off the final energy: TE is the ground state.',
    'gaussian-16.geomtrace-input': 'Holds the Input/Z-Matrix block in a side '
                     'file; the Standard block (gaussian-16.geomtrace) or '
                     '"Symmetry turned off" (-flush) publishes it (#498).',
    'nwchem.symlab': 'Emits no property by design: it writes the symmetry '
                     'labels to a side file ("$key/parseSym", $key being '
                     'argv[1] = the job directory) for other scripts to read.',
}

# Parse types whose script intentionally emits property keys that share
# nothing with the type's own bracket names.  A .desc type name is only a
# section label for JCode::parseScript (which looks up Script= by the text
# before the first ']'), so it is allowed to differ from the property key --
# but when it does, nothing but a human reading the script says which key
# actually lands in the property store.  That is how #84 hid, so every case
# has to be written down here with its reason.  Keyed by (desc, parse type).
KNOWN_KEY_ALIASES = {
    ('nwchem.desc', 'LATVECCPTRACE'):
        "Script=nwchem.latvec emits the property key LATTICEVEC; "
        "LATVECCPTRACE is this entry's section label, distinguishing the "
        "Car-Parrinello per-step cell from LATVECPROP/LATVECTRACE, which "
        "use the same script and the same emitted key for the "
        "task_energy and task_gradient tags.",
    ('gaussian-16.desc', 'POLARIZ1][HYPERPOL1'):
        "Script=gaussian-16.db parses Gaussian's archive block and emits "
        "whatever it finds there (TE, ESCF, CPUSEC, S2, S2A, POLARIZ, ...); "
        "the bracket names are just this entry's section label.",
    ('gaussian-16.desc', 'POLARIZ2][HYPERPOL1'):
        "Same script and reason as POLARIZ1][HYPERPOL1: in a job without "
        "polar= the archive block yields only CPUSEC/ESCF.",
    ('gaussian-16.desc', 'FERMICON'):
        "Script=gaussian-16.fermicon emits the property key FERMI; FERMICON "
        "is the section label only.",
    ('nwchem.desc', 'MOLAB1'):
        "Script=nwchem.molab emits ORBSYM / ORBSYMBETA; the MOLAB<n> names "
        "are section labels distinguishing several .desc entries that share "
        "the one script.",
    ('nwchem.desc', 'MOLAB2'): "See MOLAB1.",
    ('nwchem.desc', 'MOLAB3'): "See MOLAB1.",
    ('nwchem.desc', 'MOLAB4'): "See MOLAB1.",
    ('nwchem.desc', 'MOLAB5'): "See MOLAB1.",
    ('nwchem.desc', 'GEOMPROP'):
        "Script=nwchem.geomtrace emits GEOMTRACE; GEOMPROP is the section "
        "label for the coordinates printed by a property task.",
    ('nwchem.desc', 'GEOMHESS'):
        "Script=nwchem.geomtrace emits GEOMTRACE; GEOMHESS is the section "
        "label for the coordinates printed by a frequency task.",
    ('nwchem.desc', 'GEOMCAR'):
        "Script=nwchem.geomtrace emits GEOMTRACE; GEOMCAR is the section "
        "label for the plane-wave (nwpw) cartesian coordinate block.",
    ('nwchem.desc', 'SPINDIPOLE'):
        "Script=nwchem.spindipole emits DIPOLETENSOR and DIPOLEEIGVAL, "
        "which are the property names data/client/config/properties "
        "actually declares (SPINDIPOLE is not a property name at all); "
        "SPINDIPOLE is this entry's section label only.",
    ('nwchem.desc', 'TEPROP'):
        "Script=nwchem.te emits TE; TEPROP is the section label for the "
        "energy printed by a property task.",
}

# Parse types known never to fire on any fixture we have, with the reason.
# Listed here they are reported but do not fail; if one starts firing, the
# suite fails so the note can be removed.
KNOWN_DEAD = {
    ('gaussian-16.desc', 'CPUSEC'):
        "Standalone [CPUSEC] entry never fires: its Begin 'Job cpu time\\:' "
        "sits inside the region consumed by another parse type on every real "
        "job we have. The same data is captured by gaussian-16.db, so this is "
        "harmless -- but the entry is dead code.",

    #  The four below are NWChem MO-symmetry entries that cannot match any
    #  output NWChem produces, established by listing every variant the
    #  fixtures actually contain:
    #
    #    %begin%molecular orbital symmetries RHF
    #    %begin%molecular orbital symmetries UHF alpha
    #    %begin%molecular orbital symmetries UHF beta
    #    %begin%molecular orbital symmetries dft alpha
    #    %begin%molecular orbital symmetries dft beta
    #
    #  All five are covered by sibling entries that do fire. NWChem always
    #  qualifies the tag with the method, so the unqualified fallbacks can
    #  never match -- they are harmless legacy, not a gap.
    ('nwchem.desc', 'MOLAB6'):
        "Begin 'begin%molecular orbital symmetries alpha%' has no method "
        "qualifier. NWChem always writes one (UHF alpha / dft alpha), and "
        "both of those have their own entries, which fire.",
    ('nwchem.desc', 'MOLAB7'):
        "Begin 'begin%molecular orbital symmetries beta%' has no method "
        "qualifier. Same as MOLAB6: UHF beta and dft beta both have entries "
        "that fire.",
    ('nwchem.desc', 'MOLAB8'):
        "Begin 'begin%molecular orbital symmetries%' requires a literal '%' "
        "straight after 'symmetries'. Every real tag has a method qualifier "
        "there instead (' RHF%', ' UHF alpha%', ...), so this catch-all "
        "cannot match anything.",
    ('nwchem.desc', 'EZEROPT'):
        "Begin 'begin%zero point' is an ecce_print tag that NWChem 7.2.3 "
        "never writes. Checked by running a real SCF frequency job with "
        "ecce_print: the trace carries frequencies, normal modes and "
        "intensities but NO thermochemistry keys at all, and neither the "
        "trace nor the stdout contains the words 'zero point'. Was "
        "classified as merely uncovered until that was actually run. "
        "It may have worked against a PNNL-era NWChem; it cannot now.",
    ('nwchem.desc', 'ORBSYM'):
        "Begin contains the literal text 'NOT SUPPORTED', which no output "
        "will ever contain. Deliberately disabled in place rather than "
        "deleted; leave it that way unless orbital symmetries are wired up.",

    #  gaussian-16: an alternate SPELLING whose sibling already fires.
    ('gaussian-16.desc', 'ESCF2][ESCFVEC'):
        "Begin 'SCF DONE\\:' is an all-caps variant; Gaussian 16 writes "
        "'SCF Done:', which [ESCF1][ESCFVEC] above matches with the same "
        "script and the same keys. Harmless legacy alternate spelling.",
}


# ---------------------------------------------------------------------------
# Entries that are fine but have no fixture exercising them. Unlike
# KNOWN_DEAD these SHOULD fire once someone contributes the right output --
# recorded so the coverage report distinguishes "we never tested this" from
# "this can never work", which is the distinction that matters when a
# property turns out to be missing in the field.
UNCOVERED = {
    #  Still UNCOVERED rather than dead, but with a caveat worth having.
    #  An attempt to produce a fixture on 2026-09-22 -- a Gaussian-basis
    #  periodic SCF ("system crystal", LiH, STO-3G) against NWChem 7.2.3
    #  -- printed lattice parameters to stdout and emitted NO lattice
    #  tags into the ecce_print trace at all. That run also failed (exit
    #  3) before finishing, so it does not prove these are dead the way
    #  the EZEROPT run did; it does mean a fixture is harder to come by
    #  than "run something periodic", and that the only path OBSERVED to
    #  emit lattice vectors into the trace is Car-Parrinello, which
    #  LATVECCPTRACE already covers. Anyone picking this up should start
    #  by establishing whether the task_energy/task_gradient/task_hessian
    #  variants are reachable at all before building a fixture for them.
    ('nwchem.desc', 'LATVECNULL'):
        "Lattice vectors from a hessian/energy task. Needs a PERIODIC "
        "hessian or single-point fixture; the only periodic fixture we have "
        "is Car-Parrinello, which LATVECCPTRACE handles. See the note "
        "above: a periodic Gaussian-basis run emitted no lattice tags.",
    ('nwchem.desc', 'LATVECPROP'):
        "Lattice vectors from a plain energy task. Same missing fixture as "
        "LATVECNULL.",
    ('nwchem.desc', 'LATVECTRACE'):
        "Per-step lattice vectors from a gradient task, i.e. a periodic "
        "geometry optimisation. Same missing fixture.",


    #  gaussian-16: alternate output FORMS. Each has a sibling entry that
    #  fires on the form our fixtures actually contain, so these are only
    #  reachable with different Gaussian input options.
    ('qe.desc', 'DOSELEMENT][DOSELEMENTALPHA][DOSELEMENTBETA][DOS][DOSALPHA]'
                '[DOSBETA][VALENCETOP][CONDUCTIONBOTTOM'):
        "The densities by element that the job script appends after "
        "projwfc.x; the qe_pdos test runs this entry on real ones.",
    ('orca.desc', 'CONFREL][GEOMTRACE][TE'):
        "A GOAT ensemble, which gensub appends to the output; "
        "orca_goat_test.py runs this entry on a real one.",
    ('gaussian-16.desc', 'ORBOCC2][ORBOCCBETA'):
        "Reads 'Molecular Orbital Coefficients', which Gaussian prints only "
        "under pop=full. [ORBOCC1] covers the default output.",
    ('gaussian-16.desc', 'NULL3'):
        "Guard entry for 'Making orbital integer symmetry', which our "
        "fixtures do not trigger.",
    ('gaussian-16.desc', 'GEOMTRACE'):
        "The 'Z-Matrix orientation:' variant, printed only for Z-matrix "
        "input. The 'Input/Standard orientation:' siblings fire.",
    ('gaussian-16.desc', 'DIPOLE1'):
        "The 'Dipole moment=' archive-section form; [DIPOLE2] covers the "
        "form our fixtures print.",
    ('gaussian-16.desc', 'POLARIZ2][HYPERPOL1'):
        "Polarizability and hyperpolarizability from the archive block; "
        "needs a polar= job.",

    #  gaussian-16: theories no fixture uses. These are not suspicious --
    #  each needs a job run at that level of theory.
    ('gaussian-16.desc', 'NPASPIN'):
        "Needs an open-shell Pop=NBO/NPA job; the synthetic log in "
        "g16_npa_open_shell_test.py covers it.",
    ('gaussian-16.desc', 'EMP4SDTQ][EMP4SDTQVEC'): "Needs an MP4(SDTQ) job.",
    ('gaussian-16.desc', 'EMP5][EMP5VEC'): "Needs an MP5 job.",
    ('gaussian-16.desc', 'ECISD][ECISDVEC'): "Needs a CISD job.",
    ('gaussian-16.desc', 'ECIS][ECISVEC'): "Needs a CIS job.",
    ('gaussian-16.desc', 'ECNDO1][ECNDOVEC'): "Needs an RHF CNDO job.",
    ('gaussian-16.desc', 'ECNDO2][ECNDOVEC'): "Needs a UHF CNDO job.",
    ('gaussian-16.desc', 'EINDO1][EINDOVEC'): "Needs an RHF INDO job.",
    ('gaussian-16.desc', 'EINDO2][EINDOVEC'): "Needs a UHF INDO job.",
    ('gaussian-16.desc', 'EMINDO31][EMINDO3VEC'): "Needs an RHF MINDO/3 job.",
    ('gaussian-16.desc', 'EMINDO32][EMINDO3VEC'): "Needs a UHF MINDO/3 job.",
    ('gaussian-16.desc', 'EMNDO1][EMNDOVEC'): "Needs an RHF MNDO job.",
    ('gaussian-16.desc', 'EMNDO2][EMNDOVEC'): "Needs a UHF MNDO job.",
    ('gaussian-16.desc', 'EAM11][EAM1VEC'): "Needs an RHF AM1 job.",
    ('gaussian-16.desc', 'EAM12][EAM1VEC'): "Needs a UHF AM1 job.",
    ('gaussian-16.desc', 'EPM31][EPM3VEC'): "Needs an RHF PM3 job.",
    ('gaussian-16.desc', 'EPM32][EPM3VEC'): "Needs a UHF PM3 job.",
    # The counterpoise block is written by the job script after the fragment
    # runs; tests/launch/counterpoise*_test.py run such jobs end to end.
    ('ecceqm.desc', 'EINTCP][EINTRAW][EBSSE][CPTABLE][SCANCP][SCANRAW][SCANBSSE][SCANCPTOTAL'):
        "Needs a counterpoise job (dimer + ghost fragments).",
    ('orca.desc', 'EINTCP][EINTRAW][EBSSE][CPTABLE][SCANCP][SCANRAW][SCANBSSE][SCANCPTOTAL'):
        "Needs a counterpoise job (dimer + ghost fragments).",
    ('gaussian-16.desc', 'EINTCP][EINTRAW][EBSSE][CPTABLE'):
        "Needs a Gaussian Counterpoise= job.",
}


# ---------------------------------------------------------------------------
# Cases where TEVEC legitimately has more steps than GEOMTRACE.
# Should stay empty: see the invariant check in run_tests.py. An entry here
# means a real code prints more per-cycle energies than geometries, and the
# GUI consequence (atoms collapsing to the origin) has to be handled some
# other way.
# ---------------------------------------------------------------------------
KNOWN_LONG_TEVEC = {}
