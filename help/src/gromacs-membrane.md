# A membrane, step by step

This tutorial makes a membrane of DPPC, a lipid with two saturated tails, in
salt water at 323 K, and measures two things: the area each lipid takes, and
the thickness of the membrane. The membrane has two layers (leaflets) of 64
lipids. The model is Martini 3, in which a bead stands for a few atoms.

The long run is 30 ns. On 4 cores of a desktop computer, runs like this one made 2000
to 5000 ns a day, so it takes about 10 to 20 minutes.

You need GROMACS on this computer, registered for `localhost`; see
[Your first GROMACS calculation](gromacs-first-calculation.md#what-you-need).
[Preparing a protein for GROMACS](gromacs-prepare.md#a-membrane-of-beads-martini-3)
describes the settings of the membrane.

## Why beads

About four heavy atoms, or four water molecules, are one bead. A DPPC molecule has
130 atoms but 12 beads. This membrane has 3498 beads; with all atoms it would
be about 40 000 particles.

- **What it buys: time.** There are fewer particles, and the fast vibrations of
  the hydrogen atoms are gone. A step can therefore be 20 fs instead of the usual 2 fs.
- **What it costs: detail.** A water bead has no hydrogen atoms, so there are
  no hydrogen bonds to look at. The positions of the single atoms are lost too. Ask
  this model about areas, thickness and mixing, not about single bonds.

## 1. Create the study

1. In the Organizer, select a project.
2. Choose **File > New > GROMACS MD Study...**.
3. Enter `dppc` and click **OK**.
4. Select the study and choose **File > New > GROMACS MD Prepare...**.
5. Select the study and choose **File > New > GROMACS MD Optimize...**.
6. Select the study and choose **File > New > GROMACS MD Equilibrate...**.
7. Select the study and choose **File > New > GROMACS MD Dynamics...**.

## 2. Prepare: build the membrane

1. Select **Prepare** and click **GROMACS MD Prepare Editor**.
2. Under **Source:** choose *Coarse-grained (Martini 3)*.
3. Under **Lipid 1:** choose *DPPC (two saturated tails)*. Its **Share:** is
   already 100 %.
4. Set **Temperature:** to `323` K. It is 310 K at first.
5. Leave the rest: 64 **Lipids in each leaflet**, 15 **Water beads per lipid**
   and 0.15 mol/L **Salt, NaCl**.
6. Press **Build**.
7. Click **Save**.
8. Click **Launch...**, then **Launch** in the Launcher.

After **Build**, the message area says `The system has been built: Box 6.5 x
6.5 x 12.8 nm, 3498 beads.` **What was built** lists 64 DPPC in each leaflet,
1920 water beads (7680 water molecules), 21 sodium and 21 chloride ions, and
the papers to cite.

![Prepare with a Martini membrane, here of four lipids](img/gromacs-prepare-martini.png)

**Why 323 K?** Real DPPC melts at about 314 K. Above that, the tails are bent and
the lipids move about: the membrane is fluid, as in a living cell. Below it the
tails are straight and packed side by side: a gel, with a smaller area
and a greater thickness. The model need not melt at the same temperature
as the real lipid, and a run started below 314 K may stay fluid or freeze
only in part. Its area is then neither that of a gel nor one to compare with a
fluid membrane. **Build** warns you if the temperature is too low.

## 3. Optimize

The lipids and the water were put on a grid. This step moves apart the beads
that are too close.

1. When Prepare is **completed**, select **Optimize** and click **GROMACS MD
   Optimize Editor**.
2. Read the message area: the settings were taken over from the topology. There
   is nothing to change.
3. Click **Launch...**, then **Launch**.

Each task takes over the settings Martini needs, when you open its editor or, if
you never do, when it is launched. Settings you have changed yourself stay.

## 4. Equilibrate

The membrane is warmed to 323 K, and the box starts to find its size.

1. When Optimize is completed, select **Equilibrate** and click **GROMACS MD
   Dynamics Editor**.
2. On the **Dynamics** page, check **Data Collection Steps:** `100000` and
   **Time Step** `0.01` ps. That is 1 ns.
3. Click **Launch...**, then **Launch**.

The pressure is held at 1 bar, along the membrane and across it separately.
The membrane can therefore choose its own area; in a box of fixed size you would only
measure what you put in.

## 5. Dynamics

1. When Equilibrate is completed, select **Dynamics** and click **GROMACS MD
   Dynamics Editor**.
2. On the **Dynamics** page, check **Data Collection Steps:** `1500000` and
   **Time Step** `0.02` ps. That is 30 ns.
3. Click **Launch...**.
4. Set **Processors:** to `4`, if the computer has them.
5. Click **Launch**.

## 6. Area and thickness

1. When Dynamics is completed, select it and click **Builder**.
2. In the **Properties** list choose **MD Analysis**.
3. Under **Analysis** choose *Membrane: area per lipid and thickness*.
4. In **Leave out the first (ns):** type `10`.
5. Press **Run**.
6. Under **Plot** choose *thickness* to see the other curve.

The curves show the whole run; the averages in the box below start at 10 ns.
The first part is left out because the membrane is still finding its size
there. If the area still rises or falls after 10 ns, leave out more, or run longer.

Three runs of ours, and the published value for the same model
([doi:10.1021/acscentsci.5c00755](https://doi.org/10.1021/acscentsci.5c00755)):

| | Run 1 | Run 2 | Run 3 | Mean | Published |
|---|---|---|---|---|---|
| Area per lipid, nm² | 0.5592 | 0.5573 | 0.5562 | 0.558 | 0.558 |
| Thickness, nm | 4.174 | 4.183 | 4.177 | 4.178 | 4.173 |

Compare the line **thickness**, not *distance between the phosphate groups*,
which is another measure of the same membrane. The first is the Luzzati
thickness: the height of the box less the height the water alone would fill.

**What the error means.** The box gives an *error estimate* beside each average.
It comes from cutting the run into five parts and comparing their averages. An
error of 0.003 nm² says that a finite run leaves the average uncertain by about
that much: in about two of three cases the value of a very long run lies closer
than that. So 0.556 and 0.559 are the same result. A difference between two membranes counts only
when it is several times the error.

**What the area tells.** It says how tightly the lipids are packed. The volume
of a lipid hardly changes, so a membrane with more area per lipid is also
thinner, and its tails are more disordered. It is one of the first numbers to
check in any membrane simulation: if it is wrong, the rest can hardly be
right.

## Something to try: cholesterol

Cholesterol is a stiff, flat molecule that sits between the lipids. **Does the
area per lipid go down when 30 % of the lipids are cholesterol, and is it
only because cholesterol is smaller?**

1. Make a second study, `dppc-chol`, with the same four tasks.
2. In Prepare, choose DPPC as **Lipid 1:** with **Share:** `70`.
3. Choose *CHOL (cholesterol)* as **Lipid 2:** with **Share:** `30`.
4. Set **Temperature:** to `323` K, as before.
5. Press **Build**. Each leaflet now has 45 DPPC and 19 CHOL.
6. Go on as above.

**Take care how you count.** ECCE divides the area of the membrane by all
lipids, *cholesterol included*: here by 64 in each leaflet, not by 45. The notes of
the analysis say so. For the area per DPPC, multiply ECCE's number by 64/45.
Papers use both, so look which one is meant before you compare.

Neither number answers the question alone. The first falls already because
a small molecule has taken the place of a larger one; the second counts the
space of the cholesterol as if it were DPPC's. So work out what one
cholesterol adds:

1. The area of a leaflet is 64 times ECCE's number.
2. Take away 45 times the area per lipid of your pure DPPC membrane.
3. Divide by 19.

This is the space left for each cholesterol if the DPPC had kept its area. If
it is close to zero, or negative, that cannot be: a cholesterol needs room, so the
DPPC must have been squeezed together. This is the *condensing effect*. Next to
the stiff rings the tails have less room to bend; they straighten, and straight
tails take less area. If so, the membrane should also be thicker. Is it?

The errors grow in this sum: an error of 0.003 nm² in ECCE's number becomes
64/19 times as large, 0.01 nm², and that of the pure membrane is added to it.

## See also

- [MD Analysis](md-analysis.md): the other analyses of the panel.
- [GROMACS MD: run settings](gromacs-md-settings.md): what is on the tabs.
