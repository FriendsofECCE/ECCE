# Gaussian basis-translator inputs

`hcl.echo` is the `.gbs.tmp` written by the original `Gaussian-16.expt`
when importing `../gaussian-16/hcl_ccpvtz_gfinput.log`. `hcl.frag` is its
fragment, and `hcl.perl.gbs` is the original Perl translator's output.
The real calculation's provenance is recorded with that source fixture.
Unrelated executable locations in the echo are elided as `<g16>`; the
original Perl translator produces identical bytes before and after that
input cleanup. No chemistry calculation was rerun to create these files.

`clean.echo` and `clean.frag` are crafted from `rdGaussianGBS.pm`'s grammar.
`decoy.echo` prepends NBSP-led decoys and a comment carrying a stray 0xff;
its Perl answer is identical to `clean.echo`'s. The registered
`parsers_gaussian_expt_basis` test asserts that identity as well as both
cases' captured Perl stdout, stderr, status and side files.

`gaussian_expt_basis_test.py --capture TREE` must point at an unmodified
original-Perl tree. It regenerates `expected/gaussian-expt-basis-bytes.json`;
the normal test compares the Python translator and both modes of the
shared writer to that frozen capture. Crafted mutations exercise the
reader's regex, split and numeric sites with NBSP, an Arabic-Indic digit,
Å, `*****`, `3x`, an empty value and 0xff. They also cover the writer's
library filters, ECP formatting and auxiliary basis sections.
