---
type: pitfall
title: "Gaussian ModRedundant: 'B 1 2 1.5 F' sets the value and does not hold it"
area: codereg
paths: [scripts/parsers/ai.gauss16, scripts/parsers/ai.gauss09, scripts/parsers/ai.gauss03, scripts/parsers/ai.gauss98]
issues: [393]
---
With a value on the line Gaussian (09 and 16, asked) reads action B and ignores
`F`; the output lists the coordinate as "estimate D2E/DX2" and not "Frozen", and
the optimisation runs without the constraint. A hold is two lines: `B 1 2 1.5`,
then `B 1 2 F`. `tests/gaussian_scan/run_tests.py` asks Gaussian where it is
installed. A scan (`S n step`) carries no value.
