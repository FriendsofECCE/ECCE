# Your first Gaussian 16 calculation

**Purpose:** see how a chloride ion and bromomethane meet before they react.
This is the starting point of the SN2 reaction
Cl⁻ + CH₃Br → CH₃Cl + Br⁻.

Gaussian 16 is a program for molecules and their reactions. It needs a
licence, and your site installs it; see
[Running codes on Linux](running-codes-on-linux.md#gaussian).

## Steps

1. **Open the example.** In the Organizer, choose **File > Open Example
   Calculations**, select **Workflows** and click **OK**. Open the SN2
   reaction in the project `Examples/Workflows`.
2. **Copy it.** Select `sn2_reactant` and choose **Edit > New from This >
   Duplicate**. The copy has the same molecule and settings and has not been
   run.
3. **Read the settings.** Select the copy and click **Editor**. It should show
   **Theory:** `RDFT`, **Runtype:** `GeoVib`, the basis set `6-31+G*`,
   **Charge:** −1 and **Spin Mult.:** Singlet. The `+` adds wide functions,
   which a negative ion needs. The functional, B3LYP, is in **Theory
   Details...**.
4. **Check and launch.** Click **Verify**, choose **File > Save** and click
   **Launch...**. Choose the machine that has Gaussian 16 and click
   **Launch**.
5. **Look.** When the state is **Complete**, click **Viewer** and use the
   **Properties** menu.

## What to look at

- **The structure.** The chloride ion sits behind the carbon atom, opposite
  the bromine. The new bond will form there while the old one breaks.
- **Vibrational Frequencies.** The lowest is at 106 cm⁻¹ and none is
  imaginary, so the complex is a minimum and not a transition state. The low
  ones are the two partners moving against each other.
- **The next step.** Open the transition state in the same example. It has
  one imaginary frequency: the motion that turns reactants into products.

## Forces without analytic gradients

Some methods, such as CCSD(T), have no analytic forces. For the run type
Gradient, **Runtype Details...** then has **Finite Difference**: the forces
come from energies at slightly moved atoms. **FD Step Size:** is how far the
atoms are moved; 0.01 Å is Gaussian's own default. A much smaller step makes
the forces noisy, a much larger one makes them inexact.

## A common mistake

Forgetting the charge. For Cl⁻ and CH₃Br together, **Charge:** must be −1. At
0 the molecule has an odd number of electrons and cannot be a singlet;
**Verify** tells you so before you launch.

## Where next

- [Workflows](workflows.md): the whole reaction as linked calculations.
- [The IRC path](irc-path-joined.md): from reactants to products.
