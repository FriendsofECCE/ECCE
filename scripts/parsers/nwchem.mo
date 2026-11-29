#!/usr/bin/env python3
###############################################################################
#
#
#
# Purpose:
#   Parse MO MOBETA properties.
#
# Description:
#
###############################################################################
# This script provides either MO and MOBETA
########################################################################
# get and print the orbital occupations.  
########################################################################
# Is this a beta MO?
# The number of MOs in a block may be alpha, beta, or ROHF. The MO tool
# assumes a square matrix; keep the trace's actual nmo and nbas dimensions.

from nwchem_parse import main

main('mo')
