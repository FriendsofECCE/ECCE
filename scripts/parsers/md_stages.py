"""The stages of a molecular dynamics run, for every MD code ECCE writes.

The order and the ensembles are those of a GROMACS study (Optimize, Equilibrate,
Dynamics): minimise, NVT to reach the temperature, NVT or NPT to settle, then
production.  A code's ai.* gives its key prefix ("ES.Runtype.LAMMPS.") and
writes the stages in its own language; what they mean is decided here only."""
from collections import namedtuple

# ensemble is '' for the minimisation.  start and end are kelvin, the target of
# the thermostat; for NVE start is the temperature the velocities are made at.
# press is (start, end) in bar where the pressure changes or has changed, None
# for the pressure of the settings.
Stage = namedtuple('Stage', 'name steps ensemble start end press', defaults=(None,))
MARK = '# ecce-stage '      # the line before each stage in a deck of several


def read(ai, prefix):
    """The stages AI's settings ask for, production last.  AI is a Generator
    with value, flag, choice, positive and count."""
    final = ai.choice(prefix + 'Ensemble', b'NVT', (b'NVE', b'NVT', b'NPT'))
    target = ai.positive(prefix + 'Temperature', b'300.0', b'the temperature', final == b'NVE')
    stages = []
    # A run that continues another one is past the stages before production.
    fresh = not ai.value(prefix + 'ContinueFrom').strip()
    if fresh and ai.flag(prefix + 'StageMinimise'):
        stages.append(Stage('minimisation', ai.count(prefix + 'MaxSteps', b'5000', b'the maximum number of steps'), b'', 0.0, 0.0))
    if fresh and ai.flag(prefix + 'StageHeating'):
        steps = ai.count(prefix + 'HeatingSteps', b'10000', b'the number of heating steps')
        begin = ai.positive(prefix + 'HeatingFrom', b'10.0', b'the temperature the heating starts from')
        if target <= 0:
            ai.error(b'heating needs a temperature above 0 K to heat to')
        stages.append(Stage('heating', steps, b'NVT', begin, target))
    if fresh and ai.flag(prefix + 'StageEquilibrate'):
        steps = ai.count(prefix + 'EquilibrationSteps', b'10000', b'the number of equilibration steps')
        ensemble = ai.choice(prefix + 'EquilibrationEnsemble', b'NVT', (b'NVT', b'NPT'))
        if target <= 0:
            ai.error(b'equilibration needs a temperature above 0 K')
        stages.append(Stage('equilibration', steps, ensemble, target, target))
    end = target
    if final != b'NVE' and ai.flag(prefix + 'TemperatureRamp'):
        end = ai.positive(prefix + 'FinalTemperature', b'300.0', b'the temperature at the end')
    press = None
    if final == b'NPT' and ai.flag(prefix + 'PressureRamp'):
        press = tuple(ai.real(prefix + k, b'1.0', what) for k, what in (
            ('Pressure', b'the pressure'), ('FinalPressure', b'the pressure at the end')))
    steps = ai.count(prefix + 'Steps', b'10000', b'the number of steps')
    # The averages belong to the hold, not to the change before it.
    if (end != target or press) and ai.value(prefix + 'HoldSteps').strip() not in (b'', b'0'):
        if not fresh:
            ai.error(b'a continued run can change the temperature or pressure or hold them, not both; set the steps to hold to 0')
        stages.append(Stage('ramp', steps, final, target, end, press))
        steps = ai.count(prefix + 'HoldSteps', b'0', b'the number of steps to hold')
        target, press = end, press and (press[1], press[1])
    stages.append(Stage('production', steps, final, target, end, press))
    return stages


def production_start(stages):
    """The step production begins at; a minimisation takes no time."""
    return sum(s.steps for s in stages[:-1] if s.ensemble)


def mark(stages, stage):
    """The comment before STAGE.  Each one of the dynamics names the step where
    production begins; the averages are taken from there (MDPRODSTART)."""
    text = MARK + stage.name
    if stage.ensemble:
        text += ' %s step %d' % ('from' if stage is stages[-1] else 'before', production_start(stages))
    return text.encode()
