my ($in, $gbw, $xyz, $dst) = @ARGV;
open(my $fh, "<", $in) or exit 1;
my (@o, $skip, $chg, $mult);
while (<$fh>) {
  if ($skip) { $skip = 0 if /^\s*end\b/i; next; }
  if (/^\s*%irc\b/i) { $skip = 1 unless /\bend\s*$/i; next; }
  if (/^\s*\*\s*(?:xyz|xyzfile|int|gzmt)\s+(-?\d+)\s+(\d+)/i) { ($chg, $mult) = ($1, $2); last; }
  s/\bIRC\b/MOREAD NoIter/i if /^\s*!/;
  push(@o, $_);
}
exit 1 unless defined $chg;
open(my $oh, ">", $dst) or exit 1;
print $oh @o, "%moinp \"$gbw\"\n* xyzfile $chg $mult $xyz\n";
