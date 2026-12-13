"""Byte-preserving UPF functional names used to select compatible potentials."""
import re

# pw.x stops with "conflicting values for icorr" (or iexch, igcx, igcc)
# when pseudopotentials disagree. Share comparable header names between
# ai.qe's potential selection and verifyinput's deck checks so they cannot drift.
# pw.x prints exchange, correlation, gradient exchange and correlation.
# Anything not listed is compared by those four parts.
FOUR = {
    b'SLA PW PBX PBC': b'PBE', b'SLA PW PSX PSC': b'PBESOL',
    b'SLA PW RPB PBC': b'REVPBE', b'SLA PZ NOGX NOGC': b'PZ',
    b'SLA PW NOGX NOGC': b'PW', b'SLA LYP B88 BLYP': b'BLYP',
    b'SLA PW GGX GGC': b'PW91',
}
ALIAS = {b'LDA': b'PZ', b'SLA PZ': b'PZ'}


def canonical(value):
    if value is None:
        return b''
    tokens = value.upper().split()
    if len(tokens) >= 4:
        # Old UPF files spell the gradient parts of PBE as "PBE PBE".
        if tokens[2] == b'PBE':
            tokens[2] = b'PBX'
        if tokens[3] == b'PBE':
            tokens[3] = b'PBC'
        four = b' '.join(tokens[:4])
        return FOUR.get(four, four)
    name = b' '.join(tokens)
    return ALIAS.get(name, name)


def of_file(path):
    # Only the header is read; unreadable or unrecognised files return empty.
    try:
        with open(path, 'rb') as handle:
            for n, line in enumerate(handle):
                if n >= 400:
                    break
                match = re.search(rb'\bfunctional\s*=\s*"([^"]*)"', line, re.I)
                if not match:
                    match = re.search(rb'^\s*(.*?)\s+Exchange-Correlation functional', line, re.I)
                if match:
                    return canonical(match.group(1))
    except OSError:
        pass
    return b''
