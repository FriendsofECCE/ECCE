# A reaction over several steps: joining IRCs

A reaction that goes through an intermediate has more than one transition
state, and one IRC calculation covers only one of them. In the **IRC Path**
panel you can join the IRCs of the steps into one path and read the whole
reaction in one plot.

1. Open the **IRC Path** panel of the IRC of the first step.
2. Press **Add next step...** and choose the IRC of the next step. It must be an IRC
   of the same molecule (the same atoms).
3. Repeat for further steps. **Remove last step** takes the step added last
   off again.

ECCE puts each IRC in the right direction. If the next IRC starts at the
product side, it is turned round, and the status line says so. The two halves
of one IRC can be added in either order: the half that ends where the path so
far starts is put first, and the point they share is named the transition
state. The ends must
agree: the energies within about 5 kJ/mol and the structures after fitting
within 0.2 Å. If they do not, ECCE tells you there is a gap and asks whether to
join anyway. It warns and never blocks; a path with a gap is only as good as
the gap is small.

## Reading the plot

The curve is the energy of the whole reaction, relative to the first reactant,
along the length of the path. The points are named:

- **Reactant**: the first point, where the energy is zero.
- **TS** (numbered TS 1, TS 2 when there are several): a transition state. It is
  the top of a hill, the barrier the molecule has to climb to get from one side
  to the other.
- **Intermediate**: the bottom of a valley between two hills, a molecule that
  exists for a while before it goes on.
- **Product**: the last point.

Each hill is one step of the reaction. The step with the highest barrier is the
slowest one and sets the speed of the whole reaction; this is the
rate-determining step. For a step, the barrier is the height of its TS above
the intermediate (or reactant) just before it. Read it from the table, or from
the plot as the vertical distance from the foot of the hill to its top. Do not
read the barrier as the TS height above the first reactant unless the step
starts there: with an intermediate in the path the two are different numbers.

The table gets a column **Step, point**: the number of the step and the name of
a stationary point. **Export .csv** writes the step and the name as well. The
script command `ircpng` saves the plot as a picture.

Not available on a joined path: the orbital panels (the orbitals are stored per
calculation, so **MOs** and **MO Diagram** do not follow a point of the joined
path; the panel says so).
